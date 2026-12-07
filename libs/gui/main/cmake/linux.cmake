
message(${GREEN} ${CMAKE_CURRENT_SOURCE_DIR} ${RESET})

target_include_directories(${EXE_NAME} SYSTEM PUBLIC
                            ${LINUX_INSTALL_LOCAL}/leetide/include
                            ${LINUX_INSTALL_LOCAL}/leetide/include/rlottie
                            ${LINUX_INSTALL_LOCAL}/leetide/include/opencl
                            ${LINUX_INSTALL_LOCAL}/leetide/include/gui
                            ${LINUX_INSTALL_LOCAL}/leetide/include/freetype2
)

add_compile_definitions(
    __linux__=1
)


find_library(LEETIDE_GUI NAMES libleetide_ext_gui_linux.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib)
message(${LEETIDE_GUI})


target_link_libraries(${EXE_NAME} 
                    ${LEETIDE_GUI}
)

set(DESTINATION_DIR Debug)

file(GLOB UI_FILES ${CMAKE_SOURCE_DIR}/ui/*.xml)
file(COPY ${UI_FILES} DESTINATION ${DESTINATION_DIR}/ui)

file(COPY ${CMAKE_SOURCE_DIR}/fonts DESTINATION ${DESTINATION_DIR})
file(COPY ${CMAKE_SOURCE_DIR}/images DESTINATION ${DESTINATION_DIR})