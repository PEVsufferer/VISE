#ifndef _WIN32
#  error "dx12_discovery_tests.cpp is Windows-only"
#endif

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <vise/dx12_hook_discovery.hpp>

#include <cstddef>
#include <cstdio>
#include <exception>

namespace {

using Microsoft::WRL::ComPtr;
using vise::core::Dx12VtableDiscovery;
using vise::core::probe_dx12_vtables;

static_assert(Dx12VtableDiscovery::swapchain_present_slot == 8u);
static_assert(Dx12VtableDiscovery::swapchain_resize_buffers_slot == 13u);
static_assert(Dx12VtableDiscovery::command_queue_execute_lists_slot == 10u);

constexpr UINT kWindowWidth = 128u;
constexpr UINT kWindowHeight = 128u;
constexpr UINT kBufferCount = 2u;
constexpr wchar_t kWindowClassName[] = L"ViseDx12DiscoveryTestWindowClass";
constexpr wchar_t kWindowTitle[] = L"VISE DX12 Discovery Test";

int fail(const char* message)
{
    std::fprintf(stderr, "VISE DX12 discovery tests: %s\n", message);
    return 1;
}

int fail_hr(const char* step, HRESULT hr)
{
    std::fprintf(stderr, "VISE DX12 discovery tests: %s failed (HRESULT 0x%08lX)\n",
                 step, static_cast<unsigned long>(hr));
    return 1;
}

int fail_win32(const char* step, DWORD error)
{
    std::fprintf(stderr, "VISE DX12 discovery tests: %s failed (Win32 error %lu)\n",
                 step, static_cast<unsigned long>(error));
    return 1;
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

struct HiddenWindow {
    HINSTANCE instance = nullptr;
    HWND hwnd = nullptr;
    bool class_registered = false;

    ~HiddenWindow()
    {
        if (hwnd != nullptr) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
        if (class_registered) {
            UnregisterClassW(kWindowClassName, instance);
            class_registered = false;
        }
    }

    int create()
    {
        instance = GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = window_proc;
        wc.hInstance = instance;
        wc.lpszClassName = kWindowClassName;

        if (RegisterClassExW(&wc) == 0u)
            return fail_win32("RegisterClassExW", GetLastError());
        class_registered = true;

        const DWORD style = WS_OVERLAPPEDWINDOW;
        RECT rect{0, 0, static_cast<LONG>(kWindowWidth), static_cast<LONG>(kWindowHeight)};
        if (!AdjustWindowRect(&rect, style, FALSE))
            return fail_win32("AdjustWindowRect", GetLastError());

        hwnd = CreateWindowExW(
            0u,
            kWindowClassName,
            kWindowTitle,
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
            return fail_win32("CreateWindowExW", GetLastError());

        return 0;
    }
};

struct IndependentWarpDx12 {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> command_queue;
    ComPtr<IDXGISwapChain1> swap_chain1;
    ComPtr<IDXGISwapChain3> swap_chain;

    ~IndependentWarpDx12()
    {
        swap_chain.Reset();
        swap_chain1.Reset();
        command_queue.Reset();
        device.Reset();
        adapter.Reset();
        factory.Reset();
    }

    int initialize(HWND hwnd)
    {
        HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        if (FAILED(hr))
            return fail_hr("CreateDXGIFactory1", hr);

        hr = factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter));
        if (FAILED(hr))
            return fail_hr("IDXGIFactory4::EnumWarpAdapter", hr);

        hr = D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
        if (FAILED(hr))
            return fail_hr("D3D12CreateDevice (WARP)", hr);

        D3D12_COMMAND_QUEUE_DESC queue_desc{};
        queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        queue_desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        queue_desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        queue_desc.NodeMask = 0u;
        hr = device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&command_queue));
        if (FAILED(hr))
            return fail_hr("ID3D12Device::CreateCommandQueue", hr);

        DXGI_SWAP_CHAIN_DESC1 swap_desc{};
        swap_desc.Width = kWindowWidth;
        swap_desc.Height = kWindowHeight;
        swap_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swap_desc.Stereo = FALSE;
        swap_desc.SampleDesc.Count = 1u;
        swap_desc.SampleDesc.Quality = 0u;
        swap_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swap_desc.BufferCount = kBufferCount;
        swap_desc.Scaling = DXGI_SCALING_STRETCH;
        swap_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swap_desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        swap_desc.Flags = 0u;

        hr = factory->CreateSwapChainForHwnd(
            command_queue.Get(),
            hwnd,
            &swap_desc,
            nullptr,
            nullptr,
            &swap_chain1);
        if (FAILED(hr))
            return fail_hr("IDXGIFactory4::CreateSwapChainForHwnd", hr);

