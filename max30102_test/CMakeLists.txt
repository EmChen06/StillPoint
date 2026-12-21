cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(max30102_test)

# The driver lives outside this app so the final firmware can share it.
set(MAX30102_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../drivers/max30102)

target_include_directories(app PRIVATE ${MAX30102_DIR})
target_sources(app PRIVATE src/main.c ${MAX30102_DIR}/max30102.c)
