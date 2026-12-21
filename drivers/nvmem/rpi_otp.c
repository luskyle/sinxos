/****************************************************************************
 * drivers/nvmem/rpi_otp.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent read-only implementation of the Raspberry Pi firmware user OTP
 * property.  Protocol reference: Raspberry Pi Linux rpi-6.6.y
 * drivers/nvmem/raspberrypi-otp.c at commit
 * bba53a117a4a5c29da892962332ff1605990e17a, SHA-256
 * 984cca94c0e3be0aff3ebb3395e17a2f41791b47cc279c58f458b837f08f3922.
 * No downstream source was copied.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/string.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "rpi_otp.h"

#define RPI_OTP_GET_USER 0x00030024u
#define RPI_OTP_VALUE_WORDS (3u + RPI_OTP_CHUNK_WORDS)
#define RPI_OTP_HEADER_WORDS 3u

static bool valid(const struct rpi_otp_s *otp)
{
  return otp != NULL && otp->identity == otp &&
         otp->mailbox_base != 0 && (otp->mailbox_base & 3u) == 0 &&
         otp->mailbox_bus_address != 0 &&
         (otp->mailbox_bus_address & 15u) == 0 &&
         otp->words != 0 && otp->words <= RPI_OTP_MAX_WORDS;
}

int rpi_otp_initialize(struct rpi_otp_s *otp, uintptr_t mailbox_base,
                       uint32_t mailbox_bus_address, uint32_t block,
                       uint32_t words)
{
  if (otp == NULL || mailbox_base == 0 || (mailbox_base & 3u) != 0 ||
      mailbox_bus_address == 0 || (mailbox_bus_address & 15u) != 0 ||
      words == 0 || words > RPI_OTP_MAX_WORDS)
    {
      return -EINVAL;
    }
  if (otp->identity != NULL)
    {
      return -EBUSY;
    }
  struct rpi_otp_s local =
    {
      mailbox_base,
      mailbox_bus_address,
      block,
      words,
      otp
    };
  *otp = local;
  return 0;
}

int rpi_otp_uninitialize(struct rpi_otp_s *otp)
{
  if (!valid(otp))
    {
      return -ENODEV;
    }
  memset(otp, 0, sizeof(*otp));
  return 0;
}

int rpi_otp_read(struct rpi_otp_s *otp, unsigned int offset,
                 void *buffer, size_t length)
{
  if (!valid(otp))
    {
      return -ENODEV;
    }
  if ((offset & 3u) != 0 || (length & 3u) != 0 ||
      (length != 0 && buffer == NULL))
    {
      return -EINVAL;
    }
  if (length == 0)
    {
      return 0;
    }
  if (length > (size_t)otp->words * sizeof(uint32_t))
    {
      return -ERANGE;
    }
  size_t first = (size_t)(offset / sizeof(uint32_t));
  size_t requested = length / sizeof(uint32_t);
  if (first > otp->words || requested > otp->words - first)
    {
      return -ERANGE;
    }
  uint8_t *temporary = kmm_zalloc(length);
  if (temporary == NULL)
    {
      return -ENOMEM;
    }

  uint32_t value[RPI_OTP_VALUE_WORDS];
  size_t done = 0;
  size_t word_index = first;
  int ret = 0;
  while (done < requested)
    {
      size_t remaining = requested - done;
      size_t chunk = remaining > RPI_OTP_CHUNK_WORDS ?
                     RPI_OTP_CHUNK_WORDS : remaining;
      unsigned int response_words = 0;
      memset(value, 0, sizeof(value));
      value[0] = otp->block;
      value[1] = (uint32_t)word_index;
      value[2] = (uint32_t)chunk;
      ret = bcm2835_mailbox_property(
        otp->mailbox_base, otp->mailbox_bus_address, RPI_OTP_GET_USER,
        value, RPI_OTP_VALUE_WORDS, &response_words);
      if (ret < 0)
        {
          break;
        }
      if (response_words < RPI_OTP_HEADER_WORDS + chunk ||
          response_words > RPI_OTP_VALUE_WORDS)
        {
          ret = -EIO;
          break;
        }
      memcpy(temporary + done * sizeof(uint32_t),
             value + RPI_OTP_HEADER_WORDS, chunk * sizeof(uint32_t));
      done += chunk;
      word_index += chunk;
    }
  if (ret == 0)
    {
      memcpy(buffer, temporary, length);
    }
  kmm_free(temporary);
  return ret;
}