        hr = factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
        if (FAILED(hr))
            return fail_hr("IDXGIFactory4::MakeWindowAssociation", hr);

        hr = swap_chain1.As(&swap_chain);
        if (FAILED(hr))
            return fail_hr("IDXGISwapChain1::As(IDXGISwapChain3)", hr);

        return 0;
    }
};

int run()
{
    // 1. First WARP probe: verify success, WARP flag, non-null and distinct slots.
    const Dx12VtableDiscovery first = probe_dx12_vtables(/*prefer_warp=*/true);
    if (FAILED(first.hr))
        return fail_hr("probe_dx12_vtables(true) [first]", first.hr);
    if (!first.used_warp)
        return fail("first probe with prefer_warp=true did not report used_warp=true");
    if (first.swapchain_present == nullptr ||
        first.swapchain_resize_buffers == nullptr ||
        first.command_queue_execute_lists == nullptr) {
        return fail("first probe returned one or more null vtable pointers");
    }
    if (first.swapchain_present == first.swapchain_resize_buffers ||
        first.swapchain_present == first.command_queue_execute_lists ||
        first.swapchain_resize_buffers == first.command_queue_execute_lists) {
        return fail("first probe returned non-distinct vtable pointers");
    }

    // 2. Second WARP probe: verify re-entrancy / window class cleanup and
    // identical discovered addresses.
    const Dx12VtableDiscovery second = probe_dx12_vtables(/*prefer_warp=*/true);
    if (FAILED(second.hr))
        return fail_hr("probe_dx12_vtables(true) [second]", second.hr);
    if (!second.used_warp)
        return fail("second probe with prefer_warp=true did not report used_warp=true");
    if (second.swapchain_present != first.swapchain_present ||
        second.swapchain_resize_buffers != first.swapchain_resize_buffers ||
        second.command_queue_execute_lists != first.command_queue_execute_lists) {
        return fail("second probe returned different vtable pointers from first probe");
    }

    using vise::core::compare_dx12_probes;
    using vise::core::Dx12ProbeMatch;
    if (compare_dx12_probes(first, first) != Dx12ProbeMatch::shared)
        return fail("identical executable slots were refused");
    auto wrapper = first;
    wrapper.swapchain_present = reinterpret_cast<void*>(&run);
    if (compare_dx12_probes(first, wrapper) != Dx12ProbeMatch::wrapped)
        return fail("valid wrapper entry was refused");
    wrapper.command_queue_execute_lists = &wrapper;
    if (compare_dx12_probes(first, wrapper) != Dx12ProbeMatch::invalid)
        return fail("data pointer was accepted as an executable slot");
    wrapper.swapchain_present = nullptr;
    if (compare_dx12_probes(wrapper, second) != Dx12ProbeMatch::invalid)
        return fail("invalid first probe was accepted");

    // 3. Independent WARP ID3D12CommandQueue + IDXGISwapChain3: verify actual
    // COM vtable slots [8], [13], and [10] match the discovered pointers.
    HiddenWindow window;
    if (const int rc = window.create(); rc != 0)
        return rc;

    IndependentWarpDx12 independent;
    if (const int rc = independent.initialize(window.hwnd); rc != 0)
        return rc;

    void** const swapchain_vtable = *reinterpret_cast<void***>(independent.swap_chain.Get());
    void** const queue_vtable = *reinterpret_cast<void***>(independent.command_queue.Get());
    if (swapchain_vtable == nullptr || queue_vtable == nullptr)
        return fail("independent WARP COM objects exposed null vtable");

    if (swapchain_vtable[8u] != first.swapchain_present)
        return fail("swapchain vtable slot [8] (Present) did not match discovered pointer");
    if (swapchain_vtable[13u] != first.swapchain_resize_buffers)
        return fail("swapchain vtable slot [13] (ResizeBuffers) did not match discovered pointer");
    if (queue_vtable[10u] != first.command_queue_execute_lists)
        return fail("command queue vtable slot [10] (ExecuteCommandLists) did not match discovered pointer");

    std::printf("VISE DX12 discovery tests (WARP): Present=%p ResizeBuffers=%p ExecuteCommandLists=%p "
                "(re-entrant probe and independent COM vtable match passed)\n",
                first.swapchain_present,
                first.swapchain_resize_buffers,
                first.command_queue_execute_lists);
    return 0;
}

} // namespace

int main()
{
    try {
        return run();
    } catch (const std::exception& error) {
        return fail(error.what());
    }
}
