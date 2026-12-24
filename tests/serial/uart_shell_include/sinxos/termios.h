#pragma once

#include <stdint.h>

#define CS5 0x00u
#define IGNBRK 0x1u
#define BRKINT 0x2u
#define ISTRIP 0x20u
#define INPCK 0x10u
#define INLCR 0x40u
#define IGNCR 0x80u
#define ICRNL 0x100u
#define CS6 0x10u
#define CS7 0x20u
#define CS8 0x30u
#define CSTOPB 0x40u
#define CREAD 0x80u
#define PARENB 0x100u
#define PARODD 0x200u
#define CLOCAL 0x400u
#define CRTSCTS 0x800u
#define VMIN 6
#define VTIME 5
#define NCCS 12

typedef unsigned int tcflag_t;
typedef unsigned char cc_t;
typedef unsigned long speed_t;

struct termios
{
  tcflag_t c_iflag;
  tcflag_t c_oflag;
  tcflag_t c_cflag;
  tcflag_t c_lflag;
  cc_t c_cc[NCCS];
  speed_t c_speed;
};
