#pragma once

#include "sinxos/fs/ioctl.h"

#define TCGETS  _TIOC(0x0001)
#define TCSETS  _TIOC(0x0002)
#define TCSETSW _TIOC(0x0003)
#define TCSETSF _TIOC(0x0004)
#define TCFLSH  _TIOC(0x0014)
#define TCDRN   _TIOC(0x0015)
#define TCSBRK  _TIOC(0x000d)
#define TCSBRKP _TIOC(0x000e)
#define TIOCSBRK _TIOC(0x000f)
#define TIOCCBRK _TIOC(0x0010)
