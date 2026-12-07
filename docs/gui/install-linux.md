# install on linux

单独安装某一模块

### install meson

```bash
sudo pip3 install meson==1.5.1
```

### compile SDL2

```bash
cd 3rd/SDL2

./configure
make
sudo make install
```

### compile freetype2

```bash
meson . _b --prefix=/usr/local/leetide
ninja -C _b/
ninja -C _b/ install
```

### compile zlib

```bash
sh configure
make
sudo make install
```

### compile ffmpeg

```bash
./configure --disable-all --disable-autodetect --disable-podpages --disable-asm --enable-avcodec --enable-avformat --enable-decoders --enable-encoders --enable-demuxers --enable-parsers --enable-protocol='file' --enable-swscale --enable-zlib --disable-static --enable-shared --enable-small

make
sudo make install
```

### compile libpng

```bash
./configure
make
sudo make install
```

### compile libjpeg-turbo

```
cmake -G Ninja . -DCMAKE_INSTALL_PREFIX=/usr/local/leetide
ninja
sudo ninja install
```

### compile rlottie

```bash
cmake -G Ninja .
ninja -j 2
sudo ninja install
```
