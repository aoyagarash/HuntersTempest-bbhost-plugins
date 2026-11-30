/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Generated table: the game pixel shaders the enemy plugin overrides.
 */
#pragma once

typedef struct HtEwRow {
    const char* name;
    const char* attr;
    const char* cb;
    const char* header;
    unsigned char lift; /* 0 plain, 1 ~lift row */
    const char* lift16;
    const char* ps;     /* short name for the logs */
    const char* paint;
    unsigned char glow;
} HtEwRow;

#define HT_EW_E21 "GXFlver_ColDifSpcBumpIbl_Bloody_Gbuf.ppo@e21e283a.ps"
#define HT_EW_70B "GXFlver_ColDifSpcBumpIbl_Bloody_Gbuf_[A].ppo@70bb42af.ps"
#define HT_EW_AA2 "GXFlver_ColDifSpcBumpIbl_Bloody_Df_Gbuf.ppo@aa2a9925.ps"
#define HT_EW_2BE "GXFlver_SSSIbl_Bloody_Gbuf.ppo@2be973ac.ps"
#define HT_EW_1C4 "GXFlver_SSSIbl_Bloody_Gbuf_[A].ppo@1c4c9a9f.ps"
#define HT_EW_3D4 "GXFlver_SSSEmiIblGlow_Bloody_Gbuf.ppo@3d4aa26d.ps"
#define HT_EW_C19 "GXFlver_ColDifSpcBumpEmiIblGlow_Bloody_Gbuf.ppo@c1986f33.ps"
#define HT_EW_B9B "GXFlver_ColDifSpcBumpIbl_Gbuf.ppo@b9bb200e.ps"
#define HT_EW_0F5 "GXFlver_ColDifSpcBumpIbl_Gbuf_[A].ppo@0f54e5f9.ps"
#define HT_EW_7DC "GXFlver_ColDifSpcBumpMulMaskIbl_Gbuf.ppo@7dc8d461.ps"
#define HT_EW_230 "GXFlver_ColDifSpcBumpMulMaskIbl_Gbuf_[A].ppo@2306872c.ps"
#define HT_EW_ED6 "GXFlver_ColDifSpcBumpEmiMulIbl_Bloody_Gbuf.ppo@ed6dfb99.ps"
#define HT_EW_709 "GXFlver_ColDifSpcBumpIbl_Bloody_Df_Gbuf_[A].ppo@7090112d.ps"
#define HT_EW_D65 "GXFlver_ColDifSpcBumpEmiIblGlow_Bloody_Gbuf_[A].ppo@d655c9f1.ps"
#define HT_EW_FF0 "GXFlver_ColDifSpcBumpTrIbl_Bloody_Gbuf_[A].ppo@ff0d534a.ps"
#define HT_EW_9AB "GXFlver_ColDifSpcBumpMulIbl_Bloody_Gbuf.ppo@9abe2f09.ps"
#define HT_EW_761 "GXFlver_ColDifSpcBumpEmiIbl_Bloody_Gbuf.ppo@761f73e3.ps"
#define HT_EW_AF5 "GXFlver_ColDifSpcBumpEmiIblGlow_Gbuf_[A].ppo@af56bad3.ps"
#define HT_EW_239 "GXFlver_ColDifSpcBumpEmiIblGlow_Gbuf.ppo@2390c887.ps"
#define HT_EW_2C4 "GXFlver_ColDifSpcBumpMulIbl_Gbuf.ppo@2c48fce0.ps"
#define HT_EW_H_E21 "// GXFlver_ColDifSpcBumpIbl_Bloody_Gbuf.ppo (e21e283a)"
#define HT_EW_H_70B "// GXFlver_ColDifSpcBumpIbl_Bloody_Gbuf_[A].ppo (70bb42af)"
#define HT_EW_H_AA2 "// GXFlver_ColDifSpcBumpIbl_Bloody_Df_Gbuf.ppo (aa2a9925)"
#define HT_EW_H_2BE "// GXFlver_SSSIbl_Bloody_Gbuf.ppo (2be973ac)"
#define HT_EW_H_1C4 "// GXFlver_SSSIbl_Bloody_Gbuf_[A].ppo (1c4c9a9f)"
#define HT_EW_H_3D4 "// GXFlver_SSSEmiIblGlow_Bloody_Gbuf.ppo (3d4aa26d)"
#define HT_EW_H_C19 "// GXFlver_ColDifSpcBumpEmiIblGlow_Bloody_Gbuf.ppo (c1986f33)"
#define HT_EW_H_B9B "// GXFlver_ColDifSpcBumpIbl_Gbuf.ppo (b9bb200e)"
#define HT_EW_H_0F5 "// GXFlver_ColDifSpcBumpIbl_Gbuf_[A].ppo (0f54e5f9)"
#define HT_EW_H_7DC "// GXFlver_ColDifSpcBumpMulMaskIbl_Gbuf.ppo (7dc8d461)"
#define HT_EW_H_230 "// GXFlver_ColDifSpcBumpMulMaskIbl_Gbuf_[A].ppo (2306872c)"
#define HT_EW_H_ED6 "// GXFlver_ColDifSpcBumpEmiMulIbl_Bloody_Gbuf.ppo (ed6dfb99)"
#define HT_EW_H_709 "// GXFlver_ColDifSpcBumpIbl_Bloody_Df_Gbuf_[A].ppo (7090112d)"
#define HT_EW_H_D65 "// GXFlver_ColDifSpcBumpEmiIblGlow_Bloody_Gbuf_[A].ppo (d655c9f1)"
#define HT_EW_H_FF0 "// GXFlver_ColDifSpcBumpTrIbl_Bloody_Gbuf_[A].ppo (ff0d534a)"
#define HT_EW_H_9AB "// GXFlver_ColDifSpcBumpMulIbl_Bloody_Gbuf.ppo (9abe2f09)"
#define HT_EW_H_761 "// GXFlver_ColDifSpcBumpEmiIbl_Bloody_Gbuf.ppo (761f73e3)"
#define HT_EW_H_AF5 "// GXFlver_ColDifSpcBumpEmiIblGlow_Gbuf_[A].ppo (af56bad3)"
#define HT_EW_H_239 "// GXFlver_ColDifSpcBumpEmiIblGlow_Gbuf.ppo (2390c887)"
#define HT_EW_H_2C4 "// GXFlver_ColDifSpcBumpMulIbl_Gbuf.ppo (2c48fce0)"
#define HT_EW_DBE "GXFlver_Grass_Gbuf_[A].ppo@dbeccd9c.ps"
#define HT_EW_H_DBE "// GXFlver_Grass_Gbuf_[A].ppo (dbeccd9c)"
#define HT_EW_PLANT_PS "dbeccd9c"

