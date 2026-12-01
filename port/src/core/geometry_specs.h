/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | 1.1.0-S5g (11-28): back to the 7346816-byte table of 1.1.0-S1..S5b (the user rolled GPT's 11-27 indoor data back; boxes instead). */
#define HT_ATLAS_BYTES 7346816u
#define HT_ATLAS_CRC 0x1ccb58fcu
/* 1.1.0-S5c (11-28): GPT's indoor Surface1 of 11-27 (m24_02 + m26, slots 22 23 30 31 101-104 new; the old tables kept, the new ones
 * appended): the table 7346816 -> 41163392 bytes (crc 1ccb58fc -> f8e7f249) and the four m24_02 / m26 lines. Only this one set is
 * read. HT_ATLAS_PREV_BYTES is only named in the log when a table of that size is refused (the 1.1.0-S1 .. S5b table). */
#define HT_ATLAS_PREV_BYTES 41163392u /* 1.1.0-S5g: GPT 11-27 indoor table (refused; rolled back by the user 11-28) */
static const struct { const char *name; unsigned bytes,crc,slot; } sources[]={
    {"m21_01_00_00.hrf",21592u,0xbf150600u,3u},
    {"m21_01_00_00.hrs",5760u,0x61e3d61au,2u},
    {"m22_00_00_00.hrf",8752u,0xc1efa0e7u,7u},
    {"m22_00_00_00.hrs",1064u,0xd5e365d8u,6u},
    {"m23_00_00_00.hrs",57968u,0x7b69c050u,12u},
    {"m24_00_00_00.hrs",11960u,0xe842058au,18u},
    {"m24_01_00_00.hrf",55016u,0x6f1a4a80u,21u},
    {"m24_01_00_00.hrs",433352u,0xa178a4c6u,20u},
    {"m24_02_00_00.hrf",14088u,0x3accd46du,23u},
    {"m24_02_00_00.hrs",11584u,0xdbf8ab22u,22u},
    {"m26_00_00_00.hrf",7088u,0x6880b0a9u,31u},
    {"m26_00_00_00.hrs",554320u,0x5153aa3du,30u},
    {"m27_00_00_00.hrs",15640u,0xcac84dcau,36u},
    {"m28_00_00_00.hrf",5312u,0x9c5553beu,43u},
    {"m28_00_00_00.hrs",24032u,0x726f40d5u,42u},
    {"m32_00_00_00.hrf",35872u,0x0bcf0f2eu,67u},
    {"m32_00_00_00.hrs",158560u,0xf2862bf7u,66u},
    {"m33_00_00_00.hrs",14576u,0xbc6bd28bu,72u},
    {"m34_00_00_00.hrf",18760u,0x1a1b64e9u,79u},
    {"m34_00_00_00.hrs",46904u,0xe3084281u,78u},
    {"m35_00_00_00.hrf",18760u,0x6f5e09cdu,85u},
    {"m35_00_00_00.hrs",42488u,0x4b1f6663u,84u},
    {"m36_00_00_00.hrs",10232u,0x041cbf69u,90u},
};
