#pragma once

#define TCSETS 0x5402
#define TCGETS 0x5401
#define TCSBRK 0x540d
#define TIOCMSET 0x5418
#define TIOCMGET 0x5415
#define TIOCMIWAIT 0x5428
#define TIOCGICOUNT 0x5429
#define TIOCM_CTS 0x020
#define TIOCM_RTS 0x004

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
