
message(${GREEN} ${CMAKE_CURRENT_SOURCE_DIR} ${RESET})

target_include_directories(${EXE_NAME} SYSTEM PUBLIC
                            ${WINDOWS_INSTALL_X86}/leetide/include
                            ${WINDOWS_INSTALL_X86}/leetide/include/rlottie
                            ${WINDOWS_INSTALL_X86}/leetide/include/opencl
                            ${WINDOWS_INSTALL_X86}/leetide/include/gui
                            ${WINDOWS_INSTALL_X86}/leetide/include/freetype2
)

add_compile_definitions(
    __WIN32__=1
)

if (MSVC)
    add_definitions(-D_CRT_NONSTDC_NO_DEPRECATE)
    add_definitions(-D_CRT_SECURE_NO_DEPRECATE)
    target_compile_options(${EXE_NAME} PRIVATE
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
        "/MDd"
    )

    target_link_options(${EXE_NAME} PRIVATE
        "/SUBSYSTEM:CONSOLE"
        # "/ENTRY:mainCRTStartup"
        "/ENTRY:WinMainCRTStartup"
    )
endif()

message(${YELLOW} ${WINDOWS_INSTALL_X86} ${RESET})

find_library(LEETIDE_WINDOWS NAMES leetide_ext_gui_windows PATHS ${WINDOWS_INSTALL_X86}/leetide/lib NO_DEFAULT_PATH)
message(${LEETIDE_WINDOWS})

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

find_library(OPENCL NAMES OpenCL.lib PATHS ${WINDOWS_INSTALL_X86}/leetide/lib/opencl NO_DEFAULT_PATH)
message(${GREEN} OPENCL=${OPENCL} ${RESET})

target_link_libraries(${EXE_NAME} 
                    ${LEETIDE_WINDOWS}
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

set(DESTINATION_DIR Debug)

file(GLOB OPENCL_DLL ${WINDOWS_INSTALL_X86}/leetide/lib/opencl/*.dll)
file(COPY ${OPENCL_DLL} DESTINATION ${DESTINATION_DIR})

file(GLOB FFMPEG_DLL ${WINDOWS_INSTALL_X86}/leetide/lib/ffmpeg/*.dll)
file(COPY ${FFMPEG_DLL} DESTINATION ${DESTINATION_DIR})

file(GLOB FREETYPE_DLL ${WINDOWS_INSTALL_X86}/leetide/lib/freetype2/x64/*.dll)
file(COPY ${FREETYPE_DLL} DESTINATION ${DESTINATION_DIR})

file(GLOB JPEG_DLL ${WINDOWS_INSTALL_X86}/leetide/lib/libjpeg/*.dll)
file(COPY ${JPEG_DLL} DESTINATION ${DESTINATION_DIR})

file(GLOB PNG_DLL ${WINDOWS_INSTALL_X86}/leetide/lib/libpng16/*.dll)
file(COPY ${PNG_DLL} DESTINATION ${DESTINATION_DIR})

file(GLOB RLOTTIE_DLL ${WINDOWS_INSTALL_X86}/leetide/lib/rlottie/*.dll)
file(COPY ${RLOTTIE_DLL} DESTINATION ${DESTINATION_DIR})

file(GLOB SDL2_DLL ${WINDOWS_INSTALL_X86}/leetide/lib/SDL2/x64/*.dll)
file(COPY ${SDL2_DLL} DESTINATION ${DESTINATION_DIR})

file(GLOB ZLIB_DLL ${WINDOWS_INSTALL_X86}/leetide/lib/zlib/x64/*.dll)
file(COPY ${ZLIB_DLL} DESTINATION ${DESTINATION_DIR})

file(GLOB UI_FILES ${CMAKE_SOURCE_DIR}/ui/*.xml)
file(COPY ${UI_FILES} DESTINATION ${DESTINATION_DIR}/ui)

file(COPY ${CMAKE_SOURCE_DIR}/fonts DESTINATION ${DESTINATION_DIR})
file(COPY ${CMAKE_SOURCE_DIR}/images DESTINATION ${DESTINATION_DIR})