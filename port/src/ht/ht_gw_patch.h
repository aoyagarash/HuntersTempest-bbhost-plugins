/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_patch.h - the shader data of ht_ground_wet_debug 0.5.4 (bbhost.hlsli byte offsets) and its flag bits.
 *
 * ONE layout for this plugin's 64 KiB of shader data (BB_SHADER_DATA_BYTES). The plugin writes the whole HtGwData
 * (4416 bytes) with ONE shader_data("ht_ground_wet_debug", 0, &d, 4416) call per frame; the draws read one latched copy.
 *
 *   offset        bytes  block                                                        since   read by
 *       0 ..    31    32  HtGwHeader (player, ring, box count, flags)                 0.1.0   DBG-2, cover, WET-9
 *      32 ..  4127  4096  HtGwBox[128]                                                0.1.0   DBG-2, cover, WET-9
 *    4128 ..  4191    64  HtGwWet (film W / P, film look, eye, soft box edge)         0.3.0   WET-9 (c, gP: no longer)
 *    4192 ..  4255    64  HtGwPuddle (the puddle look; HTGW-WET-4, 0.4.1 WET-5)       0.4.0   WET-9
 *    4256 ..  4303    48  HtGwWall (the wall look; HTGW-WET-6)                        0.5.0   WET-9 (4256..4287; 4288.. info)
 *    4304 ..  4335    32  HtGwSheen (the pool sheen; HTGW-WET-7)                      0.5.1   WET-9 (4304.x only; the rest 0 / info)
 *    4336 ..  4399    64  HtGwExtra (V4 saturation, Sheen area, Down faces, ripples;  0.5.2   WET-9 (4336..4387; 4388.. info)
 *                         HTGW-WET-8)
 *    4400 ..  4415    16  HtGwSlope (Puddle slope, Slope normal; HTGW-WET-9)          0.5.4   WET-9 (4400..4411; 4412 info)
 *    ---- reserved below: nothing writes or reads them in 0.5.4, so they stay 0 (the host starts the data at 0) ----
 *    4416 ..  8191  3776  rest of the 4256 area (later wall rounds: individual dry boxes, roof data)  -
 *    8192 .. 32767 24576  box grid (XZ cell table + box index list; the walls study    -
 *                         sketch needs about 20.5 KiB, v040_study CHECK.md W9)
 *   32768 .. 36863  4096  enemy block (per-character capsules; the enemies study       -
 *                         sketch needs about 1.1 KiB)
 *   36864 .. 65535 28672  free
 *
 * 0.4.0 keeps the 0.3.x bytes 0..4191 as they were. Two of their values now follow the new menu rows: wet.T is the
 * Puddle amount row's T (the look's own T with "By look"; 0 for Light, which has no puddles) and wet.gW is the Film
 * gloss row's (the look's own, or at most 0.75). wet.c and wet.gP are still the look's numbers but HTGW-WET-4 reads
 * the puddle block's kA and gPool instead. The first function (ht_gw_patch) is the 0.1.0 single-shader patch;
 * 0.4.0 does not build it.
 * 0.4.1 keeps every offset and block. Only the puddle block's last float4 (4240, information only in 0.4.0) changes
 * use: its .w is now kR, read by HTGW-WET-5 (the Puddle dark row: 1 = the tint follows the film's darkening, so the
 * puddle is a ratio of the wet floor around it; 0 = 0.4.0's absolute tint), and .xyz stay information (the look,
 * the other rows packed, the dark row).
 * 0.5.0 keeps bytes 0..4255 exactly as 0.4.1 writes them and appends the wall block at 4256 (the first 48 bytes of the
 * reserved wall area): two float4 the shader reads (aW bW gWall Ww | kRun runW runL kBW) and one of information.
 * Walls Off sends 4256..4287 as zeros: Ww 0 makes HTGW-WET-6 (and WET-7) skip every wall line, i.e. 0.4.1's shader exactly.
 * 0.5.1 keeps bytes 0..4303 exactly as 0.5.0 writes them with the new rows at their defaults (Film dark By look, Pool
 * gloss 0.99, Pool sheen Off) and appends the sheen block at 4304 (the first 32 bytes after the wall block; the 0.5.0
 * table had them as "rest of the wall block"):
 *   4304 float4 k, s0, s1, s2   k READ by HTGW-WET-7 (bb_data_float4(4304u).x): the Pool sheen strength = the stand-in
 *                               sky's radiance per unit of the pixel's baked diffuse light mrt4 (Off 0: no sheen line
 *                               runs; Weak 0.4, Strong 0.8; v051_sheen SHEEN.md); s0..s2 spare (0, not read)
 *   4320 float4 c0, c1, c2, row c0..c2 spare (0, not read), row = information: the Pool sheen row (0 Off, 1 Weak,
 *                               2 Strong)
 * Pool sheen Off sends all 32 bytes as zeros, and k 0 makes HTGW-WET-7 skip the sheen branch, i.e. HTGW-WET-6's output
 * for every pixel. The two other new rows only change numbers 0.5.0 already sends: Film
 * dark replaces wet.a / wet.b (4144, 4148) with the Medium or Light preset's, Pool gloss the puddle block's gPool
 * (4232); at their defaults they send 0.5.0's bytes.
 * 0.5.2 keeps bytes 0..4335 exactly as 0.5.1 writes them with the new rows at their defaults (Look not Auto, Puddle look
 * not V4, Puddle dark one of 0.5.1's three, Sheen area Pool, Ripples Off, Down faces Off) and appends the 64-byte block
 * HtGwExtra at 4336 (16-byte aligned; the upload grows to 4400 bytes, still below 8192):
 *   4336 float4 kSat, clean, yf, xkept   READ by HTGW-WET-8 (bb_data_float4(4336u)):
 *                               kSat  V4 Clear's saturation boost inside the pool (0.2 = x 1.2; 0 for every other look:
 *                                     the saturation line does not run)
 *                               clean Sheen area Clean (1): the sheen weighted by smoothstep(0.25, 0.75, poolC), poolC the
 *                                     pool without the kH gap term; 0 = Pool (0.5.1: the sheen weighted by the pool)
 *                               yf    Down faces: -sin(angle) (30 deg -0.5, 45 deg -0.7071, 60 deg -0.8660): faces down to
 *                                     yf get the wall wetness; 0 = Off (0.5.1's wall mask only)
 *                               xkept the ripple normal's G-buffer x: 0 negated (as the nfg lines; the default), 1 kept
 *                                     (config normal_x = "pos"); read only by the ripple lines
 *   4352 float4 rA, rCell, rT, rFade READ: ripples: the max tilt (0 = Off: no ripple line runs), the cell (m), the in-world
 *                               time (s, wrapped at HT_GW_RIPPLE_WRAP cycles: seamless), the rain fade 0..1 (0 while the
 *                               rain signal is off, 2 s in / out)
 *   4368 float4 rSpeed, rLife, rWave, rCycle  READ: ring speed (m/s), life (s), wavelength (m), cycle (s); Off: all 0
 *   4384 float4 rPix, look, S, rows   rPix READ: the render pixel's size at 1 m (2 tan(fov_y / 2) / render height; the
 *                               ripples fade out where a wavelength covers fewer than 2 to 4 pixels; 0 with Ripples Off);
 *                               look, S, rows = information: the Look row (0..4), the soak S of the current area slot
 *                               (0..2, also when the Look row is not Auto) and the rows packed (Sheen area + 2 x Ripples
 *                               + 8 x Down faces + 32 x Puddle look)
 * The new rows' defaults send 4336..4383 as zeros (xkept 1 only with normal_x = "pos"), so no new line runs.
 * 0.5.4 keeps bytes 0..4399 exactly as 0.5.3 writes them for every fixed look (Light / Medium / Heavy; Look Auto's numbers
 * now come from the rain meter u, ht_gw_ramp.h) and appends the 16-byte slope block HtGwSlope at 4400 (16-byte aligned;
 * the upload grows to 4416 bytes, still below 8192), read by HTGW-WET-9's puddle gate only:
 *   4400 float4 e0, e1, vtx, rows   READ by HTGW-WET-9 (bb_data_float4(4400u)):
 *                               e0, e1 the puddle flatness gate fl = smoothstep(e0, e1, up): e0 = cos(hi), e1 = cos(lo) of the
 *                                      Puddle slope row (12-25 deg: cos 25 / cos 12; 20-35 deg: cos 35 / cos 20) - full puddles up
 *                                      to lo, none from hi; both 0 for "6-14 deg": the shader keeps 0.5.3's literal
 *                                      smoothstep(0.97f, 0.995f, up) (5.7 .. 14.1 deg)
 *                               vtx    Slope normal Vertex (1): the gate reads the interpolated vertex normal's y (the text's own
 *                                      stage input, normalized, on the face normal's side toward the eye) instead of the face
 *                                      normal from ddx / ddy; 0 = Face (0.5.3); a text without a vertex normal keeps the face
 *                                      normal (ht_gw_vy 2)
 *                               rows   information: Puddle slope + 4 x Slope normal
 * "6-14 deg" with Face sends all 16 bytes as zeros: the gate runs 0.5.3's line alone (bit for bit). */
