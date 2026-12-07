#! /usr/bin/bash

yarn
yarn build
yarn pkg

sudo cp lv_font_conv /bin/
