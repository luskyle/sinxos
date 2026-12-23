#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BCM2835_I2SIOC_SET_FORMAT 0x1430
#define BCM2835_I2SIOC_STATUS 0x1433
#define BCM2835_I2SIOC_RESTORE 0x1432
#define I2S_TEST_TX 1u
#define I2S_TEST_RX 2u
#define BCM2835_I2S_TX I2S_TEST_TX
#define BCM2835_I2S_RX I2S_TEST_RX

struct bcm2835_i2s_dev_s
{
  int reserved;
};

struct bcm2835_i2s_dev_format_s
{
  uint32_t sample_rate_hz;
  uint32_t timeout_us;
  uint8_t data_bits;
  uint8_t direction;
  uint8_t reserved[2];
};

struct bcm2835_i2s_dev_status_s
{
  uint32_t sample_rate_hz;
  uint32_t timeout_us;
  uint8_t data_bits;
  uint8_t direction;
  uint8_t configured;
  uint8_t fault;
  uint8_t opens;
  uint8_t reserved[3];
};
