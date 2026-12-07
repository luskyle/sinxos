#! /bin/bash

find . -name "*.o" | xargs rm -f 
find . -name "*.d" | xargs rm -f
find . -name "*.so" | xargs rm -f
find . -name "*.so.*" | xargs rm -f

rm -rf  ffbuild/.config \
        ffbuild/config.fate \
        ffbuild/config.log \
        ffbuild/config.mak \
        ffbuild/config.sh \
        libswscale/*.pc \
        libswscale/*.ver \
        libswscale/*.version \
        .version \
        config_components.h \
        config.h