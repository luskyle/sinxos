#pragma once

#define O_RDONLY (1 << 0)
#define O_WRONLY (1 << 1)
#define O_RDWR (O_RDONLY | O_WRONLY)
#define O_CREAT (1 << 2)
#define O_TRUNC (1 << 5)
#define O_NOFOLLOW (1 << 12)
