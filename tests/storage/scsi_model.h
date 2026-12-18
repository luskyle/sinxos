/****************************************************************************
 * tests/storage/scsi_model.h
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Scripted target, shared by CPU transport tests and the USB wire model.
 * Expected commands are prepared BEFORE issuing any production command.
 ****************************************************************************/

#pragma once

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/storage/scsi.h"

struct target_step_s
{
  uint8_t cdb[16];
  size_t cdb_length;
  size_t allocation;
  uint8_t reply[252];
  size_t relevant;
  unsigned int status;
  int error;
  bool read;
  uint64_t lba;
  uint32_t block_size;
};

static struct
{
  struct target_step_s steps[128];
  size_t count;
  size_t next;
  unsigned int commands;
} target;

static void target_start(void)
{
  memset(&target, 0, sizeof(target));
}

static struct target_step_s *target_add(uint8_t opcode, size_t cdb_length,
                                         size_t allocation, size_t relevant)
{
  assert(target.count < sizeof(target.steps) / sizeof(target.steps[0]));
  struct target_step_s *s = &target.steps[target.count++];
  s->cdb[0] = opcode;
  s->cdb_length = cdb_length;
  s->allocation = allocation;
  s->relevant = relevant;
  return s;
}

static struct target_step_s *target_inquiry(bool protect)
{
  struct target_step_s *s = target_add(0x12, 6, 36, 36);
  s->cdb[4] = 36;
  const uint8_t reply[] =
    {
      0, 0x80, 6, 2, 31, 0, 0, 0,
      'S','I','N','X',' ',' ',' ',' ',
      'M','O','D','E','L',' ','D','I','S','K',' ',' ',' ',' ',' ',' ',
      '1','.','0',' '
    };
  memcpy(s->reply, reply, sizeof(reply));
  if (protect) { s->reply[5] = 1; }
  return s;
}

static struct target_step_s *target_tur(void)
{
  return target_add(0, 6, 0, 0);
}

static struct target_step_s *target_capacity10(uint32_t last, uint32_t size)
{
  struct target_step_s *s = target_add(0x25, 10, 8, 8);
  s->reply[0] = last >> 24; s->reply[1] = last >> 16;
  s->reply[2] = last >> 8; s->reply[3] = last;
  s->reply[4] = size >> 24; s->reply[5] = size >> 16;
  s->reply[6] = size >> 8; s->reply[7] = size;
  return s;
}

static struct target_step_s *target_capacity16(uint64_t last, uint32_t size)
{
  struct target_step_s *s = target_add(0x9e, 16, 32, 32);
  s->cdb[1] = 0x10;
  s->cdb[13] = 32;
  for (unsigned int i = 0; i < 8; i++) { s->reply[i] = last >> (56u - 8u * i); }
  s->reply[8] = size >> 24; s->reply[9] = size >> 16;
  s->reply[10] = size >> 8; s->reply[11] = size;
  return s;
}

static void target_probe(uint64_t last, uint32_t size, bool protect)
{
  target_inquiry(protect);
  target_tur();
  target_capacity10(last >= UINT32_MAX ? UINT32_MAX : last, size);
  if (last >= UINT32_MAX || protect) { target_capacity16(last, size); }
}

static struct target_step_s *target_read(bool use16, uint64_t lba,
                                           uint32_t blocks, uint32_t size)
{
  assert(blocks != 0 && (use16 || (lba <= UINT32_MAX && blocks <= 65535)));
  struct target_step_s *s = target_add(use16 ? 0x88 : 0x28, use16 ? 16 : 10,
                                       (size_t)blocks * size, (size_t)blocks * size);
  s->read = true;
  s->lba = lba;
  s->block_size = size;
  if (use16)
    {
      for (unsigned int i = 0; i < 8; i++) { s->cdb[2 + i] = lba >> (56u - 8u * i); }
      s->cdb[10] = blocks >> 24; s->cdb[11] = blocks >> 16;
      s->cdb[12] = blocks >> 8; s->cdb[13] = blocks;
    }
  else
    {
      s->cdb[2] = lba >> 24; s->cdb[3] = lba >> 16;
      s->cdb[4] = lba >> 8; s->cdb[5] = lba;
      s->cdb[7] = blocks >> 8; s->cdb[8] = blocks;
    }
  return s;
}

static struct target_step_s *target_sense(uint8_t code, uint8_t key,
                                            uint8_t asc, uint8_t ascq)
{
  bool descriptor = code == 0x72 || code == 0x73;
  struct target_step_s *s = target_add(3, 6, 252, descriptor ? 8 : 18);
  s->cdb[4] = 252;
  s->reply[0] = code;
  s->reply[descriptor ? 1 : 2] = key;
  s->reply[descriptor ? 2 : 12] = asc;
  s->reply[descriptor ? 3 : 13] = ascq;
  s->reply[7] = descriptor ? 0 : 10;
  return s;
}

static struct target_step_s *target_accept(const uint8_t *cdb, size_t size,
                                             size_t allocation)
{
  if (target.next >= target.count)
    { fprintf(stderr, "Unexpected command opcode=%02x step=%zu\n", cdb[0], target.next); }
  assert(target.next < target.count);
  struct target_step_s *s = &target.steps[target.next++];
  if (s->cdb_length != size || s->allocation != allocation || memcmp(s->cdb, cdb, size))
    {
      fprintf(stderr, "Command mismatch step=%zu expected=%02x/%zu/%zu actual=%02x/%zu/%zu\n",
              target.next - 1, s->cdb[0], s->cdb_length, s->allocation, cdb[0], size, allocation);
    }
  assert(s->cdb_length == size && s->allocation == allocation && !memcmp(s->cdb, cdb, size));
  target.commands++;
  return s;
}

static uint8_t target_byte(uint64_t lba, uint32_t size, size_t offset)
{
  uint64_t block = lba + offset / size;
  /* Include high address bytes, so READ16 truncation cannot pass. */
  return (uint8_t)(block ^ (block >> 32) ^ (block >> 16) ^ (offset % size) ^ 0xa7u);
}

static void target_reply(const struct target_step_s *s, void *data, size_t length)
{
  assert(length <= s->allocation);
  uint8_t *p = data;
  for (size_t i = 0; i < length; i++)
    {
      p[i] = s->read ? target_byte(s->lba, s->block_size, i) :
             i < sizeof(s->reply) ? s->reply[i] : 0x7d;
    }
}

static void target_done(void)
{
  assert(target.next == target.count);
}