#ifndef HT_GW_PATCH_H
#define HT_GW_PATCH_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
char* ht_gw_patch(const char* src, size_t n, char* why, size_t why_n); /* 0.1.0 only (not linked into 0.4.0) */

#define HT_GW_MAX_BOXES 128u
/* header flag bits (HtGwHeader.flags, read by the shader as bb_data_uint4(16).y) */
#define HT_GW_FLAG_ON 0x01u         /* debug colours (ht_gw_post) on; 0 with WET 0 = the shader's own output */
#define HT_GW_FLAG_BOXES 0x02u      /* debug: red albedo inside an additive box and no subtractive box */
#define HT_GW_FLAG_GRID 0x04u       /* debug: dark lines on the 1 m world grid (x and z) */
#define HT_GW_FLAG_RING 0x08u       /* debug: yellow ring, radius ring_radius (<= 0: 1 m), within 2 m of player y */
#define HT_GW_FLAG_SUB_BLUE 0x10u   /* debug: blue albedo inside a subtractive box */
#define HT_GW_FLAG_UP_ONLY 0x20u    /* debug: boxes only on faces with |normal.y| > 0.7 */
#define HT_GW_FLAG_WET 0x40u        /* 0.3.0: the wet look (ht_gw_wet) on */
#define HT_GW_FLAG_DBG_MASK 0x80u   /* 0.3.0: with WET, the mask view instead of the look (0.4.0: film cyan, rim orange, pool magenta; 0.5.0: walls lime) */
#define HT_GW_FLAG_DBG_NORMAL 0x100u /* 0.3.0: normal-frame check colours on mrt2 (R: |n - (-x,y,z)|, G: |n - (x,y,z)|) */
#define HT_GW_FLAG_COVER 0x200u     /* 0.2.0's coverage view (0x40 there), with ON: faint family colour outside boxes */
#define HT_GW_DEBUG_BITS 0x23fu     /* the bits the config key "flags" and "coverage" may set (ON..UP_ONLY, COVER) */
#define HT_GW_FLAG_COVER_020 0x40u  /* the 0.2.0 meaning of 0x40 in the config key "flags": mapped to HT_GW_FLAG_COVER */

