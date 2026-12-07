message(${YELLOW} "install sdl2..." ${RESET})

file(GLOB SDL2_INCLUDE
        ${CMAKE_SOURCE_DIR}/3rd/SDL2/release/include/*.h
)

install(FILES
        ${SDL2_INCLUDE}
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/SDL2
)

install(DIRECTORY ${CMAKE_SOURCE_DIR}/3rd/SDL2/release/lib/x64
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/SDL2
)

install(DIRECTORY ${CMAKE_SOURCE_DIR}/3rd/SDL2/release/lib/x86
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/SDL2
)

message(${YELLOW} "install freetype2..." ${RESET})

install(DIRECTORY ${CMAKE_SOURCE_DIR}/3rd/freetype/release/include/freetype
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/freetype2
)

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/freetype/release/include/ft2build.h
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/freetype2
)

install(DIRECTORY ${CMAKE_SOURCE_DIR}/3rd/freetype/release/dll/x86
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/freetype2
)

install(DIRECTORY ${CMAKE_SOURCE_DIR}/3rd/freetype/release/dll/x64
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/freetype2
)

message(${YELLOW} "install zlib..." ${RESET})

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/zlib/Release/zlib.dll
        ${CMAKE_SOURCE_DIR}/3rd/zlib/Release/zlib.exp
        ${CMAKE_SOURCE_DIR}/3rd/zlib/Release/zlib.lib
        ${CMAKE_SOURCE_DIR}/3rd/zlib/Release/zlibstatic.lib
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/zlib/x64
)

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/zlib/zlib.h
        ${CMAKE_SOURCE_DIR}/3rd/zlib/zconf.h
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/zlib
)

message(${YELLOW} "install ffmpeg..." ${RESET})

file(GLOB FFMPEG_LIBS
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/bin/*.dll
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/lib/*.def
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/lib/*.lib
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/lib/*.dll.a
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/bin/*.exe
)

install(FILES
        ${FFMPEG_LIBS}
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/ffmpeg
)

install(DIRECTORY 
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/include/libavcodec
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/include/libavdevice
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/include/libavfilter
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/include/libavformat
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/include/libavutil
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/include/libswresample
        ${CMAKE_SOURCE_DIR}/3rd/ffmpeg/bin/include/libswscale
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/ffmpeg
)

message(${YELLOW} "install libpng..." ${RESET})

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/libpng/png.h
        ${CMAKE_SOURCE_DIR}/3rd/libpng/pngconf.h
        ${CMAKE_SOURCE_DIR}/3rd/libpng/pnglibconf.h
        ${CMAKE_SOURCE_DIR}/3rd/libpng/zlib.h
        ${CMAKE_SOURCE_DIR}/3rd/libpng/zconf.h
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/libpng16
)

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/libpng/Release/libpng16_static.lib
        ${CMAKE_SOURCE_DIR}/3rd/libpng/Release/libpng16.dll
        ${CMAKE_SOURCE_DIR}/3rd/libpng/Release/libpng16.exp
        ${CMAKE_SOURCE_DIR}/3rd/libpng/Release/libpng16.lib
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/libpng16
)

message(${YELLOW} "install libjpeg..." ${RESET})

file(GLOB JPEG_LIBS
        ${CMAKE_SOURCE_DIR}/3rd/libjpeg-turbo/release/*.lib
        ${CMAKE_SOURCE_DIR}/3rd/libjpeg-turbo/release/*.exp
        ${CMAKE_SOURCE_DIR}/3rd/libjpeg-turbo/release/*.dll
)

install(FILES
        ${JPEG_LIBS}
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/libjpeg
)

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/libjpeg-turbo/jconfig.h
        ${CMAKE_SOURCE_DIR}/3rd/libjpeg-turbo/jerror.h
        ${CMAKE_SOURCE_DIR}/3rd/libjpeg-turbo/jmorecfg.h
        ${CMAKE_SOURCE_DIR}/3rd/libjpeg-turbo/jpeglib.h
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/libjpeg
)

message(${YELLOW} "install rlottie..." ${RESET})

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/rlottie/Release/rlottie.lib
        ${CMAKE_SOURCE_DIR}/3rd/rlottie/Release/rlottie.exp
        ${CMAKE_SOURCE_DIR}/3rd/rlottie/Release/rlottie.dll
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/rlottie
)

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/rlottie/inc/rlottie.h
        ${CMAKE_SOURCE_DIR}/3rd/rlottie/inc/rlottie_capi.h
        ${CMAKE_SOURCE_DIR}/3rd/rlottie/inc/rlottiecommon.h
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/rlottie
)

message(${YELLOW} "install opencl..." ${RESET})

install(DIRECTORY 
        ${CMAKE_SOURCE_DIR}/3rd/opencl/release/win64/include/CL
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/include/opencl
)

file(GLOB OPENCL_LIBS
        ${CMAKE_SOURCE_DIR}/3rd/opencl/release/win64/lib/*.lib
)

install(FILES 
        ${OPENCL_LIBS}
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/opencl
)

install(FILES
        ${CMAKE_SOURCE_DIR}/3rd/opencl/release/win64/bin/OpenCL.dll
        DESTINATION ${WINDOWS_INSTALL_X86}/leetide/lib/opencl
)
