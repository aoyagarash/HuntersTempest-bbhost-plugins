#pragma once /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#include <stddef.h>
#include <stdint.h>

enum { HT16_SURFACE=1, HT16_M35=2, HT16_FOCUS=4, HT16_UPPER=8, HT16_LEGACY_BYTES=524288 };
typedef struct Ht16Geometry {
    uint32_t *words;
    size_t count;
    unsigned flags, loaded, invalid;
} Ht16Geometry;

/* The caller owns the returned object; replace it only after GPU readers retire.
 * Coordinates come from the game renderer, with y vertical. */
int ht16_geometry_build(const char *shelter_dir, unsigned flags, Ht16Geometry *out);
void ht16_geometry_free(Ht16Geometry *data);
/* Initialize only the previously unused last 16 bytes of a 128 KiB frame slot.
 * Bind a renderer-owned GPU buffer with the immutable words after the legacy prefix. */
int ht16_geometry_frame(void *slot, size_t slot_size, const Ht16Geometry *data, unsigned map);
int ht16_attach_buffer(void *mapped,size_t bytes,const Ht16Geometry *geometry);
typedef void (*Ht16GeometryLog)(const char *line,void *user);
int ht16_geometry_open(const char *directory,unsigned flags,Ht16Geometry *out,Ht16GeometryLog log,void *user);