typedef struct HtGwHeader {        /* offset 0, 32 bytes */
    float player[3];               /* player_position, world (= MSB) frame */
    float ring_radius;             /* m */
    unsigned box_count;            /* boxes that follow (the shader clamps to 128) */
    unsigned flags;                /* HT_GW_FLAG_* */
    unsigned pad[2];               /* 0 */
} HtGwHeader;
typedef struct HtGwBox {           /* box i at offset 32 + 32 * i */
    float cx, cy, cz;              /* centre = MSB bottom-centre + (0, h / 2, 0) */
    float cos_yaw;                 /* cos(MSB rot.y in radians) */
    float hx, hy, hz;              /* w / 2, h / 2, d / 2; hx NEGATIVE marks a subtractive box */
    float sin_yaw;                 /* sin(MSB rot.y in radians) */
} HtGwBox;
typedef struct HtGwWet {           /* offset 4128, 64 bytes (0.3.0) */
    float W, P;                    /* 4128: film and puddle amounts of the current area slot, 0..1 (0 and 0: the shader skips) */
    float preset, view;            /* 4136: look index (0 Light, 1 Medium, 2 Heavy) and view index (information only) */
    float a, b, c, T;              /* 4144: darkening a + b*phi of the film, c (0.4.0: not read), puddle threshold T (0: none) */
    float gW, gP, kB, fN;          /* 4160: gloss floor film / puddle (gP 0.4.0: not read), baked-specular boost, normal blend |fN| (fN < 0: x kept, else x negated) */
    float eye[3];                  /* 4176: the drawn eye (frame_info), world frame: orients the face normal */
    float edge;                    /* 4188: soft box edge, m (0.25) */
} HtGwWet;
typedef struct HtGwPuddle {        /* offset 4192, 64 bytes (0.4.0, HTGW-WET-4; v040_study PUDDLES.md 3.2; 0.4.1 WET-5) */
    float eR, eP, eE, kH;          /* 4192: rim width, pool offset and pool edge (noise units), height-proxy gain (gaps first) */
    float tint[3], kA;             /* 4208: puddle albedo target, linear (x (lum / L0)^gamma; x the film's darkening when kR 1),
                                      and its weight at full rim */
    float gamma, L0, gPool, F0p;   /* 4224: pattern exponent, cobble mean luminance, pool gloss floor, puddle F0 (linear) */
    float look;                    /* 4240: information: the puddle look's number (0 V0, 1 V1, 3 V3 - 0.4.0's numbers) */
    float rows;                    /* 4244: information: pool + 4 x amount + 16 x film (those rows' indices, packed) */
    float dark;                    /* 4248: information: the Puddle dark row (0 Vanilla 0.52, 1 0.70, 2 Off) */
    float kR;                      /* 4252: 0.4.1, READ by HTGW-WET-5: 1 = tint x (1 - w (a + b phi)), the puddle relative to
                                      the wet floor; 0 = 0.4.0's absolute tint (Off, V0) */
} HtGwPuddle;
typedef struct HtGwWall {          /* offset 4256, 48 bytes (0.5.0, HTGW-WET-6; v040_study WALLS.md 1.3-1.4; ht_gw_wall.h) */
    float aW, bW;                  /* 4256: READ: the wall darkening aW + bW phi at full wall wetness (kWall x the wall look's a, b) */
    float gWall;                   /* 4264: READ: the wall gloss target */
    float Ww;                      /* 4268: READ: the area slot's wall W, 0..1 (0: no wall lines run - Walls Off sends 0) */
    float kRun, runW, runL;        /* 4272: READ: vertical-run contrast (0: an even film), run width across and length down the face (m) */
    float kBW;                     /* 4284: READ: the baked-specular boost of a fully wet wall (kWall x the wall look's kB) */
    float kWall;                   /* 4288: information: wall strength against the floors (0: Off) */
    float row;                     /* 4292: information: the Walls row (0 By look, 1 Off, 2 Light, 3 Medium, 4 Heavy) */
    float look;                    /* 4296: information: the wall look used (0 Light, 1 Medium, 2 Heavy; -1 Off) */
    float Wwall;                   /* 4300: information: the ramp's wall W, also while Walls is Off (then Ww is 0) */
} HtGwWall;
typedef struct HtGwSheen {         /* offset 4304, 32 bytes (0.5.1; ht_gw_sheen.h). Pool sheen Off: all 32 bytes 0 */
    float k;                       /* 4304: READ by HTGW-WET-7: the Pool sheen strength kS (0: Off - no sheen line runs) */
    float s[3];                    /* 4308: spare, 0 (not read) */
    float c[3];                    /* 4320: spare, 0 (not read) */
    float row;                     /* 4332: information: the Pool sheen row (0 Off, 1 Weak, 2 Strong) */
} HtGwSheen;
typedef struct HtGwExtra {         /* offset 4336, 64 bytes (0.5.2; HTGW-WET-8). The new rows at their defaults: 4336..4383 0 */
    float kSat;                    /* 4336: READ: V4 Clear's saturation boost in the pool (0.2; 0 for every other look) */
    float clean;                   /* 4340: READ: Sheen area Clean (1) or Pool (0) */
    float yf;                      /* 4344: READ: Down faces -sin(angle) (0: Off) */
    float xkept;                   /* 4348: READ by the ripple lines: 1 = the G-buffer normal's x kept, 0 = negated (default) */
    float rA, rCell, rT, rFade;    /* 4352: READ: ripple max tilt (0: Off), cell (m), in-world time (s, wrapped), rain fade */
    float rSpeed, rLife, rWave, rCycle; /* 4368: READ: ring speed (m/s), life (s), wavelength (m), cycle (s) */
    float rPix;                    /* 4384: READ: the render pixel's size at 1 m (the ripples' far fade; 0 with Ripples Off) */
    float look;                    /* 4388: information: the Look row (0 Light, 1 Medium, 2 Heavy, 3 Auto, 4 Auto fast) */
    float S;                       /* 4392: information: the current slot's soak S (0 Light .. 1 Medium .. 2 Heavy) */
    float rows;                    /* 4396: information: Sheen area + 2 x Ripples + 8 x Down faces + 32 x Puddle look */
} HtGwExtra;
typedef struct HtGwSlope {         /* offset 4400, 16 bytes (0.5.4; HTGW-WET-9). 6-14 deg + Face: all 16 bytes 0 */
    float e0;                      /* 4400: READ: the puddle gate's lower edge cos(hi) (0: 6-14 deg = 0.5.3's literal 0.97) */
    float e1;                      /* 4404: READ: its upper edge cos(lo) (0: 6-14 deg = 0.5.3's literal 0.995; > 0: the row's edges) */
    float vtx;                     /* 4408: READ: Slope normal Vertex (1) or Face (0) */
    float rows;                    /* 4412: information: Puddle slope (0 6-14, 1 12-25, 2 20-35 deg) + 4 x Slope normal (0 Face, 1 Vertex) */
} HtGwSlope;
typedef struct HtGwData {
    HtGwHeader h;
    HtGwBox box[HT_GW_MAX_BOXES];
    HtGwWet wet;
    HtGwPuddle puddle;
    HtGwWall wall;
    HtGwSheen sheen;               /* 0.5.1 */
    HtGwExtra extra;               /* 0.5.2 */
    HtGwSlope slope;               /* 0.5.4 */
} HtGwData;                        /* 4416 bytes: the one upload */
#define HT_GW_WET_OFFSET 4128u
#define HT_GW_PUDDLE_OFFSET 4192u
#define HT_GW_PUDDLE_KR_OFFSET 4252u /* 0.4.1: bb_data_float4(4240).w */
#define HT_GW_WALL_OFFSET 4256u      /* 0.5.0: bb_data_float4(4256), bb_data_float4(4272) */
#define HT_GW_WALL_READ_END 4288u    /* 0.5.0: the shader reads 4256..4287 of the wall block; 4288..4303 are information */
#define HT_GW_V041_BYTES 4256u       /* what 0.4.0 and 0.4.1 upload, unchanged in 0.5.0 */
#define HT_GW_SHEEN_OFFSET 4304u     /* 0.5.1: bb_data_float4(4304).x = k, read by HTGW-WET-7; 4308..4335 spare / info */
#define HT_GW_V050_BYTES 4304u       /* what 0.5.0 uploads, unchanged in 0.5.1 with the new rows at their defaults */
#define HT_GW_V051_BYTES 4336u       /* what 0.5.1 uploads, unchanged in 0.5.2 with the new rows at their defaults */
#define HT_GW_EXTRA_OFFSET 4336u     /* 0.5.2: bb_data_float4(4336) kSat clean yf xkept, 4352 / 4368 ripples, 4384.x rPix */
#define HT_GW_EXTRA_READ_END 4388u   /* 0.5.2: HTGW-WET-8 reads 4336..4387 of the block; 4388..4399 are information */
#define HT_GW_RIPPLE_WRAP 64         /* 0.5.2: the ripple time wraps at this many cycles (the shader's literal 64.0f) */
#define HT_GW_V053_BYTES 4400u       /* what 0.5.2 and 0.5.3 upload, unchanged in 0.5.4 for every fixed look */
#define HT_GW_SLOPE_OFFSET 4400u     /* 0.5.4: bb_data_float4(4400) e0 e1 vtx (read by HTGW-WET-9), rows (information) */
#define HT_GW_SLOPE_READ_END 4412u   /* 0.5.4: HTGW-WET-9 reads 4400..4411 of the block; 4412..4415 are information */
#define HT_GW_DATA_BYTES 4416u       /* what 0.5.4 uploads */
#define HT_GW_V03_BYTES 4192u        /* the 0.3.x part, unchanged */
/* reserved blocks (documented above; not uploaded by 0.5.4) */
#define HT_GW_RSV_WALL_OFFSET 4256u  /* the wall area: 0.5.0 uses its first 48 bytes, 0.5.1 the next 32 for the sheen block,
                                        0.5.2 the next 64 for the extra block, 0.5.4 the next 16 for the slope block */
