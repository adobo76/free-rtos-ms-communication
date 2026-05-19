cmake_minimum_required(VERSION 3.15)
project(free-rtos-ms-communication C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# The FreeRTOS kernel build expects a `freertos_config` INTERFACE target that
# exposes the directory containing this project's FreeRTOSConfig.h. This must
# be declared BEFORE add_subdirectory(FreeRTOS-Kernel).
add_library(freertos_config INTERFACE)
target_include_directories(freertos_config SYSTEM INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
# The POSIX port uses GNU extensions (pthread_mutexattr_setrobust,
# pthread_mutex_consistent, clock_gettime). Expose them via _GNU_SOURCE
# so the kernel build and our own sources both see them.
target_compile_definitions(freertos_config INTERFACE
    _GNU_SOURCE
)

# Tell the kernel which port and heap implementation to compile.
set(FREERTOS_PORT "GCC_POSIX" CACHE STRING "FreeRTOS port" FORCE)
set(FREERTOS_HEAP "4"         CACHE STRING "FreeRTOS heap implementation" FORCE)

if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/FreeRTOS-Kernel/CMakeLists.txt)
    message(FATAL_ERROR
        "FreeRTOS-Kernel submodule is missing. Run:\n"
        "  git submodule update --init\n"
        "from the repository root, or pass --recurse-submodules to git clone."
    )
endif()

add_subdirectory(FreeRTOS-Kernel)

find_package(Threads REQUIRED)

add_executable(sim
    src/main.c
    src/state_bus.c
    src/logger.c
    src/device_a.c
    src/device_b.c
)

target_include_directories(sim PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(sim PRIVATE
    freertos_kernel
    Threads::Threads
)

target_compile_options(sim PRIVATE
    -Wall -Wextra -Wpedantic
    -Wshadow
    -Wno-unused-parameter
)
