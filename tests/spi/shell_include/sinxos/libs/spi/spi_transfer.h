#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sinxos/sys/types.h>

#define _SPIIOC(n) (n)
#define SPIIOC_TRANSFER _SPIIOC(0x0001)

#define SPIDEV_ID(type, index) \
  ((((uint32_t)(type) & 0xffffu) << 16u) | ((uint32_t)(index) & 0xffffu))
#define SPIDEVTYPE_USER 24u
#define SPIDEV_USER(index) SPIDEV_ID(SPIDEVTYPE_USER, index)

struct spi_trans_s
{
  bool deselect;
  useconds_t delay;
  size_t nwords;
  const void *txbuffer;
  void *rxbuffer;
};

struct spi_sequence_s
{
  uint32_t dev;
  uint8_t mode;
  uint8_t nbits;
  uint8_t ntrans;
  uint32_t frequency;
  struct spi_trans_s *trans;
};
