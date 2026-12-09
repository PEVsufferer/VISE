file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/core_test_paths.hpp"
    CONTENT "#pragma once\nconstexpr auto repo_profiles_dir = u8R\"vise(${PROJECT_SOURCE_DIR}/profiles)vise\";\n")

add_executable(vise_core_reliability_tests
    core_reliability_tests.cpp
    core_runtime_c11_check.c
)
target_include_directories(vise_core_reliability_tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>")
target_link_libraries(vise_core_reliability_tests PRIVATE vise::offline_core)
target_compile_features(vise_core_reliability_tests PRIVATE c_std_11 cxx_std_20)

if(MSVC)
    target_compile_options(vise_core_reliability_tests PRIVATE
        /W4 $<$<COMPILE_LANGUAGE:CXX>:/permissive-> /utf-8)
else()
    target_compile_options(vise_core_reliability_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME vise.core.reliability COMMAND vise_core_reliability_tests)
set_tests_properties(vise.core.reliability PROPERTIES TIMEOUT 15)

add_executable(vise_program_task_cache_tests
    program_task_cache_tests.cpp
)
target_link_libraries(vise_program_task_cache_tests PRIVATE vise::offline_core)
target_compile_features(vise_program_task_cache_tests PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(vise_program_task_cache_tests PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(vise_program_task_cache_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME vise.core.program_task_cache COMMAND vise_program_task_cache_tests)
set_tests_properties(vise.core.program_task_cache PROPERTIES TIMEOUT 15)

add_executable(vise_ped_spawn_tests
    ped_spawn_tests.cpp
)
target_link_libraries(vise_ped_spawn_tests PRIVATE vise::offline_core)
target_compile_features(vise_ped_spawn_tests PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(vise_ped_spawn_tests PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(vise_ped_spawn_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME vise.core.ped_spawn COMMAND vise_ped_spawn_tests)
set_tests_properties(vise.core.ped_spawn PROPERTIES TIMEOUT 15)
