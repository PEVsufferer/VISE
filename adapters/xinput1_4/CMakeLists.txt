add_library(vise_adapter_xinput1_4 SHARED
    proxy.cpp
    xinput1_4.def
)

set_target_properties(vise_adapter_xinput1_4 PROPERTIES
    OUTPUT_NAME "xinput1_4"
    PREFIX ""
    SUFFIX ".dll"
)

target_compile_features(vise_adapter_xinput1_4 PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(vise_adapter_xinput1_4 PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(vise_adapter_xinput1_4 PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32 AND BUILD_TESTING)
    add_executable(vise_xinput_proxy_tests
        tests/xinput_proxy_tests.cpp
    )
    add_dependencies(vise_xinput_proxy_tests vise_adapter_xinput1_4)
    target_compile_features(vise_xinput_proxy_tests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(vise_xinput_proxy_tests PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(vise_xinput_proxy_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(vise_xinput_pad_merge_tests
        tests/pad_merge_tests.cpp
    )
    target_compile_features(vise_xinput_pad_merge_tests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(vise_xinput_pad_merge_tests PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(vise_xinput_pad_merge_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME vise.adapter.xinput_pad_merge COMMAND vise_xinput_pad_merge_tests)
    set_tests_properties(vise.adapter.xinput_pad_merge PROPERTIES TIMEOUT 10)

    add_test(NAME vise.adapter.xinput_proxy
        COMMAND vise_xinput_proxy_tests "$<TARGET_FILE:vise_adapter_xinput1_4>")
    set_tests_properties(vise.adapter.xinput_proxy PROPERTIES
        ENVIRONMENT "VISE_XINPUT_NO_BOOTSTRAP=1"
        TIMEOUT 20)
endif()
