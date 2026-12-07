#! /bin/bash

find . -name "*.o" | xargs rm -f
find . -name "*.lo" | xargs rm -f
find . -name "*.Po" | xargs rm -f
find . -name "*.Plo" | xargs rm -f
find . -name "*.so" | xargs rm -f
find . -name "*.so.*" | xargs rm -f
find . -name ".deps" | xargs rm -rf
find . -name ".libs" | xargs rm -rf

rm -rf  config.h \
        config.log \
        config.status \
        libpng-config \
        libpng.pc \
        libpng.vers \
        libpng16-config \
        libpng16.la \
        libpng16.pc \
        libtool \
        Makefile \
        png-fix-itxt \
        pngcp \
        pngfix \
        pngimage \
        pnglibconf.c \
        pnglibconf.h \
        pnglibconf.out \
        pngprefix.h \
        pngstest \
        pngtest \
        pngunknown \
        pngvalid \
        stamp-h1 \
        timepng
