# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(hello_world)

# # Add CMSIS DSP library
# target_link_libraries(app PRIVATE cmsis_dsp)

# # Enable CMSIS DSP features in Kconfig
# zephyr_compile_definitions(ARM_MATH_CM33)  # Adjust for your specific MCU

target_sources(app PRIVATE src/main.c)
target_include_directories(app PRIVATE VIT)
target_include_directories(app PRIVATE src)
target_include_directories(app PRIVATE VIT/Inc)

add_subdirectory(VIT)
target_link_libraries(app PRIVATE VITlib)


