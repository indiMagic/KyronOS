cmake_minimum_required(VERSION 3.22)
project(photos_pod C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/pod.cmake)

# Replace photo.png with any PNG or JPG; it is converted when the Pod is built.
set(photo_c ${CMAKE_CURRENT_BINARY_DIR}/photo.c)
add_custom_command(OUTPUT ${photo_c}
    COMMAND ${Python3_EXECUTABLE} ${EMBRIN_ROOT}/tools/image2c.py
            ${CMAKE_CURRENT_SOURCE_DIR}/photo.png ${photo_c} photo 400 216
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/photo.png ${EMBRIN_ROOT}/tools/image2c.py
    VERBATIM)

embrin_add_pod(photos NAME "Photos" PLACE 11 ICON icon.png SOURCES src/main.c ${photo_c})
target_link_libraries(photos PRIVATE m)
