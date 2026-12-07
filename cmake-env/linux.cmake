
set(OUT_LIB_NAME ${LEETIDE_GUI_NAME}_linux)

file(GLOB_RECURSE CORE_SOURCES
    ${CMAKE_SOURCE_DIR}/core/display/*.c
    ${CMAKE_SOURCE_DIR}/core/draw/*.c
    ${CMAKE_SOURCE_DIR}/core/font/*.c
    ${CMAKE_SOURCE_DIR}/core/libs/*.c
    ${CMAKE_SOURCE_DIR}/core/misc/*.c
    ${CMAKE_SOURCE_DIR}/core/others/*.c
    ${CMAKE_SOURCE_DIR}/core/themes/*.c
    ${CMAKE_SOURCE_DIR}/core/tick/*.c
    
    ${CMAKE_SOURCE_DIR}/core/lv_group.c
    ${CMAKE_SOURCE_DIR}/core/lv_init.c
    ${CMAKE_SOURCE_DIR}/core/ltd_obj_class.c
    ${CMAKE_SOURCE_DIR}/core/ltd_obj_draw.c
    ${CMAKE_SOURCE_DIR}/core/ltd_obj_event.c
    ${CMAKE_SOURCE_DIR}/core/lv_obj_id_builtin.c
    ${CMAKE_SOURCE_DIR}/core/lv_obj_pos.c
    ${CMAKE_SOURCE_DIR}/core/lv_obj_property.c
    ${CMAKE_SOURCE_DIR}/core/lv_obj_scroll.c
    ${CMAKE_SOURCE_DIR}/core/lv_obj_style_gen.c
    ${CMAKE_SOURCE_DIR}/core/lv_obj_style.c
    ${CMAKE_SOURCE_DIR}/core/ltd_obj_tree.c
    ${CMAKE_SOURCE_DIR}/core/lv_obj.c
    ${CMAKE_SOURCE_DIR}/core/lv_refr.c
)


file(GLOB_RECURSE SOURCES
    ${CORE_SOURCES}
    ${CMAKE_SOURCE_DIR}/ltd-gui-main.c
    ${CMAKE_SOURCE_DIR}/basic/*.c
    ${CMAKE_SOURCE_DIR}/colors/*.c
    ${CMAKE_SOURCE_DIR}/controls/*.c
    ${CMAKE_SOURCE_DIR}/events/*.c
    ${CMAKE_SOURCE_DIR}/hal/*.c
    ${CMAKE_SOURCE_DIR}/icons/*.c
    ${CMAKE_SOURCE_DIR}/styles/*.c
    ${CMAKE_SOURCE_DIR}/window/*.c
    ${CMAKE_SOURCE_DIR}/bindings/*.c
)
# message(SOURCES=${SOURCES})


if (CONFIG_BUILD_SHARED)
    add_library(${OUT_LIB_NAME} SHARED ${SOURCES})
    message(${YELLOW} "编译目标为 shared" ${RESET})
elseif(CONFIG_BUILD_STATIC)
    add_library(${OUT_LIB_NAME} STATIC ${SOURCES})
    message(${YELLOW} "编译目标为 static" ${RESET})
endif()

add_compile_definitions(
    CONFIG_LV_USE_COLOR_DEPTH_16=1
    CONFIG_COLOR_DEPTH=16
)

target_include_directories(${OUT_LIB_NAME} SYSTEM PUBLIC
                            ${CMAKE_SOURCE_DIR}
                            ${CMAKE_SOURCE_DIR}/3rd

                            ${LINUX_INSTALL_LOCAL}/leetide/include
                            ${LINUX_INSTALL_LOCAL}/leetide/include/SDL2
                            ${LINUX_INSTALL_LOCAL}/leetide/include/freetype2

                            # ffmpeg library include
                            ${LINUX_INSTALL_LOCAL}/leetide/include/ffmpeg
                            ${LINUX_INSTALL_LOCAL}/leetide/include/ffmpeg/libavcodec
                            ${LINUX_INSTALL_LOCAL}/leetide/include/ffmpeg/libavformat
                            ${LINUX_INSTALL_LOCAL}/leetide/include/ffmpeg/libavutil
                            ${LINUX_INSTALL_LOCAL}/leetide/include/ffmpeg/libswscale

                            ${LINUX_INSTALL_LOCAL}/leetide/include/libpng16
                            ${LINUX_INSTALL_LOCAL}/leetide/include/rlottie
                            ${LINUX_INSTALL_LOCAL}/leetide/include/libjpeg

                            ${LINUX_INSTALL_LOCAL}/leetide/include/opencl
                            )

find_library(libm_LIBRARY NAMES libm.so PATHS /lib/x86_64-linux-gnu/ NO_DEFAULT_PATH)
message(${GREEN} ${libm_LIBRARY} ${RESET})

find_library(FREETYPE NAMES libfreetype.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib/x86_64-linux-gnu NO_DEFAULT_PATH)
message(${GREEN} FREETYPE=${FREETYPE} ${RESET})

find_library(RLOTTIE NAMES librlottie.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
message(${GREEN} RLOTTIE=${RLOTTIE} ${RESET})

find_library(FFMPEG_AVCODEC NAMES libavcodec.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
message(${GREEN} FFMPEG_AVCODEC=${FFMPEG_AVCODEC} ${RESET})

find_library(FFMPEG_AVFORMAT NAMES libavformat.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
message(${GREEN} FFMPEG_AVFORMAT=${FFMPEG_AVFORMAT} ${RESET})

find_library(FFMPEG_AVUTIL NAMES libavutil.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
message(${GREEN} FFMPEG_AVUTIL=${FFMPEG_AVUTIL} ${RESET})

find_library(FFMPEG_SWSCALE NAMES libswscale.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
message(${GREEN} FFMPEG_SWSCALE=${FFMPEG_SWSCALE} ${RESET})

find_library(JPEG NAMES libjpeg.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
message(${GREEN} JPEG=${JPEG} ${RESET})

find_library(SDL2 NAMES libSDL2.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
message(${GREEN} SDL2=${SDL2} ${RESET})

find_library(PNG NAMES libpng.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
message(${GREEN} PNG=${PNG} ${RESET})

if(CONFIG_USE_SDL_DRAW)
    find_library(SDL2_IMAGE NAMES libSDL2_image.so PATHS ${LINUX_INSTALL_LOCAL}/leetide/lib NO_DEFAULT_PATH)
    message(${GREEN} SDL2_IMAGE=${SDL2_IMAGE} ${RESET})
endif()

target_link_libraries(${OUT_LIB_NAME}
                        ${SDL2}
                        ${libm_LIBRARY}
                        ${FREETYPE}
                        ${RLOTTIE}
                        ${FFMPEG_AVCODEC}
                        ${FFMPEG_AVFORMAT}
                        ${FFMPEG_AVUTIL}
                        ${FFMPEG_SWSCALE}
                        ${JPEG}
                        ${PNG}
                        )

if(CONFIG_USE_SDL_DRAW)
    target_link_libraries(${OUT_LIB_NAME}
                        ${SDL2_IMAGE}
                        )
endif()


set_target_properties(
    ${OUT_LIB_NAME}
    PROPERTIES OUTPUT_NAME ${OUT_LIB_NAME}
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    VERSION ${LIB_VERSION}
    SOVERSION ${LIB_SOVERSION}
)