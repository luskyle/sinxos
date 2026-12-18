/****************************************************************************
 * tests/storage/test_scsi.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "scsi_model.h"

static struct scsi_device_s disk;
static uint8_t staging[65536];
static uint8_t output[196608];
static unsigned int scenarios;
static bool reenter;

static int transport(void *context, const uint8_t *cdb, size_t cdb_length,
                        void *data, size_t length, struct scsi_command_result_s *result)
{
  assert(context == &disk && (length ? data == staging : data == NULL));
  assert(disk.busy);
  if (reenter)
    {
      size_t completed = 0x55;
      assert(scsi_probe(&disk) == -EBUSY);
      assert(scsi_read(&disk, 0, 1, output, sizeof(output), &completed) == -EBUSY);
      assert(completed == 0x55);
    }
  struct target_step_s *s = target_accept(cdb, cdb_length, length);
  target_reply(s, data, s->relevant <= length ? s->relevant : length);
  result->status = s->status;
  result->relevant = s->relevant;
  return s->error;
}

static void start(size_t limit)
{
  memset(&disk, 0, sizeof(disk));
  memset(staging, 0xdd, sizeof(staging));
  memset(output, 0xcc, sizeof(output));
  struct scsi_io_s io = { transport, &disk, limit };
  target_start();
  assert(scsi_initialize(&disk, &io, staging, sizeof(staging)) == 0);
  assert(!disk.ready && !disk.busy && !target.commands);
  reenter = true;
}

static void probe(uint64_t last, uint32_t size, bool protect)
{
  target_probe(last, size, protect);
  assert(scsi_probe(&disk) == 0);
  assert(disk.ready && !disk.busy && disk.generation == 1);
  assert(disk.info.blocks == last + 1 && disk.info.block_size == size);
  assert(disk.info.removable && disk.info.version == 6);
  assert(!strcmp(disk.info.vendor, "SINX") && !strcmp(disk.info.product, "MODEL DISK") &&
         !strcmp(disk.info.revision, "1.0"));
  assert(disk.info.capacity16 == (last >= UINT32_MAX || protect));
}

static void check_bytes(uint64_t lba, uint32_t size, size_t bytes)
{
  for (size_t i = 0; i < bytes; i++)
    { assert(output[i] == target_byte(lba, size, i)); }
  for (size_t i = bytes; i < sizeof(output); i++) { assert(output[i] == 0xcc); }
}

static void reads(void)
{
  const uint32_t sizes[] = { 1, 512, 520, 4096, 65536 };
  const uint64_t last[] = { 999999, UINT32_MAX, UINT32_MAX + 0x12345678ull, UINT64_MAX - 1 };
  for (size_t a = 0; a < sizeof(sizes) / sizeof(sizes[0]); a++)
    for (size_t b = 0; b < sizeof(last) / sizeof(last[0]); b++)
      for (unsigned int protect = 0; protect < 2; protect++)
        {
          start(sizeof(staging));
          uint32_t bs = sizes[a];
          probe(last[b], bs, protect);
          size_t done = 77;
          unsigned int calls = target.commands;
          assert(scsi_read(&disk, disk.info.blocks, 0, NULL, 0, &done) == 0 && done == 0);
          assert(target.commands == calls);
          uint64_t lba = b > 1 ? UINT32_MAX - 1ull : 0x1234;
          size_t blocks = sizeof(staging) / bs * 2 + 1;
          /* A 1-byte block exercises READ10's 65535 count and a second chunk. */
          uint64_t pos = lba;
          for (size_t left = blocks; left; )
            {
              size_t n = sizeof(staging) / bs;
              if (n > left) { n = left; }
              if (pos <= UINT32_MAX)
                {
                  if (n > 65535) { n = 65535; }
                  if (n > UINT32_MAX - pos + 1) { n = UINT32_MAX - pos + 1; }
                }
              target_read(pos > UINT32_MAX, pos, n, bs);
              left -= n;
              pos += n;
            }
          assert(scsi_read(&disk, lba, blocks, output, sizeof(output), &done) == 0);
          assert(done == blocks && disk.ready);
          check_bytes(lba, bs, blocks * bs);
          target_done();
          scenarios++;
        }
  /* Single logical block media and 252-byte transport lower bound. */
  start(252);
  probe(0, 1, false);
  target_read(false, 0, 1, 1);
  size_t done;
  assert(scsi_read(&disk, 0, 1, output, 1, &done) == 0 && done == 1);
  check_bytes(0, 1, 1);
  target_done();
  scenarios++;
}

