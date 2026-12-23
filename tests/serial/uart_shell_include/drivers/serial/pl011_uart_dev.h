#pragma once

#include <stdint.h>

#define PL011_UARTIOC_RESTORE 0x1442
#define PL011_UARTIOC_STATUS 0x1443
#define PL011_UARTIOC_FLUSH 0x1444

struct pl011_uart_dev_status_s
{
  uint32_t baud_hz;
  uint32_t timeout_us;
  uint8_t flow_control;
  uint8_t configured;
  uint8_t fault;
  uint8_t opens;
  uint8_t reserved[4];
};
