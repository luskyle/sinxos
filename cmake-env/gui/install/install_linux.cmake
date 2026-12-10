install(FILES
        lib${OUT_LIB_NAME}.so
        lib${OUT_LIB_NAME}.so.${LIB_VERSION}
        lib${OUT_LIB_NAME}.so.${LIB_SOVERSION}
        DESTINATION ${LINUX_INSTALL_LOCAL}/sinxos/lib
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
        DESTINATION ${LINUX_INSTALL_LOCAL}/sinxos/include/gui
        FILES_MATCHING PATTERN "*.h"
)

install(FILES
        ${CMAKE_SOURCE_DIR}/sinxos-gui.h
        DESTINATION ${LINUX_INSTALL_LOCAL}/sinxos/include/gui
)