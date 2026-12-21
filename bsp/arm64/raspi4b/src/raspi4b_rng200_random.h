/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rng200_random.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/mutex.h"
#include "drivers/random/chacha20_rng.h"
#include "raspi4b_rng200.h"

#define RASPI4B_RNG200_RANDOM_READ_MAX 4096u

/* Resident RNG200-seeded ChaCha20 generator and optional standard random
 * character devices.  Initialization exclusively collects and health-screens
 * 64 bytes from RNG200, seeds the generator, wipes the raw seed and restores
 * the RNG200 control state before the object becomes ready.  The raw entropy
 * is never retained or exposed after initialization.  This is not an entropy
 * quality estimate, cryptographic certification or physical acceptance. */
struct raspi4b_rng200_random_s
{
  struct raspi4b_rng200_random_s *identity;
  struct bcm_rng200_session_s rng;
  struct sinxos_chacha20_rng_s prng;
  mutex_t lock;
  bool lock_initialized;
  bool ready;
  bool fault;
  bool lifecycle_busy;
  bool random_registered;
  bool urandom_registered;
  unsigned int opens;
};

int raspi4b_rng200_random_initialize(
  struct raspi4b_rng200_random_s *owner,
  const void *fdt, unsigned int fdt_size);

/* Fill bytes from the exclusive generator.  Failure never claims generated
 * output; a mutex unlock or generator fault latches FAULT, wipes the
 * generator and requires recover_close. */
int raspi4b_rng200_random_read(struct raspi4b_rng200_random_s *owner,
                               void *buffer, size_t length);

/* Publish both /dev/random and /dev/urandom with the same read-only, seeded
 * generator.  Registration is explicit and never automatic without the
 * dedicated boot option.  A second-path failure rolls back the first. */
int raspi4b_rng200_random_register(struct raspi4b_rng200_random_s *owner);

/* Remove published paths first; busy opens or unregister failures retain the
 * object.  Once no clients remain, wipe the generator and release the lock. */
int raspi4b_rng200_random_close(struct raspi4b_rng200_random_s *owner);

/* Owner-only cleanup after a fault or partial failed close.  Clients must
 * still be closed.  Removes nodes, restores any retained RNG200 control and
 * wipes generator state without regenerating or replaying output. */
int raspi4b_rng200_random_recover_close(
  struct raspi4b_rng200_random_s *owner);
