/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_bbp.h - BBPort mode (HTB-1): the shader-form pre-steps. Built into the BBPort build of version.dll (build.cmd: htwet_bbp).
 * Two pre-steps that bring bbport's vertex-shader epilogue into the form the two vertex patchers know. They change no patcher:
 * htwet_vmark.c and ht20_b2.c stay byte for byte as they are and read what a pre-step hands them.
 *
 * bbport 1.9.8.6's recompiler appends a projection jitter to every vertex shader that writes Position. shadPS4's form ends in
 *     OpBranch %L ; %L = OpLabel ; OpReturn
 * bbport's form ends in
 *     OpBranch %L ; %L = OpLabel ; <load Position, x / y += push-constant offset * w, OpStore Position> ; OpReturn
 * so "the block of OpReturn holds more than its label" (htv_mark_ex) and one Position store sits in another block than the world /
 * eye OpFSub (ht20_b2_vs: "Position block mismatch").
 *
 *   hbp_ret_split  (in front of htv_mark_ex, VS 3deaa573): inserts "OpBranch %new ; %new = OpLabel" directly in front of the one
 *                  OpReturn (%new = the old bound, bound + 1); the mark then goes into the new block, behind the jitter.
 *   hbp_ret_merge  (in front of ht20_b2_vs, VS 3eaa5555 / bc03d90c): removes the "OpBranch %L ; %L = OpLabel" pair in front of the
 *                  return block, so the jitter's Position store joins the block of the other Position stores. Only when %L is
 *                  entered by that one OpBranch standing directly in front of its label and %L is used by no other instruction.
 * Both: one Vertex entry point, one function, one OpReturn. When that OpReturn already is alone in its block (shadPS4's form)
 * they report HBP_NOTHING and give no output: the caller uses the module unchanged. Every other shape (bbport with object motion
 * ON has not been seen) is refused with a text: the caller uses the module unchanged and the patcher then says its own refusal.
 *
 * Pure functions of their input: no globals written, no Vulkan, every read inside [code, code + nwords), output from HeapAlloc
 * (free with hbp_free), the same input gives the same words. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define HBP_ID "HT-BBP-2 (BBPort shader-form pre-steps)"
#define HBP_VERSION 2u /* BBPort: 2 = + the object-motion forms (BBPort added them and left 1) */

enum { HBP_NOTHING = 0, HBP_DONE = 1, HBP_REFUSED = -1 };

/* code / nwords: the module as the app passed it. HBP_DONE: *out / *out_words = the prepared copy (nwords + 4 / nwords - 4).
 * HBP_NOTHING / HBP_REFUSED: *out = NULL, *out_words = 0. why (may be NULL): what was done, or why not. */
int hbp_ret_split(const uint32_t* code, size_t nwords, uint32_t** out, size_t* out_words, char* why, size_t why_n);
int hbp_ret_merge(const uint32_t* code, size_t nwords, uint32_t** out, size_t* out_words, char* why, size_t why_n);
void hbp_free(uint32_t* p);

/* ---- BBPort: bbport's OBJECT-MOTION forms (object motion ON: default for RTX / RX 7000+). Called only from htl_bbport() branches. ----
 * With object motion the engine draws most geometry through other forms of the same programs (same OpString hash):
 *   pixel:  + one Output at Location 7 "motion_vector" (float4), + two Inputs (Location 30 / 31), and 35 instructions in the block
 *           of OpReturn, the last one the OpStore to the Location 7 output;
 *   vertex: PhysicalStorageBuffer64, + Outputs 30 / 31, the return block starts with OpPhi; the code carries two GPU addresses of
 *           THIS session as 64-bit constants (the engine never reloads these from its own cache).
 *
 *   hbp_ps_motion  (in front of the floor / enemy / grass pixel patchers): HBP_NOTHING = no Output at Location 7 (the plain form) or
 *                  not a Fragment module: the caller uses the module as it is. HBP_DONE = the motion form, checked instruction by
 *                  instruction (one float4 Output at Location 7, one function, one OpReturn, no OpKill..., the return block = exactly
 *                  the engine's 35 opcodes, the last one the only use of that output): the copy has "OpBranch %new ; %new = OpLabel"
 *                  in front of OpReturn (%new = the old bound) and NOTHING else changed - the motion code, its store and the
 *                  inputs stay word for word; the patchers then put their tail into the new, empty return block.
 *                  HBP_REFUSED = an Output at Location 7 in any other shape: the caller leaves the module the game's.
 *   hbp_ps_loc7    1 = a Fragment module with an Output at Location 7 (the form of a module or of patched code; no other check).
 *   hbp_vs_psb     1 = a Vertex module in PhysicalStorageBuffer64 form (session-bound: kept out of HT's disk caches). */
int hbp_ps_motion(const uint32_t* code, size_t nwords, uint32_t** out, size_t* out_words, char* why, size_t why_n);
int hbp_ps_loc7(const uint32_t* code, size_t nwords);
int hbp_vs_psb(const uint32_t* code, size_t nwords);