#define HT_GW_RSV_GRID_OFFSET 8192u
#define HT_GW_RSV_ENEMY_OFFSET 32768u
#define HT_GW_RSV_FREE_OFFSET 36864u
#define HT_GW_SHADER_DATA_MAX 65536u /* = BB_SHADER_DATA_BYTES (checked in ht_ground_wet_debug.c against the host header) */
typedef char ht_gw_header_is_32[sizeof(HtGwHeader) == 32 ? 1 : -1];
typedef char ht_gw_box_is_32[sizeof(HtGwBox) == 32 ? 1 : -1];
typedef char ht_gw_wet_is_64[sizeof(HtGwWet) == 64 ? 1 : -1];
typedef char ht_gw_puddle_is_64[sizeof(HtGwPuddle) == 64 ? 1 : -1];
typedef char ht_gw_wall_is_48[sizeof(HtGwWall) == 48 ? 1 : -1];
typedef char ht_gw_wet_at_4128[offsetof(HtGwData, wet) == HT_GW_WET_OFFSET ? 1 : -1];
typedef char ht_gw_eye_at_4176[offsetof(HtGwData, wet) + offsetof(HtGwWet, eye) == 4176u ? 1 : -1];
typedef char ht_gw_v03_part_is_4192[offsetof(HtGwData, puddle) == HT_GW_V03_BYTES ? 1 : -1];
typedef char ht_gw_puddle_at_4192[offsetof(HtGwData, puddle) == HT_GW_PUDDLE_OFFSET ? 1 : -1];
typedef char ht_gw_puddle_q0_at_4192[offsetof(HtGwData, puddle) + offsetof(HtGwPuddle, eR) == 4192u ? 1 : -1];
typedef char ht_gw_puddle_q1_at_4208[offsetof(HtGwData, puddle) + offsetof(HtGwPuddle, tint) == 4208u ? 1 : -1];
typedef char ht_gw_puddle_q2_at_4224[offsetof(HtGwData, puddle) + offsetof(HtGwPuddle, gamma) == 4224u ? 1 : -1];
typedef char ht_gw_puddle_info_at_4240[offsetof(HtGwData, puddle) + offsetof(HtGwPuddle, look) == 4240u ? 1 : -1];
typedef char ht_gw_puddle_kr_at_4252[offsetof(HtGwData, puddle) + offsetof(HtGwPuddle, kR) == HT_GW_PUDDLE_KR_OFFSET ? 1 : -1];
typedef char ht_gw_v041_part_is_4256[offsetof(HtGwData, wall) == HT_GW_V041_BYTES ? 1 : -1];
typedef char ht_gw_wall_at_4256[offsetof(HtGwData, wall) == HT_GW_WALL_OFFSET ? 1 : -1];
typedef char ht_gw_wall_k0_ww_at_4268[offsetof(HtGwData, wall) + offsetof(HtGwWall, Ww) == 4268u ? 1 : -1];
typedef char ht_gw_wall_k1_at_4272[offsetof(HtGwData, wall) + offsetof(HtGwWall, kRun) == 4272u ? 1 : -1];
typedef char ht_gw_wall_kbw_at_4284[offsetof(HtGwData, wall) + offsetof(HtGwWall, kBW) == 4284u ? 1 : -1];
typedef char ht_gw_wall_info_at_4288[offsetof(HtGwData, wall) + offsetof(HtGwWall, kWall) == HT_GW_WALL_READ_END ? 1 : -1];
typedef char ht_gw_sheen_is_32[sizeof(HtGwSheen) == 32 ? 1 : -1];
typedef char ht_gw_v050_part_is_4304[offsetof(HtGwData, sheen) == HT_GW_V050_BYTES ? 1 : -1];
typedef char ht_gw_sheen_at_4304[offsetof(HtGwData, sheen) + offsetof(HtGwSheen, k) == HT_GW_SHEEN_OFFSET ? 1 : -1];
typedef char ht_gw_sheen_q1_at_4320[offsetof(HtGwData, sheen) + offsetof(HtGwSheen, c) == 4320u ? 1 : -1];
typedef char ht_gw_sheen_row_at_4332[offsetof(HtGwData, sheen) + offsetof(HtGwSheen, row) == 4332u ? 1 : -1];
typedef char ht_gw_extra_is_64[sizeof(HtGwExtra) == 64 ? 1 : -1];
typedef char ht_gw_v051_part_is_4336[offsetof(HtGwData, extra) == HT_GW_V051_BYTES ? 1 : -1];
typedef char ht_gw_extra_at_4336[offsetof(HtGwData, extra) + offsetof(HtGwExtra, kSat) == HT_GW_EXTRA_OFFSET ? 1 : -1];
typedef char ht_gw_extra_yf_at_4344[offsetof(HtGwData, extra) + offsetof(HtGwExtra, yf) == 4344u ? 1 : -1];
typedef char ht_gw_extra_r0_at_4352[offsetof(HtGwData, extra) + offsetof(HtGwExtra, rA) == 4352u ? 1 : -1];
typedef char ht_gw_extra_r1_at_4368[offsetof(HtGwData, extra) + offsetof(HtGwExtra, rSpeed) == 4368u ? 1 : -1];
typedef char ht_gw_extra_r2_at_4384[offsetof(HtGwData, extra) + offsetof(HtGwExtra, rPix) == 4384u ? 1 : -1];
typedef char ht_gw_extra_info_at_4388[offsetof(HtGwData, extra) + offsetof(HtGwExtra, look) == HT_GW_EXTRA_READ_END ? 1 : -1];
typedef char ht_gw_slope_is_16[sizeof(HtGwSlope) == 16 ? 1 : -1];
typedef char ht_gw_v053_part_is_4400[offsetof(HtGwData, slope) == HT_GW_V053_BYTES ? 1 : -1];
typedef char ht_gw_slope_at_4400[offsetof(HtGwData, slope) + offsetof(HtGwSlope, e0) == HT_GW_SLOPE_OFFSET ? 1 : -1];
typedef char ht_gw_slope_vtx_at_4408[offsetof(HtGwData, slope) + offsetof(HtGwSlope, vtx) == 4408u ? 1 : -1];
typedef char ht_gw_slope_info_at_4412[offsetof(HtGwData, slope) + offsetof(HtGwSlope, rows) == HT_GW_SLOPE_READ_END ? 1 : -1];
typedef char ht_gw_slope_aligned[(HT_GW_SLOPE_OFFSET % 16u) == 0u ? 1 : -1];
typedef char ht_gw_data_is_4416[sizeof(HtGwData) == HT_GW_DATA_BYTES ? 1 : -1];
typedef char ht_gw_data_below_8192[HT_GW_DATA_BYTES < 8192u ? 1 : -1];
typedef char ht_gw_rsv_order[(HT_GW_V041_BYTES == HT_GW_RSV_WALL_OFFSET && HT_GW_DATA_BYTES <= HT_GW_RSV_GRID_OFFSET &&
                              HT_GW_RSV_WALL_OFFSET < HT_GW_RSV_GRID_OFFSET && HT_GW_RSV_GRID_OFFSET < HT_GW_RSV_ENEMY_OFFSET &&
                              HT_GW_RSV_ENEMY_OFFSET < HT_GW_RSV_FREE_OFFSET && HT_GW_RSV_FREE_OFFSET <= HT_GW_SHADER_DATA_MAX) ? 1 : -1];
typedef char ht_gw_rsv_aligned[((HT_GW_RSV_WALL_OFFSET | HT_GW_RSV_GRID_OFFSET | HT_GW_RSV_ENEMY_OFFSET | HT_GW_RSV_FREE_OFFSET |
                                 HT_GW_DATA_BYTES) % 16u) == 0u ? 1 : -1];
typedef char ht_gw_grid_fits_walls_sketch[HT_GW_RSV_ENEMY_OFFSET - HT_GW_RSV_GRID_OFFSET >= 20992u ? 1 : -1]; /* 20.5 KiB */
#ifdef __cplusplus
}
#endif
#endif
