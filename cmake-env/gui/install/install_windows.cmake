
message(${YELLOW} "install gui..." ${RESET})

install(FILES
        ${CMAKE_SOURCE_DIR}/Debug/leetide_ext_gui_windows.lib
        ${CMAKE_SOURCE_DIR}/Debug/leetide_ext_gui_windows.pdb
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib
)

install(DIRECTORY 
        ${CMAKE_SOURCE_DIR}/animation
        ${CMAKE_SOURCE_DIR}/basic
        ${CMAKE_SOURCE_DIR}/bindings
        ${CMAKE_SOURCE_DIR}/core
        ${CMAKE_SOURCE_DIR}/controls
        ${CMAKE_SOURCE_DIR}/events
        ${CMAKE_SOURCE_DIR}/hal
        ${CMAKE_SOURCE_DIR}/icons
        ${CMAKE_SOURCE_DIR}/styles
        ${CMAKE_SOURCE_DIR}/window
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/gui
        FILES_MATCHING PATTERN "*.h"
)

install(FILES
        ${CMAKE_SOURCE_DIR}/ltd-gui.h
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/gui
)