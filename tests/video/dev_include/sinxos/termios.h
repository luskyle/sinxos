#pragma once

#define CSIZE      (3u << 4)
#define IGNBRK     (1u << 0)
#define BRKINT     (1u << 1)
#define ISTRIP     (1u << 5)
#define INPCK      (1u << 4)
#define INLCR      (1u << 6)
#define IGNCR      (1u << 7)
#define ICRNL      (1u << 8)
#define CS5        (0u << 4)
#define CS6        (1u << 4)
#define CS7        (2u << 4)
#define CS8        (3u << 4)
#define CSTOPB     (1u << 6)
#define CREAD      (1u << 7)
#define PARENB     (1u << 8)
#define PARODD     (1u << 9)
#define HUPCL      (1u << 10)
#define CLOCAL     (1u << 11)
#define CCTS_OFLOW (1u << 29)
#define CRTS_IFLOW (1u << 31)
#define CRTSCTS    (CCTS_OFLOW | CRTS_IFLOW)

#define VMIN       6
#define VTIME      5
#define NCCS       12

#define B50        0000001u
#define B75        0000002u
#define B110       0000003u
#define B134       0000004u
#define B150       0000005u
#define B200       0000006u
#define B300       0000007u
#define B600       0000010u
#define B1200      0000011u
#define B1800      0000012u
#define B2400      0000013u
#define B4800      0000014u
#define B9600      0000015u
#define B19200     0000016u
#define B38400     0000017u
#define B57600     0010001u
#define B115200    0010002u
#define B230400    0010003u
#define B460800    0010004u
#define B500000    0010005u
#define B576000    0010006u
#define B921600    0010007u
#define B1000000   0010010u
#define B1152000   0010011u
#define B1500000   0010012u
#define B2000000   0010013u
#define B2500000   0010014u
#define B3000000   0010015u
#define B3500000   0010016u
#define B4000000   0010017u

#define TCSANOW    0
#define TCSADRAIN  1
#define TCSAFLUSH  2
#define TCIFLUSH   0
#define TCOFLUSH   1
#define TCIOFLUSH  2

typedef unsigned long speed_t;
typedef unsigned int tcflag_t;
typedef unsigned char cc_t;

struct termios
{
  tcflag_t c_iflag;
  tcflag_t c_oflag;
  tcflag_t c_cflag;
  tcflag_t c_lflag;
  cc_t c_cc[NCCS];
  speed_t c_speed;
};