static void probe_faults(void)
{
  for (unsigned int mode = 0; mode < 24; mode++)
    {
      start(sizeof(staging));
      struct target_step_s *s = target_inquiry(mode >= 15);
      int expected = -EPROTO;
      if (mode == 0) { s->relevant = 35; }
      if (mode == 1) { s->reply[4] = 30; }
      if (mode == 2) { s->reply[3] = 3; }
      if (mode == 3) { s->reply[0] = 0x20; expected = -ENODEV; }
      if (mode == 4) { s->reply[0] = 31; expected = -ENODEV; }
      if (mode == 5) { s->reply[0] = 5; expected = -ENOTSUP; }
      if (mode == 6) { s->error = -ETIMEDOUT; expected = -ETIMEDOUT; }
      if (mode == 7) { s->error = 1; expected = -EIO; }
      if (mode == 8) { s->status = 2; }
      if (mode == 9) { s->relevant = 37; }
      if (mode >= 10)
        {
          target_tur();
          s = target_capacity10(mode >= 13 && mode < 15 ? UINT32_MAX : 99, 512);
          if (mode == 10) { s->relevant = 7; }
          if (mode == 11) { memset(s->reply + 4, 0, 4); }
          if (mode == 12) { s->reply[4] = 1; expected = -ENOTSUP; }
          if (mode >= 13)
            {
              s = target_capacity16(mode < 15 ? UINT32_MAX + 1ull : 99, 512);
              if (mode == 13) { s->relevant = 31; }
              if (mode == 14) { memset(s->reply, 255, 8); expected = -EOVERFLOW; }
              if (mode == 15) { s->reply[11] = 1; expected = -ESTALE; }
              if (mode == 16) { s->reply[7] = 100; expected = -ESTALE; }
              if (mode == 17) { s->reply[12] = 0x20; }
              if (mode == 18) { s->reply[12] = 0x30; }
              if (mode >= 19 && mode <= 23) { s->reply[12] = 1 | ((mode - 16) << 1); }
            }
        }
      assert(scsi_probe(&disk) == expected);
      assert(!disk.ready && !disk.busy && !disk.generation);
      assert(disk.last_error.command_error == expected);
      target_done();
      scenarios++;
    }
  /* PROT_EN/p_type 0..2, RC_BASIS0/1 and ignored p_type when PROT_EN0. */
  for (unsigned int basis = 0; basis < 2; basis++)
    for (unsigned int type = 0; type < 8; type++)
      for (unsigned int enabled = 0; enabled < (type < 3 ? 2u : 1u); enabled++)
        {
          start(4096);
          target_probe(100, 520, true);
          target.steps[3].reply[12] = basis << 4 | type << 1 | enabled;
          assert(scsi_probe(&disk) == 0 && disk.ready);
          assert(disk.info.protection_enabled == (bool)enabled &&
                 disk.info.protection_type == type && disk.info.capacity_basis == basis);
          target_done();
          scenarios++;
        }
  start(4096);
  target_probe(100, 512, false);
  target.steps[0].reply[8] = 1;
  assert(scsi_probe(&disk) == 0 && disk.info.vendor[0] == '?');
  target_done();
  scenarios++;
}

