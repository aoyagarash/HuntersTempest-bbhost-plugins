/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_ib.h - w005: the indoor dry boxes of bbhost ht_ground_wet_debug 0.5.7 on the shadPS4 side (the wet look only; HT's rain-stop
 * boxes stay as they are). The file <dll folder>\htwet_shelter\ht_indoor_boxes.txt (HTIB 1, cut planes, crc32) is parsed by bbhost's
 * own C file (src\ht\ht_gw_ib.c, copied unchanged). This file holds the host part of v057 ht_gw_ib_host.inc in shadPS4's form:
 *   - htib_start (once, at the game start, from the layer's init): reads the file; the floor template is chosen here for the whole run:
 *     WET-13 (htwet_tmpl13.h) only when patch = 1, indoor_boxes = 1 and the file loaded with >= 1 box with the ground flag; else w004c's
 *     WET-12 (htwet_tmpl.h, the floor SPIR-V byte for byte w004c's).
 *   - htib_step (worker, every 100 ms): the up to 32 boxes with flag 1 nearest the player's feet within 100 m, of the current map and its
 *     index.txt neighbours, as HtGwIbRec records (published at slot 4608 + 96 j) and their count nib (the header pad = hdr.z). Indoor
 *     boxes Off, no file, an ignored file, WET-12 floors, no box in range, no block or no position: nib 0 (nothing is written at 4608:
 *     the floors then run w004c's lines alone).
 *   - at every map change the file is looked at again; when its write time or size changed it is read again (bbhost: at a world load).
 * w008 (stage 2, S4 / WET-16): bbhost 0.5.8.5's 32-byte records, up to 64, with the plane pool and the first-plane table: one 3072-byte
 *   block for slot 4608..7679 (ht_gw_ib.c of v0586, copied unchanged). The PICK stays w007's: by the box distance to the feet (ties by
 *   file order), the 64 cap, a box whose planes do not fit the pool left out whole (bbhost's pool rule). bbhost's view tiers and its
 *   'minor boxes last' are stage S5. The floor template is always WET-16 now (no WET-12 / WET-13 choice): tmpl = the file is in use.
 * Decisions (w005 README): the pick centre is the player's feet (the shadPS4 worker has no camera position; bbhost uses the drawn eye);
 * flag 2 (enemy) is read but not used (as bbhost 0.5.7). Worker thread only, except htib_start (before the worker starts). */
#pragma once
#include <stdint.h>
#include <wchar.h>
#include "../ht/ht_gw_ib.h"
#include "../ht/ht_gw_wb.h" /* r3 */

#define HTIB_FILE_W L"ht_indoor_boxes.txt"

enum { HTIB_NOT_READ = 0, HTIB_LOADED = 1, HTIB_NO_FOLDER = -1, HTIB_NO_FILE = -2, HTIB_IGNORED = -3, HTIB_UNREADABLE = -4 };

typedef struct HtIbStatus {
    int state;              /* HTIB_* */
    int tmpl;               /* 1: the floors use WET-13 (fixed at the start) */
    int on;                 /* the INI / F1 row now */
    int n, ground, planes;  /* boxes, with the ground flag, cut planes */
    uint32_t crc;
    int crc_given;
    int bad_line;           /* the last ignored file: the line (0 = the file as a whole) */
    char why[160];          /* ... and the reason */
    unsigned nib, inrange;  /* the last step: sent, in range */
    int nallowed;           /* maps whose boxes count */
    unsigned writes;        /* steps that changed the records */
    char map[16];
    char ids[200];          /* the nearest ids sent (up to 8, " +n") */
    int npin;               /* boxes holding the player (dryness 1 at the feet) */
    char pin[160];
    float dry_feet;         /* the indoor dryness at the feet (the sent records, ht_gw_ib_dry) */
    unsigned reads;         /* successful reads of the file */
} HtIbStatus;

/* the folder (<dll folder>\htwet_shelter); nothing is read */
void htib_init(const wchar_t* shelter_dir);
/* once at the game start: reads the file and fixes the template choice; returns it (1 = WET-13) */
int htib_start(int patch, int ini_on);
int htib_tmpl(void);
/* one worker step: on = INI indoor_boxes now; rec gets the records (zeroed after nib), returns nib */
unsigned htib_step(int on, int have_block, uint32_t block, int have_pos, const float pos[3], unsigned char data[HT_GW_IB_BYTES]);
/* w008 TEST: w007's pick (distance to `at`, file order) packed as bbhost 0.5.8.5 packs (records, plane pool, table); returns the
 * candidates in range, *sent the records; idx may be NULL */
unsigned htib_pick_dist(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range,
                        unsigned char data[HT_GW_IB_BYTES], int idx[HT_GW_IB_SEND], unsigned* sent, unsigned* not_pool);
/* w009 (stage 3): the enemy indoor boxes, e015's layout 2 for the enemy half +4480 (16 + 3072 bytes): flag 2, w007's pick (box
 * distance to `at`, file order), 64 boxes, e015's byte budget; returns the candidates in range, *sent the boxes, *over those left out */
#define HTIB_E_BYTES 3088u
#define HTIB_E_MAX 64u
unsigned htib_pick_enemy(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range,
                         unsigned char out[HTIB_E_BYTES], int idx[HTIB_E_MAX], unsigned* sent, unsigned* over);
/* one worker step for the enemies (after htib_step): on = INI indoor_boxes; the player's feet; returns the boxes sent (0: count 0) */
unsigned htib_estep(int on, int have_block, uint32_t block, int have_pos, const float pos[3], unsigned char out[HTIB_E_BYTES]);
void htib_estatus(unsigned* sent, unsigned* inrange);
void htib_status(HtIbStatus* s);
const char* htib_state_text(int state);
/* the next log message (load results, ignored files, "more than 32 in range" once per map); 0 = none */
int htib_take_msg(char* out, int n);
void htib_free(void);

/* r3: the WET boxes (fix5 parity: shadercache_200\fix5 ht_gw_wb_host.inc + src\ht\ht_gw_wb.c copied unchanged). The file
 * <dll folder>\htwet_shelter\ht_wet_boxes.txt (next to ht_indoor_boxes.txt): line 1 "HTWB 1", the dry boxes' grammar and crc32;
 * one bad line = the whole file unused (its line logged); 1024 boxes at most; flags 1 floors + walls, 8 walls only, 2 reserved, 0 off,
 * 3, 10. The floors get the wet-box template (htwet_tmpl_wb.h) only when the file was usable at the start (htwb_start); without it
 * every SPIR-V, every byte sent and the log are r2h2's. With it: the up to 32 boxes with flag 1 / 8 nearest the pick centre (the
 * dry boxes' centre: the player's feet) within 100 m (box surface), of the dry boxes' map set, in the indoor pool after this step's
 * dry records (W = 4608 + pack_dry), the header float nw + 64 x (W - 4608) / 16 at 4316 (HtGwSheen.s[2]). Indoor boxes Off: none. */
#define HTWB_FILE_W L"ht_wet_boxes.txt"
typedef struct HtWbStatus {
    int code;               /* 1: this run's floors carry the wet-box lines (a usable file at the start) */
    int row;                /* 1: a file was there at the start (usable or not): the Status row and the 1 s line */
    int state;              /* HTIB_* of the wet file */
    int n, ground, planes, walls_only;
    int bad_line;
    char why[160];
    unsigned sent, inrange, not_cap, not_pool, bytes, start;
    float hdr;
    char ids[200];
    float w_feet, f_feet;   /* the shader's wbw / wbf at the feet (ht_gw_wb_eval over the sent bytes), before the down-face factor */
    unsigned texts;         /* floors patched with the wet-box template */
} HtWbStatus;
/* once at the game start, after htib_init and before the first floor is patched: reads the file; returns 1 = the wet-box template */
int htwb_start(void);
int htwb_code(void);
/* a world load: reads the file again when its write time / size changed (a usable file without the code logs RESTART once) */
void htwb_reload(const char* why);
/* one worker step right after htib_step (same arguments; data = htib_step's 3072 bytes): appends the wet block after the dry records;
 * *hdr = the 4316 float (0: none). Returns the wet records sent. */
unsigned htwb_step(int on, int have_block, uint32_t block, int have_pos, const float pos[3], unsigned char data[HT_GW_IB_BYTES], float* hdr);
void htwb_count_text(void);
const char* htwb_state_text(void);
void htwb_status(HtWbStatus* s);
/* the Status row value (fix5 wb_status wording) */
void htwb_status_text(char* v, size_t n);
