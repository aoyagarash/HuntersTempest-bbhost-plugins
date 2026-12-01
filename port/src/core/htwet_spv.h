/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_spv.h - bounded, read-only SPIR-V inspection for the watch layer.
 * Never reads outside [code, code + size_bytes); never allocates; any malformation -> "no result". */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SPV_MAX_BYTES (64u * 1024u * 1024u)

enum {
    SPV_BAD = 0,       /* not SPIR-V or broken header / instruction stream before the marker */
    SPV_NO_MARKER = 1, /* valid header, but no shadPS4 OpString "0x<hash>" in the preamble (host shaders) */
    SPV_MARKER = 2     /* marker found */
};

typedef struct SpvMarker {
    uint64_t hash;      /* value of OpString "0x<hash>" */
    int exec_model;     /* first OpEntryPoint's execution model, -1 if none seen before the marker */
    uint32_t words;     /* module size in words */
    uint32_t marker_at; /* word index of the OpString */
} SpvMarker;

/* shadPS4 writes OpString fmt::format("{:#x}", pgm_hash) as the first debug instruction (research S12). */
int spv_marker(const uint32_t* code, size_t size_bytes, SpvMarker* out);

#define SPV_SHAPE_EXT 8
#define SPV_SHAPE_IMP 4
typedef struct SpvShape {
    int complete;          /* 1 if the whole instruction stream was walked without a problem */
    uint32_t insts;
    uint32_t out_loc_mask; /* Location decorations on Output variables (< 32) */
    uint32_t in_loc_mask;  /* Location decorations on Input variables (< 32) */
    uint32_t outputs, inputs;
    int n_ext, n_imp;
    char ext[SPV_SHAPE_EXT][64];
    char imp[SPV_SHAPE_IMP][48];
} SpvShape;

/* Full bounded walk (only used for the watched shaders). */
void spv_shape(const uint32_t* code, size_t size_bytes, SpvShape* out);

uint64_t spv_fnv1a64(const uint32_t* code, size_t words);

const char* spv_stage_name(int exec_model); /* "vs", "fs", ... */
