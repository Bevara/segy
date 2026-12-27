cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(SEGY_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_segy.c
        ${CMAKE_CURRENT_SOURCE_DIR}/segy_draw.c
        ${CMAKE_CURRENT_SOURCE_DIR}/plot.c
)

SET(SEGY_INC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_filter(segy
        "${SEGY_SRC}"
        ""
        []
        ""
        "${SEGY_INC}"
        ""
        "1")
