#pragma once /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#include <stddef.h>
#include <stdint.h>

/* Graphics module transformations. Both allocate through the process heap; hte_free frees the result. */
enum { HTB2_EYE_LOCATION = 28, HTB2_WORLD_LOCATION = 29 };
int ht20_b2_vs(uint64_t hash, const uint32_t *words, size_t count, uint32_t **out, size_t *nout, char *why, size_t why_n);
int ht20_b2_inputs(const uint32_t *words, size_t count, uint32_t **out, size_t *nout, uint32_t *eye, uint32_t *world, char *why, size_t why_n);
uint64_t ht20_b2_template_fnv(uint64_t seed);
