#include <vise/dx12_hook_discovery.hpp>

#ifdef _WIN32

#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace vise::core {
namespace {

using Microsoft::WRL::ComPtr;

constexpr UINT kProbeWidth = 64u;
constexpr UINT kProbeHeight = 64u;
constexpr UINT kProbeBufferCount = 2u;

std::atomic<uint64_t> g_probe_class_sequence{0u};

HRESULT last_win32_hr() noexcept
{
    const DWORD error = GetLastError();
    return (error != 0u) ? HRESULT_FROM_WIN32(error) : E_FAIL;
}

void append_literal(wchar_t* dst,
                    std::size_t capacity,
                    std::size_t& pos,
                    const wchar_t* text) noexcept
{
    if (dst == nullptr || text == nullptr || capacity == 0u)
        return;

    while (*text != L'\0' && pos + 1u < capacity) {
        dst[pos++] = *text++;
    }
    dst[pos] = L'\0';
}

void append_hex(wchar_t* dst,
                std::size_t capacity,
                std::size_t& pos,
                uint64_t value) noexcept
{
    static constexpr wchar_t kHexDigits[] = L"0123456789ABCDEF";
    if (dst == nullptr || capacity == 0u)
        return;

    wchar_t reversed[16]{};
    std::size_t count = 0u;
    do {
        reversed[count++] = kHexDigits[value & 0xFu];
        value >>= 4u;
    } while (value != 0u && count < 16u);

    while (count > 0u && pos + 1u < capacity) {
        dst[pos++] = reversed[--count];
    }
    dst[pos] = L'\0';
}

LRESULT CALLBACK probe_window_proc(HWND hwnd,
                                   UINT message,
                                   WPARAM wparam,
                                   LPARAM lparam)
{
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

HINSTANCE current_module_instance() noexcept
{
    HMODULE module = nullptr;
    const DWORD flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if (GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(&g_probe_class_sequence), &module) &&
        module != nullptr) {
        return module;
    }
    return GetModuleHandleW(nullptr);
}

struct TempProbeWindow {
    HINSTANCE instance = nullptr;
    HWND hwnd = nullptr;
    wchar_t class_name[96]{};
    bool class_registered = false;

    ~TempProbeWindow() noexcept
    {
        if (hwnd != nullptr) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
        if (class_registered) {
            UnregisterClassW(class_name, instance);
            class_registered = false;
        }
    }

    TempProbeWindow() noexcept = default;
    TempProbeWindow(const TempProbeWindow&) = delete;
    TempProbeWindow& operator=(const TempProbeWindow&) = delete;

    HRESULT create() noexcept
    {
        instance = current_module_instance();

        const uint64_t seq = g_probe_class_sequence.fetch_add(1u, std::memory_order_relaxed) + 1u;
        std::size_t pos = 0u;
        append_literal(class_name, sizeof(class_name) / sizeof(class_name[0]), pos, L"ViseDx12Probe_");
        append_hex(class_name, sizeof(class_name) / sizeof(class_name[0]), pos,
                   static_cast<uint64_t>(GetCurrentProcessId()));
        append_literal(class_name, sizeof(class_name) / sizeof(class_name[0]), pos, L"_");
        append_hex(class_name, sizeof(class_name) / sizeof(class_name[0]), pos,
                   static_cast<uint64_t>(GetCurrentThreadId()));
        append_literal(class_name, sizeof(class_name) / sizeof(class_name[0]), pos, L"_");
        append_hex(class_name, sizeof(class_name) / sizeof(class_name[0]), pos, seq);

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = probe_window_proc;
        wc.hInstance = instance;
        wc.lpszClassName = class_name;

        if (RegisterClassExW(&wc) == 0u)
            return last_win32_hr();
        class_registered = true;

        const DWORD style = WS_OVERLAPPEDWINDOW;
        RECT rect{0, 0, static_cast<LONG>(kProbeWidth), static_cast<LONG>(kProbeHeight)};
        if (!AdjustWindowRect(&rect, style, FALSE))
            return last_win32_hr();

        hwnd = CreateWindowExW(
            0u,
            class_name,
            L"VISE DX12 Probe",
            style,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            rect.right - rect.left,
            rect.bottom - rect.top,
            nullptr,
            nullptr,
            instance,
            nullptr);
        if (hwnd == nullptr)
            return last_win32_hr();

        return S_OK;
    }
};

struct TempDx12Objects {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> command_queue;
    ComPtr<IDXGISwapChain1> swap_chain1;
    ComPtr<IDXGISwapChain3> swap_chain;
    bool using_warp = false;

    ~TempDx12Objects() noexcept
    {
        swap_chain.Reset();
        swap_chain1.Reset();
        command_queue.Reset();
        device.Reset();
        adapter.Reset();
        factory.Reset();
    }

    TempDx12Objects() noexcept = default;
    TempDx12Objects(const TempDx12Objects&) = delete;
    TempDx12Objects& operator=(const TempDx12Objects&) = delete;

    HRESULT create_warp_device() noexcept
    {
        ComPtr<IDXGIAdapter1> warp_adapter;
        HRESULT hr = factory->EnumWarpAdapter(IID_PPV_ARGS(&warp_adapter));
        if (FAILED(hr))
            return hr;

        ComPtr<ID3D12Device> warp_device;
        hr = D3D12CreateDevice(warp_adapter.Get(),
                               D3D_FEATURE_LEVEL_11_0,
                               IID_PPV_ARGS(&warp_device));
        if (FAILED(hr))
            return hr;

        adapter = warp_adapter;
        device = warp_device;
        using_warp = true;
        return S_OK;
    }

