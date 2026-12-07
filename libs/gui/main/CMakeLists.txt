cmake_minimum_required(VERSION 3.12.4)

set(EXE_NAME test)
project(${EXE_NAME})

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/set_console_output_color.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/debug_feature.cmake)


file(GLOB SRC
    ${CMAKE_SOURCE_DIR}/*.c
    ${CMAKE_SOURCE_DIR}/ui/*.c
)
message(${YELLOW} ${SRC} ${RESET})


add_executable(${EXE_NAME} ${SRC})
message(${YELLOW} CMAKE_CURRENT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR} ${RESET})


if(__linux__)

    set(LINUX_INSTALL_LOCAL "/usr/local")
    set(EXECUTABLE_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/Debug)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/linux.cmake)

elseif(__WIN32__)

    set(WINDOWS_INSTALL_X86 "C:/Program Files (x86)")
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/windows.cmake)

endif()