static void command_failures(void)
{
  const struct { uint8_t key, asc; int error; } senses[] =
    { { 2, 0x3a, -ENOMEDIUM }, { 2, 4, -EAGAIN }, { 6, 0x28, -ESTALE },
      { 5, 0x20, -ENOTSUP }, { 7, 0x27, -EACCES }, { 3, 0x11, -EIO }, { 0, 0, -EIO } };
  for (unsigned int stage = 0; stage < 5; stage++)
    for (unsigned int format = 0; format < 4; format++)
      for (size_t k = 0; k < sizeof(senses) / sizeof(senses[0]); k++)
        {
          start(1024);
          if (stage == 4) { probe(999, 512, false); }
          else
            {
              target_inquiry(stage == 3);
              if (stage >= 1) { target_tur(); }
              if (stage >= 2) { target_capacity10(999, 512); }
              if (stage == 3) { target_capacity16(999, 512); }
            }
          if (stage == 4) { target_read(false, 1, 2, 512); }
          struct target_step_s *failed = &target.steps[target.count - 1];
          failed->status = 1;
          target_sense(0x70 + format, senses[k].key, senses[k].asc, 7);
          int expected = format & 1 ? -EIO : senses[k].error;
          size_t done = 99;
          int ret = stage == 4 ? scsi_read(&disk, 1, 2, output, sizeof(output), &done) :
                                scsi_probe(&disk);
          assert(ret == expected && !disk.ready && !disk.busy);
          if (stage == 4) { assert(done == 0); check_bytes(1, 512, 0); }
          assert(disk.last_error.opcode == failed->cdb[0] &&
                 disk.last_error.command_error == -EIO && !disk.last_error.sense_error);
          assert(disk.last_error.sense.valid && disk.last_error.sense.key == senses[k].key &&
                 disk.last_error.sense.ascq == 7);
          target_done();
          scenarios++;
        }
  for (unsigned int mode = 0; mode < 7; mode++)
    {
      start(4096);
      target_inquiry(false)->status = 1;
      struct target_step_s *s = target_sense(0x70, 2, 0x3a, 0);
      int expected = -EIO;
      if (mode == 0) { s->error = -ETIMEDOUT; expected = -ETIMEDOUT; }
      if (mode == 1) { s->error = 1; }
      if (mode == 2) { s->status = 1; }
      if (mode == 3) { s->status = 2; }
      if (mode == 4) { s->relevant = 253; }
      if (mode == 5) { s->relevant = 17; expected = -EPROTO; }
      if (mode == 6) { s->reply[0] = 0x7f; expected = -EPROTO; }
      assert(scsi_probe(&disk) == expected);
      assert(disk.last_error.opcode == 0x12 && disk.last_error.sense_error == expected &&
             !disk.last_error.sense.valid && !disk.ready);
      target_done(); /* Never recursive REQUEST SENSE or replay. */
      scenarios++;
    }
}

static void publication(void)
{
  for (unsigned int mode = 0; mode < 7; mode++)
    {
      start(1024);
      probe(999, 512, false);
      struct scsi_info_s saved = disk.info;
      target_read(false, 1, 2, 512);
      struct target_step_s *s = target_read(false, 3, 2, 512);
      int expected = -EPROTO;
      if (mode == 0) { s->relevant--; }
      if (mode == 1) { s->error = -ETIMEDOUT; expected = -ETIMEDOUT; }
      if (mode == 2) { s->error = 1; expected = -EIO; }
      if (mode == 3) { s->relevant++; }
      if (mode == 4) { s->status = 2; }
      if (mode >= 5)
        {
          s->status = 1;
          target_sense(mode == 5 ? 0x70 : 0x72, 6, 0x28, 0);
          expected = -ESTALE;
        }
      size_t done = 99;
      assert(scsi_read(&disk, 1, 5, output, sizeof(output), &done) == expected);
      assert(done == 2 && !disk.ready && disk.generation == 1 &&
             !memcmp(&saved, &disk.info, sizeof(saved)));
      check_bytes(1, 512, 1024);
      done = 99;
      assert(scsi_read(&disk, 0, 1, output, sizeof(output), &done) == -ENODEV && done == 99);
      target_probe(99, 520, false);
      assert(scsi_probe(&disk) == 0 && disk.ready && disk.generation == 2);
      assert(disk.info.blocks == 100 && disk.info.block_size == 520 &&
             !disk.last_error.command_error && !disk.last_error.sense.valid);
      target_done();
      scenarios++;
    }
  start(4096);
  probe(99, 512, false);
  disk.generation = UINT64_MAX;
  target_probe(99, 512, false);
  assert(scsi_probe(&disk) == 0 && disk.generation == 1);
  target_done();
  scenarios++;
}

