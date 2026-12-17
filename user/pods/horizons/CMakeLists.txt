cmake_minimum_required(VERSION 3.22)
project(horizons_pod C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/pod.cmake)

# The pictures are painted when the Pod is built (needs Python with numpy and Pillow).
set(art_c ${CMAKE_CURRENT_BINARY_DIR}/art/art.c)
add_custom_command(OUTPUT ${art_c}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/make_art.py ${CMAKE_CURRENT_BINARY_DIR}/art
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/make_art.py
    VERBATIM)

embrin_add_pod(horizons NAME "Horizons" PLACE 16 ICON icon.png SOURCES src/main.c ${art_c})
target_include_directories(horizons PRIVATE src)
target_link_libraries(horizons PRIVATE m)