#define HT_EW_ROWS 126
#define HT_EW_LIFTS 105
#define HT_EW_PS_COUNT 21
static const HtEwRow HT_EW_TABLE[HT_EW_ROWS] = {
    {HT_EW_E21, "attr4", "cb1", HT_EW_H_E21, 0, "4241285039de19ff", "e21e283a", "img3", 0},
    {HT_EW_E21 "~4241285039de19ff", "attr4", "cb1", HT_EW_H_E21, 1, "4241285039de19ff", "e21e283a", "img3", 0},
    {HT_EW_E21 "~a5d5880016031456", "attr4", "cb1", HT_EW_H_E21, 1, "a5d5880016031456", "e21e283a", "img3", 0},
    {HT_EW_E21 "~d086bcdc11f0f8ff", "attr4", "cb1", HT_EW_H_E21, 1, "d086bcdc11f0f8ff", "e21e283a", "img3", 0},
    {HT_EW_E21 "~d092fa71cef8c3ce", "attr4", "cb1", HT_EW_H_E21, 1, "d092fa71cef8c3ce", "e21e283a", "img3", 0},
    {HT_EW_E21 "~b2c43821f978c0ab", "attr4", "cb1", HT_EW_H_E21, 1, "b2c43821f978c0ab", "e21e283a", "img3", 0},
    {HT_EW_E21 "~1bdf0afcc3ff1d96", "attr4", "cb1", HT_EW_H_E21, 1, "1bdf0afcc3ff1d96", "e21e283a", "img3", 0},
    {HT_EW_70B, "attr4", "cb1", HT_EW_H_70B, 0, "b06efbf79d544eec", "70bb42af", "img5", 0},
    {HT_EW_70B "~b06efbf79d544eec", "attr4", "cb1", HT_EW_H_70B, 1, "b06efbf79d544eec", "70bb42af", "img5", 0},
    {HT_EW_70B "~554c8ce1614e1a45", "attr4", "cb1", HT_EW_H_70B, 1, "554c8ce1614e1a45", "70bb42af", "img5", 0},
    {HT_EW_70B "~d07ffb38b1c28e15", "attr4", "cb1", HT_EW_H_70B, 1, "d07ffb38b1c28e15", "70bb42af", "img5", 0},
    {HT_EW_70B "~7d1dc114103d4727", "attr4", "cb1", HT_EW_H_70B, 1, "7d1dc114103d4727", "70bb42af", "img5", 0},
    {HT_EW_70B "~01118c2ee57259dc", "attr4", "cb1", HT_EW_H_70B, 1, "01118c2ee57259dc", "70bb42af", "img5", 0},
    {HT_EW_70B "~c34f17507b41d7c2", "attr4", "cb1", HT_EW_H_70B, 1, "c34f17507b41d7c2", "70bb42af", "img5", 0},
    {HT_EW_70B "~9cd64b58542df405", "attr4", "cb1", HT_EW_H_70B, 1, "9cd64b58542df405", "70bb42af", "img5", 0},
    {HT_EW_70B "~a55c0dcb9472099d", "attr4", "cb1", HT_EW_H_70B, 1, "a55c0dcb9472099d", "70bb42af", "img5", 0},
    {HT_EW_70B "~5619878abd1f75a7", "attr4", "cb1", HT_EW_H_70B, 1, "5619878abd1f75a7", "70bb42af", "img5", 0},
    {HT_EW_AA2, "attr3", "cb1", HT_EW_H_AA2, 0, "030008c390efd3a6", "aa2a9925", "img9", 0},
    {HT_EW_AA2 "~030008c390efd3a6", "attr3", "cb1", HT_EW_H_AA2, 1, "030008c390efd3a6", "aa2a9925", "img9", 0},
    {HT_EW_AA2 "~7865b0cfc3d68a36", "attr3", "cb1", HT_EW_H_AA2, 1, "7865b0cfc3d68a36", "aa2a9925", "img9", 0},
    {HT_EW_AA2 "~44c0beb4b4bf30ea", "attr3", "cb1", HT_EW_H_AA2, 1, "44c0beb4b4bf30ea", "aa2a9925", "img9", 0},
    {HT_EW_AA2 "~306e870da5f9a1b1", "attr3", "cb1", HT_EW_H_AA2, 1, "306e870da5f9a1b1", "aa2a9925", "img9", 0},
    {HT_EW_AA2 "~4c63977a98af6a24", "attr3", "cb1", HT_EW_H_AA2, 1, "4c63977a98af6a24", "aa2a9925", "img9", 0},
    {HT_EW_AA2 "~56ebb2a5e0fcc745", "attr3", "cb1", HT_EW_H_AA2, 1, "56ebb2a5e0fcc745", "aa2a9925", "img9", 0},
    {HT_EW_2BE, "attr4", "cb1", HT_EW_H_2BE, 0, "eaca82471a314407", "2be973ac", "img3", 0},
    {HT_EW_2BE "~eaca82471a314407", "attr4", "cb1", HT_EW_H_2BE, 1, "eaca82471a314407", "2be973ac", "img3", 0},
    {HT_EW_2BE "~0efc442e8d4ca953", "attr4", "cb1", HT_EW_H_2BE, 1, "0efc442e8d4ca953", "2be973ac", "img3", 0},
    {HT_EW_2BE "~a1658afb8ca814a6", "attr4", "cb1", HT_EW_H_2BE, 1, "a1658afb8ca814a6", "2be973ac", "img3", 0},
    {HT_EW_1C4, "attr4", "cb1", HT_EW_H_1C4, 0, "bc8016be2de52e95", "1c4c9a9f", "img5", 0},
    {HT_EW_1C4 "~bc8016be2de52e95", "attr4", "cb1", HT_EW_H_1C4, 1, "bc8016be2de52e95", "1c4c9a9f", "img5", 0},
    {HT_EW_1C4 "~6b129ce240860932", "attr4", "cb1", HT_EW_H_1C4, 1, "6b129ce240860932", "1c4c9a9f", "img5", 0},
    {HT_EW_1C4 "~b1192f5c127cf288", "attr4", "cb1", HT_EW_H_1C4, 1, "b1192f5c127cf288", "1c4c9a9f", "img5", 0},
    {HT_EW_1C4 "~12243effd0b51bb8", "attr4", "cb1", HT_EW_H_1C4, 1, "12243effd0b51bb8", "1c4c9a9f", "img5", 0},
    {HT_EW_1C4 "~41ca75af9395af75", "attr4", "cb1", HT_EW_H_1C4, 1, "41ca75af9395af75", "1c4c9a9f", "img5", 0},
    {HT_EW_1C4 "~cf90872b2aad7a4d", "attr4", "cb1", HT_EW_H_1C4, 1, "cf90872b2aad7a4d", "1c4c9a9f", "img5", 0},
    {HT_EW_3D4, "attr4", "cb1", HT_EW_H_3D4, 0, "5330f41af5d409f5", "3d4aa26d", "img3", 1},
    {HT_EW_3D4 "~5330f41af5d409f5", "attr4", "cb1", HT_EW_H_3D4, 1, "5330f41af5d409f5", "3d4aa26d", "img3", 1},
    {HT_EW_3D4 "~7653b147b3f4b386", "attr4", "cb1", HT_EW_H_3D4, 1, "7653b147b3f4b386", "3d4aa26d", "img3", 1},
    {HT_EW_3D4 "~daa331a5cdb9600f", "attr4", "cb1", HT_EW_H_3D4, 1, "daa331a5cdb9600f", "3d4aa26d", "img3", 1},
    {HT_EW_C19, "attr4", "cb1", HT_EW_H_C19, 0, "79685c969cba4b3e", "c1986f33", "img3", 1},
    {HT_EW_C19 "~79685c969cba4b3e", "attr4", "cb1", HT_EW_H_C19, 1, "79685c969cba4b3e", "c1986f33", "img3", 1},
    {HT_EW_C19 "~3fbf3bde72a719f3", "attr4", "cb1", HT_EW_H_C19, 1, "3fbf3bde72a719f3", "c1986f33", "img3", 1},
    {HT_EW_C19 "~037addd360456f44", "attr4", "cb1", HT_EW_H_C19, 1, "037addd360456f44", "c1986f33", "img3", 1},
    {HT_EW_B9B, "attr3", "cb1", HT_EW_H_B9B, 0, "82892d083dd1315b", "b9bb200e", 0, 0},
    {HT_EW_B9B "~82892d083dd1315b", "attr3", "cb1", HT_EW_H_B9B, 1, "82892d083dd1315b", "b9bb200e", 0, 0},
    {HT_EW_B9B "~c033e28ca490f68a", "attr3", "cb1", HT_EW_H_B9B, 1, "c033e28ca490f68a", "b9bb200e", 0, 0},
    {HT_EW_B9B "~7afabefe9b98cad0", "attr3", "cb1", HT_EW_H_B9B, 1, "7afabefe9b98cad0", "b9bb200e", 0, 0},
    {HT_EW_B9B "~f4da26c5382fbb47", "attr3", "cb1", HT_EW_H_B9B, 1, "f4da26c5382fbb47", "b9bb200e", 0, 0},
    {HT_EW_B9B "~85422bf2f0407fcf", "attr3", "cb1", HT_EW_H_B9B, 1, "85422bf2f0407fcf", "b9bb200e", 0, 0},
    {HT_EW_B9B "~746d917e33f7c75a", "attr3", "cb1", HT_EW_H_B9B, 1, "746d917e33f7c75a", "b9bb200e", 0, 0},
    {HT_EW_0F5, "attr3", "cb1", HT_EW_H_0F5, 0, "822637502f83de56", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~822637502f83de56", "attr3", "cb1", HT_EW_H_0F5, 1, "822637502f83de56", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~b17911e3e98fe510", "attr3", "cb1", HT_EW_H_0F5, 1, "b17911e3e98fe510", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~3f8c065a2d2d1860", "attr3", "cb1", HT_EW_H_0F5, 1, "3f8c065a2d2d1860", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~88b8acba61283e2b", "attr3", "cb1", HT_EW_H_0F5, 1, "88b8acba61283e2b", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~67503582ffcd7853", "attr3", "cb1", HT_EW_H_0F5, 1, "67503582ffcd7853", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~dfd0b477ed3af8fd", "attr3", "cb1", HT_EW_H_0F5, 1, "dfd0b477ed3af8fd", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~a95b6bb86ffc99a3", "attr3", "cb1", HT_EW_H_0F5, 1, "a95b6bb86ffc99a3", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~f3f2b5a499ddb493", "attr3", "cb1", HT_EW_H_0F5, 1, "f3f2b5a499ddb493", "0f54e5f9", 0, 0},
    {HT_EW_0F5 "~919706beeff101a3", "attr3", "cb1", HT_EW_H_0F5, 1, "919706beeff101a3", "0f54e5f9", 0, 0},
    {HT_EW_7DC, "attr5", "cb4", HT_EW_H_7DC, 0, "395f256ab1f46063", "7dc8d461", 0, 0},
    {HT_EW_7DC "~395f256ab1f46063", "attr5", "cb4", HT_EW_H_7DC, 1, "395f256ab1f46063", "7dc8d461", 0, 0},
    {HT_EW_7DC "~27a5e0023596d259", "attr5", "cb4", HT_EW_H_7DC, 1, "27a5e0023596d259", "7dc8d461", 0, 0},
    {HT_EW_7DC "~e6536a4de8e9ca40", "attr5", "cb4", HT_EW_H_7DC, 1, "e6536a4de8e9ca40", "7dc8d461", 0, 0},
    {HT_EW_230, "attr5", "cb1", HT_EW_H_230, 0, "46ceead4cfe39ba4", "2306872c", 0, 0},
    {HT_EW_230 "~46ceead4cfe39ba4", "attr5", "cb1", HT_EW_H_230, 1, "46ceead4cfe39ba4", "2306872c", 0, 0},
    {HT_EW_230 "~1d984eccab813fac", "attr5", "cb1", HT_EW_H_230, 1, "1d984eccab813fac", "2306872c", 0, 0},
    {HT_EW_230 "~c730f397a11ee7a5", "attr5", "cb1", HT_EW_H_230, 1, "c730f397a11ee7a5", "2306872c", 0, 0},
    {HT_EW_ED6, "attr5", "cb1", HT_EW_H_ED6, 0, "8b0acaf4f2d7c2ae", "ed6dfb99", "img5", 1},
    {HT_EW_ED6 "~8b0acaf4f2d7c2ae", "attr5", "cb1", HT_EW_H_ED6, 1, "8b0acaf4f2d7c2ae", "ed6dfb99", "img5", 1},
    {HT_EW_ED6 "~d1def62995741bfc", "attr5", "cb1", HT_EW_H_ED6, 1, "d1def62995741bfc", "ed6dfb99", "img5", 1},
    {HT_EW_ED6 "~9b2f7e17dc6a762f", "attr5", "cb1", HT_EW_H_ED6, 1, "9b2f7e17dc6a762f", "ed6dfb99", "img5", 1},
    {HT_EW_709, "attr3", "cb1", HT_EW_H_709, 0, "33107c4f4d2e69b6", "7090112d", "img10", 0},
    {HT_EW_709 "~33107c4f4d2e69b6", "attr3", "cb1", HT_EW_H_709, 1, "33107c4f4d2e69b6", "7090112d", "img10", 0},
    {HT_EW_709 "~de482ca82688e998", "attr3", "cb1", HT_EW_H_709, 1, "de482ca82688e998", "7090112d", "img10", 0},
    {HT_EW_709 "~0c9c41995b448f34", "attr3", "cb1", HT_EW_H_709, 1, "0c9c41995b448f34", "7090112d", "img10", 0},
    {HT_EW_709 "~c97053924e3cfe6e", "attr3", "cb1", HT_EW_H_709, 1, "c97053924e3cfe6e", "7090112d", "img10", 0},
    {HT_EW_709 "~43f8372a039fd2e5", "attr3", "cb1", HT_EW_H_709, 1, "43f8372a039fd2e5", "7090112d", "img10", 0},
    {HT_EW_709 "~e7f3abd8e51643b9", "attr3", "cb1", HT_EW_H_709, 1, "e7f3abd8e51643b9", "7090112d", "img10", 0},
    {HT_EW_709 "~fbd30280efddfed9", "attr3", "cb1", HT_EW_H_709, 1, "fbd30280efddfed9", "7090112d", "img10", 0},
    {HT_EW_709 "~d38cbb59bea6cf59", "attr3", "cb1", HT_EW_H_709, 1, "d38cbb59bea6cf59", "7090112d", "img10", 0},
    {HT_EW_709 "~75d239caca06b893", "attr3", "cb1", HT_EW_H_709, 1, "75d239caca06b893", "7090112d", "img10", 0},
    {HT_EW_D65, "attr4", "cb1", HT_EW_H_D65, 0, "1a734b864b6bd072", "d655c9f1", "img5", 1},
    {HT_EW_D65 "~1a734b864b6bd072", "attr4", "cb1", HT_EW_H_D65, 1, "1a734b864b6bd072", "d655c9f1", "img5", 1},
    {HT_EW_D65 "~22fc8b6c5494a596", "attr4", "cb1", HT_EW_H_D65, 1, "22fc8b6c5494a596", "d655c9f1", "img5", 1},
    {HT_EW_D65 "~0484decc64b88480", "attr4", "cb1", HT_EW_H_D65, 1, "0484decc64b88480", "d655c9f1", "img5", 1},
    {HT_EW_D65 "~2175d48138b6f877", "attr4", "cb1", HT_EW_H_D65, 1, "2175d48138b6f877", "d655c9f1", "img5", 1},
    {HT_EW_D65 "~0cedf5acf6b0eca5", "attr4", "cb1", HT_EW_H_D65, 1, "0cedf5acf6b0eca5", "d655c9f1", "img5", 1},
    {HT_EW_D65 "~88d6f4fe7e3ebccd", "attr4", "cb1", HT_EW_H_D65, 1, "88d6f4fe7e3ebccd", "d655c9f1", "img5", 1},
    {HT_EW_FF0, "attr4", "cb1", HT_EW_H_FF0, 0, "77db38471980c8e4", "ff0d534a", "img5", 0},
    {HT_EW_FF0 "~77db38471980c8e4", "attr4", "cb1", HT_EW_H_FF0, 1, "77db38471980c8e4", "ff0d534a", "img5", 0},
    {HT_EW_FF0 "~88a93da85d43e121", "attr4", "cb1", HT_EW_H_FF0, 1, "88a93da85d43e121", "ff0d534a", "img5", 0},
    {HT_EW_FF0 "~2df88d4d1110d030", "attr4", "cb1", HT_EW_H_FF0, 1, "2df88d4d1110d030", "ff0d534a", "img5", 0},
    {HT_EW_FF0 "~383af7ef3cc4342c", "attr4", "cb1", HT_EW_H_FF0, 1, "383af7ef3cc4342c", "ff0d534a", "img5", 0},
    {HT_EW_FF0 "~2e4bc6cd4f0dd8f3", "attr4", "cb1", HT_EW_H_FF0, 1, "2e4bc6cd4f0dd8f3", "ff0d534a", "img5", 0},
    {HT_EW_FF0 "~3e1fafc671d22ab8", "attr4", "cb1", HT_EW_H_FF0, 1, "3e1fafc671d22ab8", "ff0d534a", "img5", 0},
    {HT_EW_9AB, "attr5", "cb1", HT_EW_H_9AB, 0, "5a7f1180b5e280f1", "9abe2f09", "img5", 0},
    {HT_EW_9AB "~5a7f1180b5e280f1", "attr5", "cb1", HT_EW_H_9AB, 1, "5a7f1180b5e280f1", "9abe2f09", "img5", 0},
    {HT_EW_9AB "~2c26b1a309778b40", "attr5", "cb1", HT_EW_H_9AB, 1, "2c26b1a309778b40", "9abe2f09", "img5", 0},
    {HT_EW_9AB "~6c88f2cc0459552d", "attr5", "cb1", HT_EW_H_9AB, 1, "6c88f2cc0459552d", "9abe2f09", "img5", 0},
    {HT_EW_761, "attr4", "cb1", HT_EW_H_761, 0, "2d3a73364b84fa19", "761f73e3", "img3", 1},
    {HT_EW_761 "~2d3a73364b84fa19", "attr4", "cb1", HT_EW_H_761, 1, "2d3a73364b84fa19", "761f73e3", "img3", 1},
    {HT_EW_761 "~e440038851dc2a8d", "attr4", "cb1", HT_EW_H_761, 1, "e440038851dc2a8d", "761f73e3", "img3", 1},
    {HT_EW_761 "~d50b85c6e7408e3c", "attr4", "cb1", HT_EW_H_761, 1, "d50b85c6e7408e3c", "761f73e3", "img3", 1},
    {HT_EW_AF5, "attr3", "cb1", HT_EW_H_AF5, 0, "a237411ed9eaa27f", "af56bad3", 0, 1},
    {HT_EW_AF5 "~a237411ed9eaa27f", "attr3", "cb1", HT_EW_H_AF5, 1, "a237411ed9eaa27f", "af56bad3", 0, 1},
    {HT_EW_AF5 "~6762bec0dd96abd5", "attr3", "cb1", HT_EW_H_AF5, 1, "6762bec0dd96abd5", "af56bad3", 0, 1},
    {HT_EW_AF5 "~e0e05a8021980b59", "attr3", "cb1", HT_EW_H_AF5, 1, "e0e05a8021980b59", "af56bad3", 0, 1},
    {HT_EW_AF5 "~b852ce57bc751a34", "attr3", "cb1", HT_EW_H_AF5, 1, "b852ce57bc751a34", "af56bad3", 0, 1},
    {HT_EW_AF5 "~7183630880eab728", "attr3", "cb1", HT_EW_H_AF5, 1, "7183630880eab728", "af56bad3", 0, 1},
    {HT_EW_AF5 "~f97b5b47bd45ca8e", "attr3", "cb1", HT_EW_H_AF5, 1, "f97b5b47bd45ca8e", "af56bad3", 0, 1},
    {HT_EW_239, "attr3", "cb1", HT_EW_H_239, 0, "1a2901f0d008ff38", "2390c887", 0, 1},
    {HT_EW_239 "~1a2901f0d008ff38", "attr3", "cb1", HT_EW_H_239, 1, "1a2901f0d008ff38", "2390c887", 0, 1},
    {HT_EW_239 "~a467acb5c696d3ab", "attr3", "cb1", HT_EW_H_239, 1, "a467acb5c696d3ab", "2390c887", 0, 1},
    {HT_EW_239 "~157d7bcc7bee775c", "attr3", "cb1", HT_EW_H_239, 1, "157d7bcc7bee775c", "2390c887", 0, 1},
    {HT_EW_2C4, "attr5", "cb1", HT_EW_H_2C4, 0, "0c4132c68a712378", "2c48fce0", 0, 0},
    {HT_EW_2C4 "~0c4132c68a712378", "attr5", "cb1", HT_EW_H_2C4, 1, "0c4132c68a712378", "2c48fce0", 0, 0},
    {HT_EW_2C4 "~8cecb67ac7c376f3", "attr5", "cb1", HT_EW_H_2C4, 1, "8cecb67ac7c376f3", "2c48fce0", 0, 0},
    {HT_EW_2C4 "~15e2b7c2e6cb2ab7", "attr5", "cb1", HT_EW_H_2C4, 1, "15e2b7c2e6cb2ab7", "2c48fce0", 0, 0},
    {HT_EW_DBE, "attr2", "cb1", HT_EW_H_DBE, 0, "4a5773139634aad2", "dbeccd9c", 0, 0},
    {HT_EW_DBE "~4a5773139634aad2", "attr2", "cb1", HT_EW_H_DBE, 1, "4a5773139634aad2", "dbeccd9c", 0, 0},
    {HT_EW_DBE "~ae39fefbf70c6657", "attr2", "cb1", HT_EW_H_DBE, 1, "ae39fefbf70c6657", "dbeccd9c", 0, 0},
    {HT_EW_DBE "~75b8aa8b48ebf699", "attr2", "cb1", HT_EW_H_DBE, 1, "75b8aa8b48ebf699", "dbeccd9c", 0, 0},
    {HT_EW_DBE "~e9a83f01e6cd44a8", "attr2", "cb1", HT_EW_H_DBE, 1, "e9a83f01e6cd44a8", "dbeccd9c", 0, 0},
    {HT_EW_DBE "~d4c4afb507a37d5f", "attr2", "cb1", HT_EW_H_DBE, 1, "d4c4afb507a37d5f", "dbeccd9c", 0, 0},
    {HT_EW_DBE "~116fa285f8079fa3", "attr2", "cb1", HT_EW_H_DBE, 1, "116fa285f8079fa3", "dbeccd9c", 0, 0},
};
