#! /usr/bin/bash

sh clean.sh
cmake -G Ninja . -D__linux__=1
ninja