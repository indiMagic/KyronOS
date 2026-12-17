cmake_minimum_required(VERSION 3.22)
project(memory_pod C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/pod.cmake)
embrin_add_pod(memory NAME "Memory Match" PLACE 6 ICON icon.png SOURCES src/main.c)
target_link_libraries(memory PRIVATE m)
