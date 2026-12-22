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
#define TIOCMGET _TIOC(0x001f)
#define TIOCMSET _TIOC(0x0020)
#define TIOCMBIC _TIOC(0x0021)
#define TIOCMBIS _TIOC(0x0022)
#define TIOCMIWAIT _TIOC(0x0029)
#define TIOCGICOUNT _TIOC(0x002a)

#define TIOCM_LE  (1 << 0)
#define TIOCM_DTR (1 << 1)
#define TIOCM_RTS (1 << 2)
#define TIOCM_ST  (1 << 3)
#define TIOCM_SR  (1 << 4)
#define TIOCM_CTS (1 << 5)
#define TIOCM_CAR (1 << 6)
#define TIOCM_RNG (1 << 7)
#define TIOCM_DSR (1 << 8)

struct serial_icounter_struct
{
  int cts;
  int dsr;
  int rng;
  int dcd;
  int rx;
  int tx;
  int frame;
  int overrun;
  int parity;
  int brk;
  int buf_overrun;
  int reserved[9];
};
