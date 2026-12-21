/****************************************************************************
 * drivers/random/chacha20_rng.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define SINXOS_CHACHA20_RNG_SEED_SIZE 64u

/* RFC 8439 ChaCha20 block with a 32-bit block counter and 96-bit nonce.
 * The public helper is deterministic and writes only out[64] on success. */
void sinxos_chacha20_block(const uint8_t key[32], uint32_t counter,
                           const uint8_t nonce[12], uint8_t out[64]);

/* HChaCha20 (draft-irtf-cfrg-xchacha) maps one 256-bit key and one 128-bit
 * input to a 256-bit subkey.  It is deterministic and constant-time with
 * respect to both inputs. */
void sinxos_hchacha20(const uint8_t key[32], const uint8_t input[16],
                      uint8_t out[32]);

/* Compact fast-key-erasure generator.  The caller serializes every access to
 * one resident object and keeps the object private.  The object is not
 * fork-safe and is cleared explicitly on teardown. */
struct sinxos_chacha20_rng_s
{
  uint32_t key[8];
  bool ready;
};

/* Derive the initial key from all 64 seed bytes using two HChaCha20 steps.
 * The seed must be produced by an evaluated entropy source and must not be
 * all zero.  This function performs no hardware access, time mixing or pool
 * accounting.  It wipes temporary seed material and returns only after the
 * state is fully initialized; existing ready state returns -EBUSY. */
int sinxos_chacha20_rng_initialize(struct sinxos_chacha20_rng_s *state,
                                   const uint8_t seed[64]);

/* Generate arbitrary-length bytes.  Every 64-byte ChaCha20 block replaces
 * the 256-bit key with its first 32 output bytes and releases only bytes
 * 32..63, then wipes the full block.  Sequential requests therefore consume
 * 32-byte output groups without retaining previous keys in the state.
 * A failed validation never changes state or output. */
int sinxos_chacha20_rng_generate(struct sinxos_chacha20_rng_s *state,
                                 void *bytes, size_t nbytes);

/* Volatile wipe and zero the complete state.  Safe on zeroed objects. */
void sinxos_chacha20_rng_clear(struct sinxos_chacha20_rng_s *state);
