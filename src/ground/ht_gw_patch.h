/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shader data layout of the ground plugin and its header flag bits.
 */
#ifndef HT_GW_PATCH_H
#define HT_GW_PATCH_H
#include <stddef.h>
#include "ht_gw_shelter.h"
#ifdef __cplusplus
extern "C" {
#endif
char* ht_gw_patch(const char* src, size_t n, char* why, size_t why_n);

#define HT_GW_MAX_BOXES 128u
/* header flag bits (HtGwHeader.flags, read by the shader as bb_data_uint4(16).y) */
#define HT_GW_FLAG_ON 0x01u         /* debug colours (ht_gw_post) on; 0 with WET 0 = the shader's own output */
#define HT_GW_FLAG_BOXES 0x02u      /* debug: red albedo inside an additive box and no subtractive box */
#define HT_GW_FLAG_GRID 0x04u       /* debug: dark lines on the 1 m world grid (x and z) */
#define HT_GW_FLAG_RING 0x08u       /* debug: yellow ring, radius ring_radius (<= 0: 1 m), within 2 m of player y */
#define HT_GW_FLAG_SUB_BLUE 0x10u   /* debug: blue albedo inside a subtractive box */
#define HT_GW_FLAG_UP_ONLY 0x20u
#define HT_GW_FLAG_WET 0x40u
#define HT_GW_FLAG_DBG_MASK 0x80u
#define HT_GW_FLAG_DBG_NORMAL 0x100u
#define HT_GW_FLAG_COVER 0x200u
#define HT_GW_FLAG_SHELTER 0x400u
#define HT_GW_FLAG_TINT 0x800u
#define HT_GW_DEBUG_BITS 0x23fu
#define HT_GW_FLAG_COVER_020 0x40u

typedef struct HtGwHeader {        /* offset 0, 32 bytes */
    float player[3];               /* player_position, world (= MSB) frame */
    float ring_radius;             /* m */
    unsigned box_count;            /* boxes that follow (the shader clamps to 128) */
    unsigned flags;                /* HT_GW_FLAG_* */
    unsigned pad[2];               /* 0 */
} HtGwHeader;
typedef struct HtGwBox {
    float cx, cy, cz;              /* centre = MSB bottom-centre + (0, h / 2, 0) */
    float cos_yaw;                 /* cos(MSB rot.y in radians) */
    float hx, hy, hz;              /* w / 2, h / 2, d / 2; hx NEGATIVE marks a subtractive box */
    float sin_yaw;                 /* sin(MSB rot.y in radians) */
} HtGwBox;
typedef struct HtGwWet {
    float W, P;                    /* 4128: film and puddle amounts of the current area slot, 0..1 (0 and 0: the shader skips) */
    float preset, view;            /* 4136: look index (0 Light, 1 Medium, 2 Heavy) and view index (information only) */
    float a, b, c, T;
    float gW, gP, kB, fN;
    float eye[3];                  /* 4176: the drawn eye (frame_info), world frame: orients the face normal */
    float edge;
} HtGwWet;
typedef struct HtGwPuddle {
    float eR, eP, eE, kH;          /* 4192: rim width, pool offset and pool edge (noise units), height-proxy gain (gaps first) */
    float tint[3], kA;
    float gamma, L0, gPool, F0p;   /* 4224: pattern exponent, cobble mean luminance, pool gloss floor, puddle F0 (linear) */
    float look;
    float rows;                    /* 4244: information: pool + 4 x amount + 16 x film (those rows' indices, packed) */
    float dark;
    float kR;
} HtGwPuddle;
typedef struct HtGwWall {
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
typedef struct HtGwSheen {
    float k;                       /* 4304: READ by HTGW-WET-7: the Pool sheen strength kS (0: Off - no sheen line runs) */
    float s[3];                    /* 4308: spare, 0 (not read) */
    float c[3];                    /* 4320: spare, 0 (not read) */
    float row;                     /* 4332: information: the Pool sheen row (0 Off, 1 Weak, 2 Strong) */
} HtGwSheen;
typedef struct HtGwExtra {
    float kSat;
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
typedef struct HtGwSlope {
    float e0;
    float e1;
    float vtx;                     /* 4408: READ: Slope normal Vertex (1) or Face (0) */
    float rows;
} HtGwSlope;
typedef struct HtGwData {
    HtGwHeader h;
    HtGwBox box[HT_GW_MAX_BOXES];
    HtGwWet wet;
    HtGwPuddle puddle;
    HtGwWall wall;
    HtGwSheen sheen;
    HtGwExtra extra;
    HtGwSlope slope;
} HtGwData;                        /* 4416 bytes: the one upload */
#define HT_GW_WET_OFFSET 4128u
#define HT_GW_PUDDLE_OFFSET 4192u
#define HT_GW_PUDDLE_KR_OFFSET 4252u
#define HT_GW_WALL_OFFSET 4256u
#define HT_GW_WALL_READ_END 4288u
#define HT_GW_V041_BYTES 4256u
#define HT_GW_SHEEN_OFFSET 4304u
#define HT_GW_V050_BYTES 4304u
#define HT_GW_V051_BYTES 4336u
#define HT_GW_EXTRA_OFFSET 4336u
#define HT_GW_EXTRA_READ_END 4388u
#define HT_GW_RIPPLE_WRAP 64
#define HT_GW_V053_BYTES 4400u
#define HT_GW_SLOPE_OFFSET 4400u
#define HT_GW_SLOPE_READ_END 4412u
#define HT_GW_DATA_BYTES 4416u
#define HT_GW_V03_BYTES 4192u
#define HT_GW_RSV_WALL_OFFSET 4256u
#define HT_GW_RSV_FREE_OFFSET 59456u
#define HT_GW_UPLOAD_BYTES 4480u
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
typedef char ht_gw_rsv_order[(HT_GW_V041_BYTES == HT_GW_RSV_WALL_OFFSET && HT_GW_UPLOAD_BYTES <= HT_GW_SH_WIN_OFFSET &&
                              HT_GW_RSV_FREE_OFFSET == HT_GW_SH_WIN_END && HT_GW_RSV_FREE_OFFSET <= HT_GW_SHADER_DATA_MAX) ? 1 : -1];
typedef char ht_gw_rsv_aligned[((HT_GW_RSV_WALL_OFFSET | HT_GW_SH_WIN_OFFSET | HT_GW_RSV_FREE_OFFSET | HT_GW_DATA_BYTES |
                                 HT_GW_UPLOAD_BYTES) % 16u) == 0u ? 1 : -1];
typedef struct HtGwUpload {
    HtGwData d;
    HtGwShParams s;                /* 4416..4479: the shelter layer's values (all 0 at mode 0) */
} HtGwUpload;
typedef char ht_gw_upload_is_4480[sizeof(HtGwUpload) == HT_GW_UPLOAD_BYTES && offsetof(HtGwUpload, s) == HT_GW_SH_PARAM_OFFSET ? 1 : -1];
#ifdef __cplusplus
}
#endif
#endif
