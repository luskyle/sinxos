#pragma once

#include <stdint.h>

#define PL011_UARTIOC_RESTORE 0x1442
#define PL011_UARTIOC_STATUS 0x1443
#define PL011_UARTIOC_FLUSH 0x1444
#define PL011_UARTIOC_RX_ERRORS 0x1445
#define PL011_RX_ERROR_FRAME (1u << 0)
#define PL011_RX_ERROR_PARITY (1u << 1)
#define PL011_RX_ERROR_BREAK (1u << 2)
#define PL011_RX_ERROR_OVERRUN (1u << 3)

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
