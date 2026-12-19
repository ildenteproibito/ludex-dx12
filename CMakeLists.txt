cmake_minimum_required(VERSION 3.20)
project(ludex_dx12 LANGUAGES CXX ASM_MASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# Proxy d3d12.dll: complete pass-through of the D3D12 API surface.
# The output name MUST be d3d12.dll: Windows loads a d3d12.dll placed next to
# the game exe before the one in System32.
# ---------------------------------------------------------------------------
add_library(d3d12 SHARED
    src/dllmain.cpp
    src/exports.asm
    src/exports.def
)
target_compile_definitions(d3d12 PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(d3d12 PRIVATE /W4 /permissive-)
set_target_properties(d3d12 PROPERTIES PREFIX "" OUTPUT_NAME "d3d12")

# ---------------------------------------------------------------------------
# Proxy dxgi.dll: forwards all exports to System32\dxgi.dll and hooks the
# swapchain Present path (frame limiter + in-flight frame limit).
# ---------------------------------------------------------------------------
add_library(dxgi SHARED
    src/dxgi_main.cpp
    src/dxgi_hooks.cpp
    src/vtable.cpp
    src/config.cpp
    src/log.cpp
    src/dxgi_exports.asm
    src/dxgi_exports.def
)
target_include_directories(dxgi PRIVATE include src)
target_compile_definitions(dxgi PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_compile_options(dxgi PRIVATE /W4 /permissive-)
target_link_libraries(dxgi PRIVATE user32)
set_target_properties(dxgi PROPERTIES PREFIX "" OUTPUT_NAME "dxgi")

# ---------------------------------------------------------------------------
# Smoke test: loads both proxies, creates device/queue/swapchain through them
# and checks that the swapchain hooks and pacing are active.
# ---------------------------------------------------------------------------
add_executable(dx12_proxy_smoke tests/smoke.cpp)
target_compile_definitions(dx12_proxy_smoke PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_compile_options(dx12_proxy_smoke PRIVATE /W4 /permissive-)
target_link_libraries(dx12_proxy_smoke PRIVATE dxgi user32)

enable_testing()
add_test(NAME dx12_proxy_smoke
    COMMAND dx12_proxy_smoke "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.ini" "$<TARGET_FILE_DIR:d3d12>")
# Same smoke test with the auto hitch threshold (hitch_ms=0) and adaptive spin on.
add_test(NAME dx12_proxy_smoke_auto
    COMMAND dx12_proxy_smoke "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke-auto.ini" "$<TARGET_FILE_DIR:d3d12>")

# Single-config and multi-config generators: put everything in <build>/bin.
foreach(cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(d3d12 dxgi dx12_proxy_smoke PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${cfg} "${CMAKE_BINARY_DIR}/bin")
endforeach()

add_custom_command(TARGET dxgi POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/config/ludex-dx12.ini"
        "$<TARGET_FILE_DIR:dxgi>/ludex-dx12.ini")
add_custom_command(TARGET dx12_proxy_smoke POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.ini"
        "$<TARGET_FILE_DIR:dx12_proxy_smoke>/smoke.ini"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke-auto.ini"
        "$<TARGET_FILE_DIR:dx12_proxy_smoke>/smoke-auto.ini")