    HRESULT create_hardware_device() noexcept
    {
        HRESULT last_hr = DXGI_ERROR_NOT_FOUND;
        for (UINT index = 0u;; ++index) {
            ComPtr<IDXGIAdapter1> candidate;
            const HRESULT enum_hr = factory->EnumAdapters1(index, &candidate);
            if (enum_hr == DXGI_ERROR_NOT_FOUND)
                break;
            if (FAILED(enum_hr))
                return enum_hr;

            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(candidate->GetDesc1(&desc)))
                continue;
            if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0u)
                continue;

            ComPtr<ID3D12Device> hw_device;
            const HRESULT create_hr = D3D12CreateDevice(candidate.Get(),
                                                        D3D_FEATURE_LEVEL_11_0,
                                                        IID_PPV_ARGS(&hw_device));
            if (SUCCEEDED(create_hr)) {
                adapter = candidate;
                device = hw_device;
                using_warp = false;
                return S_OK;
            }
            last_hr = create_hr;
        }
        return last_hr;
    }

    HRESULT initialize(HWND hwnd, bool prefer_warp) noexcept
    {
        HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        if (FAILED(hr))
            return hr;

        if (prefer_warp) {
            hr = create_warp_device();
            if (FAILED(hr))
                hr = create_hardware_device();
        } else {
            hr = create_hardware_device();
            if (FAILED(hr))
                hr = create_warp_device();
        }
        if (FAILED(hr))
            return hr;

        D3D12_COMMAND_QUEUE_DESC queue_desc{};
        queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        queue_desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        queue_desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        queue_desc.NodeMask = 0u;

        hr = device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&command_queue));
        if (FAILED(hr))
            return hr;

        DXGI_SWAP_CHAIN_DESC1 swap_desc{};
        swap_desc.Width = kProbeWidth;
        swap_desc.Height = kProbeHeight;
        swap_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swap_desc.Stereo = FALSE;
        swap_desc.SampleDesc.Count = 1u;
        swap_desc.SampleDesc.Quality = 0u;
        swap_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swap_desc.BufferCount = kProbeBufferCount;
        swap_desc.Scaling = DXGI_SCALING_STRETCH;
        swap_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swap_desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        swap_desc.Flags = 0u;

        hr = factory->CreateSwapChainForHwnd(command_queue.Get(),
                                             hwnd,
                                             &swap_desc,
                                             nullptr,
                                             nullptr,
                                             &swap_chain1);
        if (FAILED(hr))
            return hr;

        (void)factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

        hr = swap_chain1.As(&swap_chain);
        if (FAILED(hr))
            return hr;

        return S_OK;
    }
};

} // namespace

Dx12ProbeMatch compare_dx12_probes(const Dx12VtableDiscovery& first,
                                   const Dx12VtableDiscovery& second) noexcept
{
    const auto executable = [](const void* address) {
        MEMORY_BASIC_INFORMATION info{};
        constexpr DWORD flags = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                                PAGE_EXECUTE_WRITECOPY;
        return address && VirtualQuery(address, &info, sizeof(info)) == sizeof(info) &&
               info.State == MEM_COMMIT && !(info.Protect & PAGE_GUARD) && (info.Protect & flags);
    };
    const auto valid = [&](const Dx12VtableDiscovery& probe) {
        return SUCCEEDED(probe.hr) && executable(probe.swapchain_present) &&
               executable(probe.swapchain_resize_buffers) && executable(probe.command_queue_execute_lists);
    };
    if (!valid(first) || !valid(second))
        return Dx12ProbeMatch::invalid;
    if (first.swapchain_present != second.swapchain_present ||
        first.swapchain_resize_buffers != second.swapchain_resize_buffers ||
        first.command_queue_execute_lists != second.command_queue_execute_lists)
        return Dx12ProbeMatch::wrapped;
    return Dx12ProbeMatch::shared;
}

Dx12VtableDiscovery probe_dx12_vtables(bool prefer_warp) noexcept
{
    Dx12VtableDiscovery result{};

    // Declaration order guarantees all DX12/DXGI objects are released before
    // the temporary HWND and window class are destroyed.
    TempProbeWindow window;
    HRESULT hr = window.create();
    if (FAILED(hr)) {
        result.hr = hr;
        return result;
    }

    TempDx12Objects dx12;
    hr = dx12.initialize(window.hwnd, prefer_warp);
    if (FAILED(hr)) {
        result.hr = hr;
        return result;
    }

    void** const swapchain_vtable = *reinterpret_cast<void***>(dx12.swap_chain.Get());
    void** const queue_vtable = *reinterpret_cast<void***>(dx12.command_queue.Get());
    if (swapchain_vtable == nullptr || queue_vtable == nullptr) {
        result.hr = E_POINTER;
        return result;
    }

    void* const present = swapchain_vtable[Dx12VtableDiscovery::swapchain_present_slot];
    void* const resize_buffers = swapchain_vtable[Dx12VtableDiscovery::swapchain_resize_buffers_slot];
    void* const execute_lists = queue_vtable[Dx12VtableDiscovery::command_queue_execute_lists_slot];
    if (present == nullptr || resize_buffers == nullptr || execute_lists == nullptr) {
        result.hr = E_POINTER;
        return result;
    }

    result.swapchain_present = present;
    result.swapchain_resize_buffers = resize_buffers;
    result.command_queue_execute_lists = execute_lists;
    result.used_warp = dx12.using_warp;
    result.hr = S_OK;
    return result;
}

} // namespace vise::core

#endif // _WIN32
