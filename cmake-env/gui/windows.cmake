
set(OUT_LIB_NAME ${LEETIDE_GUI_NAME}_windows)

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
    # CONFIG_USE_OPENCL=1
)

if (MSVC)
    add_definitions(-D_CRT_NONSTDC_NO_DEPRECATE)
    add_definitions(-D_CRT_SECURE_NO_DEPRECATE)
    target_compile_options(${OUT_LIB_NAME} PRIVATE
        "/std:c++17"
        "/std:c17"
        "/utf-8"
        "/fp:except"
        "/wd4819"
        "/wd4267"
        "/wd4244"
        "/wd4013"
        "/wd4047"
        "/wd4996"
        "/wd4018"
        "/wd4334"
        "/wd4146"
        "/wd4090"
        "/wd4033"
        "/wd4715"
        "/wd4716"
        "/wd4700"
        "/wd4102"
    )
endif()

target_include_directories(${OUT_LIB_NAME} SYSTEM PUBLIC
                            ${CMAKE_SOURCE_DIR}
                            ${CMAKE_SOURCE_DIR}/3rd

                            ${WINDOWS_INSTALL_X86}/leetide/include
                            ${WINDOWS_INSTALL_X86}/leetide/include/SDL2
                            ${WINDOWS_INSTALL_X86}/leetide/include/freetype2

                            # ffmpeg library include
                            ${WINDOWS_INSTALL_X86}/leetide/include/ffmpeg
                            ${WINDOWS_INSTALL_X86}/leetide/include/ffmpeg/libavcodec
                            ${WINDOWS_INSTALL_X86}/leetide/include/ffmpeg/libavformat
                            ${WINDOWS_INSTALL_X86}/leetide/include/ffmpeg/libavutil
                            ${WINDOWS_INSTALL_X86}/leetide/include/ffmpeg/libswscale

                            ${WINDOWS_INSTALL_X86}/leetide/include/libpng16
                            ${WINDOWS_INSTALL_X86}/leetide/include/rlottie
                            ${WINDOWS_INSTALL_X86}/leetide/include/libjpeg

                            ${WINDOWS_INSTALL_X86}/leetide/include/opencl
                            )

find_library(FREETYPE NAMES freetype.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/freetype2/x64 NO_DEFAULT_PATH)
message(${GREEN} FREETYPE=${FREETYPE} ${RESET})

find_library(RLOTTIE NAMES rlottie.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/rlottie NO_DEFAULT_PATH)
message(${GREEN} RLOTTIE=${RLOTTIE} ${RESET})

find_library(FFMPEG_AVCODEC NAMES avcodec.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/ffmpeg NO_DEFAULT_PATH)
message(${GREEN} FFMPEG_AVCODEC=${FFMPEG_AVCODEC} ${RESET})

find_library(FFMPEG_AVFORMAT NAMES avformat.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/ffmpeg NO_DEFAULT_PATH)
message(${GREEN} FFMPEG_AVFORMAT=${FFMPEG_AVFORMAT} ${RESET})

find_library(FFMPEG_AVUTIL NAMES avutil.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/ffmpeg NO_DEFAULT_PATH)
message(${GREEN} FFMPEG_AVUTIL=${FFMPEG_AVUTIL} ${RESET})

find_library(FFMPEG_SWSCALE NAMES swscale.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/ffmpeg NO_DEFAULT_PATH)
message(${GREEN} FFMPEG_SWSCALE=${FFMPEG_SWSCALE} ${RESET})

find_library(JPEG NAMES jpeg.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/libjpeg NO_DEFAULT_PATH)
message(${GREEN} JPEG=${JPEG} ${RESET})

find_library(SDL2 NAMES SDL2.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/SDL2/x64 NO_DEFAULT_PATH)
message(${GREEN} SDL2=${SDL2} ${RESET})

find_library(PNG NAMES libpng16.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/libpng16 NO_DEFAULT_PATH)
message(${GREEN} PNG=${PNG} ${RESET})

if(CONFIG_USE_SDL_DRAW)
    find_library(SDL2_IMAGE NAMES libSDL2_image.so PATHS /usr/local/leetide/lib NO_DEFAULT_PATH)
    message(${GREEN} SDL2_IMAGE=${SDL2_IMAGE} ${RESET})
endif()

find_library(OPENCL NAMES OpenCL.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/opencl NO_DEFAULT_PATH)
message(${GREEN} OPENCL=${OPENCL} ${RESET})

target_link_libraries(${OUT_LIB_NAME}
                        ${SDL2}
                        ${FREETYPE}
                        ${RLOTTIE}
                        ${FFMPEG_AVCODEC}
                        ${FFMPEG_AVFORMAT}
                        ${FFMPEG_AVUTIL}
                        ${FFMPEG_SWSCALE}
                        ${JPEG}
                        ${PNG}
                        ${OPENCL}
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