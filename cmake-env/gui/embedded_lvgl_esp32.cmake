
file(GLOB_RECURSE LVGL_SOURCE
    ${COMPONENT_DIR}/3rd/lvgl/src/core/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/display/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/draw/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/drivers/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/font/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/indev/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/layouts/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/libs/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/misc/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/others/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/stdlib/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/themes/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/tick/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/widgets/*.c
    ${COMPONENT_DIR}/3rd/lvgl/src/lv_init.c
)

file(GLOB_RECURSE SOURCES 
    ${LVGL_SOURCE}
    ${COMPONENT_DIR}/animation/*.c
    ${COMPONENT_DIR}/colors/*.c
    ${COMPONENT_DIR}/controls/*.c
    ${COMPONENT_DIR}/fonts/*.c
    ${COMPONENT_DIR}/icons/*.c
    ${COMPONENT_DIR}/layouts/*.c
    ${COMPONENT_DIR}/styles/*.c
    ${COMPONENT_DIR}/window/*.c
)

idf_component_register(SRCS ${SOURCES}
                        INCLUDE_DIRS . ${COMPONENT_DIR}/
                        INCLUDE_DIRS . ${COMPONENT_DIR}/3rd/esp_freetype/include/
                        INCLUDE_DIRS . ${COMPONENT_DIR}/../
                        )

target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-unused-variable -Wno-unused-function)
message(COMPONENT_LIB=${COMPONENT_LIB})