static void sense_parsing(void)
{
  uint8_t bytes[260];
  struct scsi_sense_s sense, saved;
  memset(&saved, 0xcc, sizeof(saved));
  for (unsigned int code = 0x70; code <= 0x73; code++)
    for (unsigned int key = 0; key < 16; key++)
      {
        memset(bytes, 0, sizeof(bytes));
        bool desc = code >= 0x72;
        bytes[0] = code | (desc ? 0 : 0x80);
        bytes[desc ? 1 : 2] = key;
        bytes[desc ? 2 : 12] = 0x3a;
        bytes[desc ? 3 : 13] = 0x12;
        bytes[7] = desc ? 0 : 10;
        size_t length = desc ? 8 : 18;
        for (size_t n = 0; n < length; n++)
          {
            sense = saved;
            assert(scsi_parse_sense(bytes, n, &sense) == -EPROTO &&
                   !memcmp(&sense, &saved, sizeof(saved)));
            scenarios++;
          }
        assert(scsi_parse_sense(bytes, length, &sense) == 0 && sense.valid &&
               sense.deferred == (bool)(code & 1) && sense.descriptor == desc &&
               sense.key == key && sense.asc == 0x3a && sense.ascq == 0x12);
        assert(scsi_parse_sense(bytes, sizeof(bytes), &sense) == 0); /* Padding. */
        scenarios++;
      }
  for (unsigned int type = 0; type < 256; type++)
    {
      memset(bytes, 0, sizeof(bytes));
      bytes[0] = 0x72; bytes[7] = 4;
      bytes[8] = type; bytes[10] = type ^ 0xff;
      assert(scsi_parse_sense(bytes, 12, &sense) == 0);
      bytes[10] = type;
      sense = saved;
      assert(scsi_parse_sense(bytes, 12, &sense) == -EPROTO &&
             !memcmp(&sense, &saved, sizeof(saved)));
      scenarios++;
    }
  for (unsigned int mode = 0; mode < 7; mode++)
    {
      memset(bytes, 0, sizeof(bytes));
      bytes[0] = 0x72;
      if (mode == 0) { bytes[0] = 0xf2; }
      if (mode == 1) { bytes[7] = 1; }
      if (mode == 2) { bytes[7] = 2; bytes[9] = 1; }
      if (mode == 3) { bytes[7] = 245; }
      if (mode == 4) { bytes[0] = 0x74; }
      if (mode == 5) { bytes[0] = 0x70; bytes[7] = 9; }
      if (mode == 6) { bytes[7] = 244; bytes[9] = 243; }
      sense = saved;
      assert(scsi_parse_sense(bytes, sizeof(bytes), &sense) == -EPROTO &&
             !memcmp(&sense, &saved, sizeof(saved)));
      scenarios++;
    }
  memset(bytes, 0, sizeof(bytes));
  bytes[0] = 0x72; bytes[7] = 244; bytes[9] = 242;
  assert(scsi_parse_sense(bytes, 252, &sense) == 0);
  assert(scsi_parse_sense(NULL, 252, &sense) == -EINVAL);
  assert(scsi_parse_sense(bytes, 252, NULL) == -EINVAL);
  assert(scsi_parse_sense((void *)(UINTPTR_MAX - 3), 8, &sense) == -EPROTO);
  scenarios++;
}

static void rejections(void)
{
  start(4096);
  probe(UINT64_MAX - 1, 512, false);
  struct scsi_device_s copy = disk;
  size_t done = 77;
  unsigned int calls = target.commands;
  assert(scsi_read(&copy, 0, 1, output, sizeof(output), &done) == -ENODEV);
  assert(scsi_probe(&copy) == -ENODEV);
  assert(scsi_read(&disk, 0, 1, output, 511, &done) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, NULL, 512, &done) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, staging, 512, &done) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, &disk, 512, &done) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, output, 512, (size_t *)output) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, output, 512, (size_t *)staging) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, output, 512, (size_t *)&disk) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, output, 512, NULL) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, output, 512, (size_t *)(UINTPTR_MAX - 3)) == -EINVAL);
  assert(scsi_read(&disk, 0, 1, (void *)(UINTPTR_MAX - 3), 512, &done) == -EINVAL);
  assert(scsi_read(&disk, UINT64_MAX - 1, 2, output, sizeof(output), &done) == -ERANGE);
  assert(scsi_read(&disk, 0, SIZE_MAX / 512 + 1, output, SIZE_MAX, &done) == -EOVERFLOW);
  assert(done == 77 && calls == target.commands && disk.ready);
  check_bytes(0, 512, 0);
  target_done();
  scenarios += 15;
  for (unsigned int mode = 0; mode < 8; mode++)
    {
      struct scsi_device_s d = { 0 }, before = d;
      struct scsi_io_s io = { transport, &disk, 4096 };
      void *p = staging;
      size_t n = sizeof(staging);
      if (mode == 0) { io.command = NULL; }
      if (mode == 1) { io.max_transfer = 251; }
      if (mode == 2) { io.max_transfer = 65537; }
      if (mode == 3) { n = 4095; }
      if (mode == 4) { p = &d; }
      if (mode == 5) { p = NULL; }
      if (mode == 6) { p = (void *)(UINTPTR_MAX - 3); }
      if (mode == 7) { d.self = &d; before = d; }
      assert(scsi_initialize(&d, &io, p, n) == (mode == 7 ? -EBUSY : -EINVAL));
      assert(!memcmp(&d, &before, sizeof(d)));
      scenarios++;
    }
}

int main(void)
{
  reads();
  probe_faults();
  command_failures();
  publication();
  sense_parsing();
  rejections();
  printf("SCSI read-only target passed: %u scenarios; CDB scripts, geometry, "
         "sense, chunk publication and no replay verified.\n", scenarios);
  return 0;
}
