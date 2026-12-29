cmake_minimum_required(VERSION 3.25)
project(InteractiveSkinRuntimeTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Threads REQUIRED)
include(CTest)

# Both variants compile the real headers, not a copy of the state machine.
# No Windows SDK, input dictionaries, graphics, or third-party libraries.
foreach(mode IN ITEMS 0 1)
    add_executable(skin_runtime_${mode} ../portable/main.cpp test_runtime.cpp)
    target_include_directories(skin_runtime_${mode} PRIVATE ../.. ../../src)
    target_compile_definitions(skin_runtime_${mode} PRIVATE MSIME_ENABLE_INTERACTIVE_SKINS=${mode})
    target_link_libraries(skin_runtime_${mode} PRIVATE Threads::Threads)
    if(MSVC)
        target_compile_options(skin_runtime_${mode} PRIVATE /utf-8)
    elseif(MSIME_SKIN_TEST_SANITIZE)
        target_compile_options(skin_runtime_${mode} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
        target_link_options(skin_runtime_${mode} PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME skin_runtime_${mode} COMMAND skin_runtime_${mode})
endforeach()

