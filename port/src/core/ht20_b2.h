#pragma once /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#include <stddef.h>
#include <stdint.h>

/* Graphics module transformations. Both allocate through the process heap; hte_free frees the result. */
enum { HTB2_EYE_LOCATION = 28, HTB2_WORLD_LOCATION = 29 };
int ht20_b2_vs(uint64_t hash, const uint32_t *words, size_t count, uint32_t **out, size_t *nout, char *why, size_t why_n);
/* BBPort (BBPort mode, object-motion form of the grass VS only; every other caller uses ht20_b2_vs = flags 0 = the behaviour as before):
 * HTB2_LATE_POSITION: ONE plain OpStore to the Position variable itself that stands directly in front of OpReturn in a LATER block than
 * the world / eye block (BBPort's projection jitter behind the object-motion code) is passed over instead of "Position block mismatch".
 * The two outputs are written where they always are: directly behind the last Position store of the world / eye block. Their values
 * (the OpFSub operands and the OpBitcast results of that block) do not read Position, so they are what the plain form writes. */
enum { HTB2_LATE_POSITION = 1 };
int ht20_b2_vs_ex(uint64_t hash, const uint32_t *words, size_t count, unsigned flags, uint32_t **out, size_t *nout, char *why, size_t why_n);
int ht20_b2_inputs(const uint32_t *words, size_t count, uint32_t **out, size_t *nout, uint32_t *eye, uint32_t *world, char *why, size_t why_n);
uint64_t ht20_b2_template_fnv(uint64_t seed);
