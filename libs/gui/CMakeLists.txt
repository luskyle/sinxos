
file(GLOB_RECURSE FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/bindings/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/controls/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/events/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/input/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/styles/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sinxos-gui-init.c
)

target_sources(gui PUBLIC ${FILES})