cmake_minimum_required(VERSION 3.22)
project(trail_pod C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/pod.cmake)
embrin_add_pod(trail NAME "Neon Trail" PLACE 2 ICON icon.png SOURCES src/main.c)
target_link_libraries(trail PRIVATE m)
