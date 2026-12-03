cmake_minimum_required(VERSION 3.13)

# pico-sdk lives in this directory (cloned by build.sh, or use -DPICO_SDK_PATH).
include(${CMAKE_CURRENT_LIST_DIR}/pico-sdk/external/pico_sdk_import.cmake)

project(sched_rp2040 C CXX ASM)

pico_sdk_init()

add_executable(main
    main.c
    ../../src/scheduler.c
    ../../src/scheduler-context.S
    ../../src/sched-sem.c
)

target_include_directories(main PRIVATE
    ../../src
)

target_link_libraries(main
    pico_stdlib
    pico_multicore
    pico_sync_mutex
    m
)

pico_enable_stdio_usb(main 1)
pico_enable_stdio_uart(main 0)

pico_add_extra_outputs(main)
