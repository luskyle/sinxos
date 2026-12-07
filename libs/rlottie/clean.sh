#! /bin/bash

find -name "CMakeFiles" | xargs rm -rf
find -name "cmake_install.cmake" | xargs rm -rf
find -name "CMakeCache.txt" | xargs rm -rf


rm -rf  _b \
        .ninja_deps \
        .ninja_log \
        build.ninja \
        *.so \
        *.so.* \
        rlottie.pc \
        rlottie*.cmake \
        config.h \
        example/lottie2gif
