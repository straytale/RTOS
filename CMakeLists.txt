cmake_minimum_required(VERSION 3.20)
project(RTOS C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# FreeRTOS-Kernel configuration
# ---------------------------------------------------------------------------
# The freertos_config INTERFACE library tells FreeRTOS-Kernel where to find
# FreeRTOSConfig.h. It must be defined before the kernel is added.
add_library(freertos_config INTERFACE)
target_include_directories(freertos_config
    INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/config
)

# SMP example switch (experimental, not verified on the POSIX port).
# When ON, the kernel is built for 2 cores via a compile definition;
# config/FreeRTOSConfig.h guards configNUMBER_OF_CORES with #ifndef so
# this definition takes precedence.
option(FREERTOS_SMP_EXAMPLE "Build the FreeRTOS SMP (2 cores) variant" OFF)
if(FREERTOS_SMP_EXAMPLE)
    message(STATUS "Build FreeRTOS SMP example (2 cores)")
    add_compile_definitions(configNUMBER_OF_CORES=2)
endif()

# Select the heap implementation (1-5 select heap_1.c ... heap_5.c).
# Not forced, so it can be overridden with -DFREERTOS_HEAP=<n>.
if(NOT DEFINED FREERTOS_HEAP)
    set(FREERTOS_HEAP "4" CACHE STRING "FreeRTOS heap implementation (1-5)")
endif()

# Select the FreeRTOS port. This project targets the POSIX/Linux host
# simulation port; override with -DFREERTOS_PORT=<port> for other targets
# (a matching FreeRTOSConfig.h and toolchain file are then also required).
if(NOT DEFINED FREERTOS_PORT)
    set(FREERTOS_PORT "GCC_POSIX" CACHE STRING "FreeRTOS port name")
endif()

# ---------------------------------------------------------------------------
# Obtain FreeRTOS-Kernel
# ---------------------------------------------------------------------------
# Preferred path: FetchContent downloads the pinned kernel release at
# configure time, so a plain `git clone` of this repo can be built
# directly (network access is required on the first configure).
# The tag below can be adjusted to another stable FreeRTOS-Kernel release.
#
# Alternative: point FREERTOS_KERNEL_PATH at an existing local
# FreeRTOS-Kernel checkout, e.g.
#   cmake -S . -B build -DFREERTOS_KERNEL_PATH=/path/to/FreeRTOS-Kernel
if(DEFINED FREERTOS_KERNEL_PATH)
    add_subdirectory(${FREERTOS_KERNEL_PATH} FreeRTOS-Kernel)
else()
    include(FetchContent)
    FetchContent_Declare(FreeRTOS-Kernel
        GIT_REPOSITORY https://github.com/FreeRTOS/FreeRTOS-Kernel.git
        GIT_TAG V11.1.0
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(FreeRTOS-Kernel)
endif()

# The POSIX port runs each task on a pthread.
find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Compile options
# ---------------------------------------------------------------------------
# The kernel target is built with strict warnings (GCC/Clang), following
# the upstream FreeRTOS template: error on everything, then opt out per
# library where needed.
target_compile_options(freertos_kernel PRIVATE
    $<$<COMPILE_LANG_AND_ID:C,GNU>:-fdiagnostics-color=always>
    $<$<COMPILE_LANG_AND_ID:C,Clang>:-fcolor-diagnostics>

    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Wall>
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Wextra>
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Wpedantic>
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Werror>
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Wconversion>
    $<$<COMPILE_LANG_AND_ID:C,Clang>:-Weverything>

    # Suppressions required to build clean with clang.
    $<$<COMPILE_LANG_AND_ID:C,Clang>:-Wno-unused-macros>
    $<$<COMPILE_LANG_AND_ID:C,Clang>:-Wno-padded>
    $<$<COMPILE_LANG_AND_ID:C,Clang>:-Wno-missing-variable-declarations>
    $<$<COMPILE_LANG_AND_ID:C,Clang>:-Wno-covered-switch-default>
    $<$<COMPILE_LANG_AND_ID:C,Clang>:-Wno-cast-align> )

set_property(TARGET freertos_kernel PROPERTY C_STANDARD 90)

# ---------------------------------------------------------------------------
# Example application
# ---------------------------------------------------------------------------
add_executable(rtos_example
    main.c
)

# The application target gets the same baseline warnings as the kernel,
# including -Wconversion: the demo code is written conversion-clean
# (explicit casts at API boundaries), so the stricter flag stays on.
target_compile_options(rtos_example PRIVATE
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Wall>
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Wextra>
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Wpedantic>
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Werror>
    $<$<COMPILE_LANG_AND_ID:C,Clang,GNU>:-Wconversion> )

target_link_libraries(rtos_example PRIVATE
    freertos_kernel
    freertos_config
    Threads::Threads
)
