#! /usr/bin/bash

clean() {
    rm -rf $1/.cache $1/dist $1/node_modules $1/lv_font_conv
}

clean .
