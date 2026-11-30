/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Generated table: the game pixel shaders the ground plugin overrides.
 */
#pragma once

#define HT_GW_FAMILY_BUMP 0
#define HT_GW_FAMILY_MUL 1
#define HT_GW_FAMILY_MULMASK 2
#define HT_GW_FAMILY_DIRTMASK 3
#define HT_GW_FAMILY_EMI 4
#define HT_GW_FAMILY_SNOW 5
#define HT_GW_FAMILY_SNOW_GBUF2 6
#define HT_GW_FAMILY_BURN 7
#define HT_GW_FAMILY_POM 8
#define HT_GW_FAMILY_COUNT 9
static const char* const HT_GW_FAMILY_NAMES[HT_GW_FAMILY_COUNT] = {"Bump", "Mul", "MulMask", "DirtMask", "Emi", "Snow", "Snow_Gbuf2", "Burn", "Pom"};

typedef struct HtGwEntry {
    const char* name;
    const char* attr;
    const char* cb;
    const char* header;
    unsigned char family;
    unsigned char lift;
    const char* lift16;
} HtGwEntry;

#define HT_GW_ENTRIES 128
#define HT_GW_PLAIN_ENTRIES 80
static const HtGwEntry HT_GW_TABLE[HT_GW_ENTRIES] = {
    {"GXFlver_ColDifSpcBumpDOL_Burn_Gbuf.ppo@dca13fda.ps", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDOL_Burn_Gbuf.ppo (dca13fda)", 7, 0, "71333bd500481304"},
    {"GXFlver_ColDifSpcBumpDOL_Burn_Gbuf_[A].ppo@7519581a.ps", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDOL_Burn_Gbuf_[A].ppo (7519581a)", 7, 0, "16ba913828fcf9f7"},
    {"GXFlver_ColDifSpcBumpDOL_DeepSnow_Gbuf.ppo@1854e3fb.ps", "attr4", "cb3", "// GXFlver_ColDifSpcBumpDOL_DeepSnow_Gbuf.ppo (1854e3fb)", 5, 0, "d7e3c1341478d380"},
    {"GXFlver_ColDifSpcBumpDOL_DeepSnow_Gbuf_[A].ppo@c4d5f5ef.ps", "attr4", "cb3", "// GXFlver_ColDifSpcBumpDOL_DeepSnow_Gbuf_[A].ppo (c4d5f5ef)", 5, 0, "60cf176cd79708eb"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf.ppo@bb10e440.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf.ppo (bb10e440)", 0, 0, "aac0d1a23a45406f"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf.ppo@bb10e440.ps~aac0d1a23a45406f", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf.ppo (bb10e440)", 0, 1, "aac0d1a23a45406f"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf.ppo@bb10e440.ps~4a1c05099f674c6f", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf.ppo (bb10e440)", 0, 1, "4a1c05099f674c6f"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf.ppo@bb10e440.ps~5cb8b22aace14845", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf.ppo (bb10e440)", 0, 1, "5cb8b22aace14845"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf.ppo@bb10e440.ps~ec02b5643bc0b0ce", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf.ppo (bb10e440)", 0, 1, "ec02b5643bc0b0ce"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf.ppo@bb10e440.ps~3e26f2b1c101d513", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf.ppo (bb10e440)", 0, 1, "3e26f2b1c101d513"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf.ppo@bb10e440.ps~7d32c44704368c2c", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf.ppo (bb10e440)", 0, 1, "7d32c44704368c2c"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 0, "ae6989af2833f41c"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~41e526cefb6170f6", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "41e526cefb6170f6"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~5836d6a825c6533e", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "5836d6a825c6533e"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~4234ccb964483851", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "4234ccb964483851"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~ae6989af2833f41c", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "ae6989af2833f41c"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~8bfc206f52bf365a", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "8bfc206f52bf365a"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~f847cb2930dc88db", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "f847cb2930dc88db"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~f7f42b097268b321", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "f7f42b097268b321"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~b75aabc537d9dd09", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "b75aabc537d9dd09"},
    {"GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo@1c3953c6.ps~3ac49c6e08a764fc", "attr4", "cb1", "// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)", 0, 1, "3ac49c6e08a764fc"},
    {"GXFlver_ColDifSpcBumpDOL_Snow_Gbuf.ppo@7252ae4f.ps", "attr4", "cb3", "// GXFlver_ColDifSpcBumpDOL_Snow_Gbuf.ppo (7252ae4f)", 5, 0, "8f7525ca5bfcb758"},
    {"GXFlver_ColDifSpcBumpDOL_Snow_Gbuf2.ppo@460d9b81.ps", "attr3", "cb2", "// GXFlver_ColDifSpcBumpDOL_Snow_Gbuf2.ppo (460d9b81)", 6, 0, "3ace3fd7a6744d75"},
    {"GXFlver_ColDifSpcBumpDOL_Snow_Gbuf2_[A].ppo@891e0833.ps", "attr3", "cb2", "// GXFlver_ColDifSpcBumpDOL_Snow_Gbuf2_[A].ppo (891e0833)", 6, 0, "a539a0c9a4e002d9"},
    {"GXFlver_ColDifSpcBumpDOL_Snow_Gbuf_[A].ppo@fdc954bc.ps", "attr4", "cb3", "// GXFlver_ColDifSpcBumpDOL_Snow_Gbuf_[A].ppo (fdc954bc)", 5, 0, "af844adfe5a42cc6"},
    {"GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo@8aba0ecd.ps", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo (8aba0ecd)", 3, 0, "adfb22c5e66a0019"},
    {"GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo@8aba0ecd.ps~adfb22c5e66a0019", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo (8aba0ecd)", 3, 1, "adfb22c5e66a0019"},
    {"GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo@8aba0ecd.ps~badc5593aea716ca", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo (8aba0ecd)", 3, 1, "badc5593aea716ca"},
    {"GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo@8aba0ecd.ps~1b0306cb60f647ac", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo (8aba0ecd)", 3, 1, "1b0306cb60f647ac"},
    {"GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo@8aba0ecd.ps~ef1202358c7edf87", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo (8aba0ecd)", 3, 1, "ef1202358c7edf87"},
    {"GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo@8aba0ecd.ps~a42a411603872ea0", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo (8aba0ecd)", 3, 1, "a42a411603872ea0"},
    {"GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo@8aba0ecd.ps~dc6b72c823a1b372", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf.ppo (8aba0ecd)", 3, 1, "dc6b72c823a1b372"},
    {"GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf_[A].ppo@d1243d56.ps", "attr4", "cb2", "// GXFlver_ColDifSpcBumpDirtMaskDOL_Gbuf_[A].ppo (d1243d56)", 3, 0, "045fb68fc6211791"},
    {"GXFlver_ColDifSpcBumpDirtMaskEnvDOL_Gbuf.ppo@50071941.ps", "attr4", "cb4", "// GXFlver_ColDifSpcBumpDirtMaskEnvDOL_Gbuf.ppo (50071941)", 3, 0, "3adbba2faa6f9637"},
    {"GXFlver_ColDifSpcBumpDirtMaskEnvDOL_Gbuf_[A].ppo@ce0c3786.ps", "attr4", "cb2", "// GXFlver_ColDifSpcBumpDirtMaskEnvDOL_Gbuf_[A].ppo (ce0c3786)", 3, 0, "e1ca0c651ae5e6aa"},
    {"GXFlver_ColDifSpcBumpEmiDOLGlow_Gbuf.ppo@5ca6f6b8.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEmiDOLGlow_Gbuf.ppo (5ca6f6b8)", 4, 0, "a6cdb03adc2d3b4c"},
    {"GXFlver_ColDifSpcBumpEmiDOLGlow_Gbuf_[A].ppo@879bbf50.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEmiDOLGlow_Gbuf_[A].ppo (879bbf50)", 4, 0, "8474e315384e1f44"},
    {"GXFlver_ColDifSpcBumpEmiDOL_Gbuf.ppo@b895cd57.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEmiDOL_Gbuf.ppo (b895cd57)", 4, 0, "2b4abd554d639940"},
    {"GXFlver_ColDifSpcBumpEmiDOL_Gbuf_[A].ppo@0e1e22e5.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEmiDOL_Gbuf_[A].ppo (0e1e22e5)", 4, 0, "649d286cf19e621d"},
    {"GXFlver_ColDifSpcBumpEmiEnvDOLGlow_Gbuf.ppo@6bf44241.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEmiEnvDOLGlow_Gbuf.ppo (6bf44241)", 4, 0, "d878dd9dddfe90aa"},
    {"GXFlver_ColDifSpcBumpEmiEnvDOLGlow_Gbuf_[A].ppo@6396b110.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEmiEnvDOLGlow_Gbuf_[A].ppo (6396b110)", 4, 0, "50d82d474aafbc5e"},
    {"GXFlver_ColDifSpcBumpEmiEnvDOL_Gbuf.ppo@db659719.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEmiEnvDOL_Gbuf.ppo (db659719)", 4, 0, "682afeda2259a8e6"},
    {"GXFlver_ColDifSpcBumpEmiEnvDOL_Gbuf_[A].ppo@3ba50ca6.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEmiEnvDOL_Gbuf_[A].ppo (3ba50ca6)", 4, 0, "769a842fca360a42"},
    {"GXFlver_ColDifSpcBumpEmiMulDOLGlow_Gbuf.ppo@1e8684ad.ps", "attr5", "cb1", "// GXFlver_ColDifSpcBumpEmiMulDOLGlow_Gbuf.ppo (1e8684ad)", 4, 0, "74c544115103020e"},
    {"GXFlver_ColDifSpcBumpEmiMulDOLGlow_Gbuf_[A].ppo@2b7dbce4.ps", "attr5", "cb2", "// GXFlver_ColDifSpcBumpEmiMulDOLGlow_Gbuf_[A].ppo (2b7dbce4)", 4, 0, "744f142dc48c36e3"},
    {"GXFlver_ColDifSpcBumpEmiMulDOL_Gbuf.ppo@d580e83b.ps", "attr5", "cb1", "// GXFlver_ColDifSpcBumpEmiMulDOL_Gbuf.ppo (d580e83b)", 4, 0, "f0c7b71fb19c7298"},
    {"GXFlver_ColDifSpcBumpEmiMulDOL_Gbuf_[A].ppo@48b3fd92.ps", "attr5", "cb2", "// GXFlver_ColDifSpcBumpEmiMulDOL_Gbuf_[A].ppo (48b3fd92)", 4, 0, "7f47413d2906bb3a"},
    {"GXFlver_ColDifSpcBumpEmiMulEnvDOLGlow_Gbuf.ppo@f2feabde.ps", "attr5", "cb1", "// GXFlver_ColDifSpcBumpEmiMulEnvDOLGlow_Gbuf.ppo (f2feabde)", 4, 0, "d7803deb0118e54a"},
    {"GXFlver_ColDifSpcBumpEmiMulEnvDOLGlow_Gbuf_[A].ppo@e0f8ffb0.ps", "attr5", "cb2", "// GXFlver_ColDifSpcBumpEmiMulEnvDOLGlow_Gbuf_[A].ppo (e0f8ffb0)", 4, 0, "53c31e97d21d4e5c"},
    {"GXFlver_ColDifSpcBumpEmiMulEnvDOL_Gbuf.ppo@43df8173.ps", "attr5", "cb1", "// GXFlver_ColDifSpcBumpEmiMulEnvDOL_Gbuf.ppo (43df8173)", 4, 0, "6dcb6fd50d9b3e63"},
    {"GXFlver_ColDifSpcBumpEmiMulEnvDOL_Gbuf_[A].ppo@8559099e.ps", "attr5", "cb2", "// GXFlver_ColDifSpcBumpEmiMulEnvDOL_Gbuf_[A].ppo (8559099e)", 4, 0, "885268e9067e7ba1"},
    {"GXFlver_ColDifSpcBumpEmiMulMaskDOLGlow_Gbuf.ppo@0836b01b.ps", "attr6", "cb4", "// GXFlver_ColDifSpcBumpEmiMulMaskDOLGlow_Gbuf.ppo (0836b01b)", 4, 0, "4d592ab3ba3ab9a6"},
    {"GXFlver_ColDifSpcBumpEmiMulMaskDOLGlow_Gbuf_[A].ppo@520ce3b6.ps", "attr6", "cb2", "// GXFlver_ColDifSpcBumpEmiMulMaskDOLGlow_Gbuf_[A].ppo (520ce3b6)", 4, 0, "f55403272fedecbc"},
    {"GXFlver_ColDifSpcBumpEmiMulMaskDOL_Gbuf.ppo@07e58ebb.ps", "attr6", "cb4", "// GXFlver_ColDifSpcBumpEmiMulMaskDOL_Gbuf.ppo (07e58ebb)", 4, 0, "1362ec526d3d0157"},
    {"GXFlver_ColDifSpcBumpEmiMulMaskDOL_Gbuf_[A].ppo@cf2b4eba.ps", "attr6", "cb2", "// GXFlver_ColDifSpcBumpEmiMulMaskDOL_Gbuf_[A].ppo (cf2b4eba)", 4, 0, "242209afce5ba924"},
    {"GXFlver_ColDifSpcBumpEmiMulMaskEnvDOLGlow_Gbuf.ppo@aa601a86.ps", "attr6", "cb4", "// GXFlver_ColDifSpcBumpEmiMulMaskEnvDOLGlow_Gbuf.ppo (aa601a86)", 4, 0, "3d23c22677fdcc20"},
    {"GXFlver_ColDifSpcBumpEmiMulMaskEnvDOLGlow_Gbuf_[A].ppo@9ba8e2da.ps", "attr6", "cb2", "// GXFlver_ColDifSpcBumpEmiMulMaskEnvDOLGlow_Gbuf_[A].ppo (9ba8e2da)", 4, 0, "359ee7b1573ea097"},
    {"GXFlver_ColDifSpcBumpEmiMulMaskEnvDOL_Gbuf.ppo@e009d313.ps", "attr6", "cb4", "// GXFlver_ColDifSpcBumpEmiMulMaskEnvDOL_Gbuf.ppo (e009d313)", 4, 0, "f51ae82877a2cc2f"},
    {"GXFlver_ColDifSpcBumpEmiMulMaskEnvDOL_Gbuf_[A].ppo@4510b8ec.ps", "attr6", "cb2", "// GXFlver_ColDifSpcBumpEmiMulMaskEnvDOL_Gbuf_[A].ppo (4510b8ec)", 4, 0, "3e0918bed2e6d00e"},
    {"GXFlver_ColDifSpcBumpEnvDOL_Burn_Gbuf.ppo@10ee741a.ps", "attr4", "cb4", "// GXFlver_ColDifSpcBumpEnvDOL_Burn_Gbuf.ppo (10ee741a)", 7, 0, "3f5ea5f70a402e0e"},
    {"GXFlver_ColDifSpcBumpEnvDOL_Burn_Gbuf_[A].ppo@dc1abd4b.ps", "attr4", "cb4", "// GXFlver_ColDifSpcBumpEnvDOL_Burn_Gbuf_[A].ppo (dc1abd4b)", 7, 0, "c45eafcd66d40fb6"},
    {"GXFlver_ColDifSpcBumpEnvDOL_DeepSnow_Gbuf.ppo@d879ad9d.ps", "attr4", "cb3", "// GXFlver_ColDifSpcBumpEnvDOL_DeepSnow_Gbuf.ppo (d879ad9d)", 5, 0, "c83d0923c7b4d6d4"},
    {"GXFlver_ColDifSpcBumpEnvDOL_DeepSnow_Gbuf_[A].ppo@7b4396f0.ps", "attr4", "cb3", "// GXFlver_ColDifSpcBumpEnvDOL_DeepSnow_Gbuf_[A].ppo (7b4396f0)", 5, 0, "c5e00322de69bd37"},
    {"GXFlver_ColDifSpcBumpEnvDOL_Gbuf.ppo@ca7226ec.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEnvDOL_Gbuf.ppo (ca7226ec)", 0, 0, "d7f62e22a2ca5d05"},
    {"GXFlver_ColDifSpcBumpEnvDOL_Gbuf_[A].ppo@84458196.ps", "attr4", "cb1", "// GXFlver_ColDifSpcBumpEnvDOL_Gbuf_[A].ppo (84458196)", 0, 0, "1f4465bdc1dab7e8"},
    {"GXFlver_ColDifSpcBumpEnvDOL_Snow_Gbuf.ppo@88adafba.ps", "attr4", "cb3", "// GXFlver_ColDifSpcBumpEnvDOL_Snow_Gbuf.ppo (88adafba)", 5, 0, "a915e66ab1734a56"},
    {"GXFlver_ColDifSpcBumpEnvDOL_Snow_Gbuf2.ppo@20f23dc2.ps", "attr3", "cb1", "// GXFlver_ColDifSpcBumpEnvDOL_Snow_Gbuf2.ppo (20f23dc2)", 6, 0, "13f9237529c01a2d"},
    {"GXFlver_ColDifSpcBumpEnvDOL_Snow_Gbuf2_[A].ppo@0ebd3526.ps", "attr3", "cb2", "// GXFlver_ColDifSpcBumpEnvDOL_Snow_Gbuf2_[A].ppo (0ebd3526)", 6, 0, "5405f3f69387ea43"},
    {"GXFlver_ColDifSpcBumpEnvDOL_Snow_Gbuf_[A].ppo@6d9c1ec9.ps", "attr4", "cb3", "// GXFlver_ColDifSpcBumpEnvDOL_Snow_Gbuf_[A].ppo (6d9c1ec9)", 5, 0, "eca692e2ead627c1"},
    {"GXFlver_ColDifSpcBumpMulDOL_Gbuf.ppo@6b45aeff.ps", "attr5", "cb1", "// GXFlver_ColDifSpcBumpMulDOL_Gbuf.ppo (6b45aeff)", 1, 0, "73e1ffaa6b66e6d9"},
    {"GXFlver_ColDifSpcBumpMulDOL_Gbuf_[A].ppo@8f860ac6.ps", "attr5", "cb2", "// GXFlver_ColDifSpcBumpMulDOL_Gbuf_[A].ppo (8f860ac6)", 1, 0, "04c1b91f37c93fc7"},
    {"GXFlver_ColDifSpcBumpMulDOL_Snow_Gbuf.ppo@034d505e.ps", "attr5", "cb3", "// GXFlver_ColDifSpcBumpMulDOL_Snow_Gbuf.ppo (034d505e)", 5, 0, "6437909bbfce8202"},
    {"GXFlver_ColDifSpcBumpMulDOL_Snow_Gbuf2.ppo@bb934409.ps", "attr3", "cb2", "// GXFlver_ColDifSpcBumpMulDOL_Snow_Gbuf2.ppo (bb934409)", 6, 0, "97ae7215bdb62457"},
    {"GXFlver_ColDifSpcBumpMulDOL_Snow_Gbuf2_[A].ppo@23ba1403.ps", "attr3", "cb2", "// GXFlver_ColDifSpcBumpMulDOL_Snow_Gbuf2_[A].ppo (23ba1403)", 6, 0, "0c4ca07768e7a79e"},
    {"GXFlver_ColDifSpcBumpMulDOL_Snow_Gbuf_[A].ppo@a04f8586.ps", "attr5", "cb3", "// GXFlver_ColDifSpcBumpMulDOL_Snow_Gbuf_[A].ppo (a04f8586)", 5, 0, "13591bb24bc6da51"},
    {"GXFlver_ColDifSpcBumpMulEnvDOL_Gbuf.ppo@8ec8cf38.ps", "attr5", "cb1", "// GXFlver_ColDifSpcBumpMulEnvDOL_Gbuf.ppo (8ec8cf38)", 1, 0, "602f643b666072ed"},
    {"GXFlver_ColDifSpcBumpMulEnvDOL_Gbuf_[A].ppo@8eeb1889.ps", "attr5", "cb2", "// GXFlver_ColDifSpcBumpMulEnvDOL_Gbuf_[A].ppo (8eeb1889)", 1, 0, "647ce3f65afe23a8"},
    {"GXFlver_ColDifSpcBumpMulEnvDOL_Snow_Gbuf.ppo@5ba0882f.ps", "attr5", "cb3", "// GXFlver_ColDifSpcBumpMulEnvDOL_Snow_Gbuf.ppo (5ba0882f)", 5, 0, "c35b05f043a7db83"},
    {"GXFlver_ColDifSpcBumpMulEnvDOL_Snow_Gbuf2.ppo@2e63b84e.ps", "attr3", "cb1", "// GXFlver_ColDifSpcBumpMulEnvDOL_Snow_Gbuf2.ppo (2e63b84e)", 6, 0, "a016f4fcebf42686"},
    {"GXFlver_ColDifSpcBumpMulEnvDOL_Snow_Gbuf2_[A].ppo@7d4a4c29.ps", "attr3", "cb2", "// GXFlver_ColDifSpcBumpMulEnvDOL_Snow_Gbuf2_[A].ppo (7d4a4c29)", 6, 0, "ecb6470e7ce109d9"},
    {"GXFlver_ColDifSpcBumpMulEnvDOL_Snow_Gbuf_[A].ppo@36be4409.ps", "attr5", "cb3", "// GXFlver_ColDifSpcBumpMulEnvDOL_Snow_Gbuf_[A].ppo (36be4409)", 5, 0, "a01059e4db3995a4"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo@dbb222eb.ps", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo (dbb222eb)", 2, 0, "bc2b34db0fa0826f"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo@dbb222eb.ps~bc2b34db0fa0826f", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo (dbb222eb)", 2, 1, "bc2b34db0fa0826f"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo@dbb222eb.ps~427bc81837ff2d38", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo (dbb222eb)", 2, 1, "427bc81837ff2d38"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo@dbb222eb.ps~77a67c7b0d8ef23d", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo (dbb222eb)", 2, 1, "77a67c7b0d8ef23d"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo@dbb222eb.ps~d2025ae35cafbbf3", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo (dbb222eb)", 2, 1, "d2025ae35cafbbf3"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo@dbb222eb.ps~fd05058302daf770", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo (dbb222eb)", 2, 1, "fd05058302daf770"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo@dbb222eb.ps~a76d8bd913ec179e", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf.ppo (dbb222eb)", 2, 1, "a76d8bd913ec179e"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf_[A].ppo@70590eb4.ps", "attr6", "cb2", "// GXFlver_ColDifSpcBumpMulMaskDOL_Gbuf_[A].ppo (70590eb4)", 2, 0, "a8f8cb5592cf7332"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Snow_Gbuf.ppo@5a3d7025.ps", "attr6", "cb3", "// GXFlver_ColDifSpcBumpMulMaskDOL_Snow_Gbuf.ppo (5a3d7025)", 5, 0, "979ab7d4828f22b5"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Snow_Gbuf2.ppo@6981b505.ps", "attr4", "cb2", "// GXFlver_ColDifSpcBumpMulMaskDOL_Snow_Gbuf2.ppo (6981b505)", 6, 0, "164d4cfd77a610b8"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Snow_Gbuf2_[A].ppo@38aa2913.ps", "attr4", "cb2", "// GXFlver_ColDifSpcBumpMulMaskDOL_Snow_Gbuf2_[A].ppo (38aa2913)", 6, 0, "b9e5c303aa8ba727"},
    {"GXFlver_ColDifSpcBumpMulMaskDOL_Snow_Gbuf_[A].ppo@9e56839f.ps", "attr6", "cb3", "// GXFlver_ColDifSpcBumpMulMaskDOL_Snow_Gbuf_[A].ppo (9e56839f)", 5, 0, "24f34b1b47ed2f0d"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 0, "feb3d17808af0723"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~2a87d84e95381d9e", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "2a87d84e95381d9e"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~c867a8d6aa12d4d4", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "c867a8d6aa12d4d4"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~2e2a16983c0a7b2f", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "2e2a16983c0a7b2f"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~b28e260a8722f4b8", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "b28e260a8722f4b8"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~2def49177446a969", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "2def49177446a969"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~5d2d9ce258f7d772", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "5d2d9ce258f7d772"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~feb3d17808af0723", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "feb3d17808af0723"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~57859c5bd8e03193", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "57859c5bd8e03193"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo@e54449c7.ps~c77c38c29a51560f", "attr6", "cb4", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf.ppo (e54449c7)", 2, 1, "c77c38c29a51560f"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf_[A].ppo@88996cb3.ps", "attr6", "cb2", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Gbuf_[A].ppo (88996cb3)", 2, 0, "782bee0507dde492"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Snow_Gbuf.ppo@806cb150.ps", "attr6", "cb3", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Snow_Gbuf.ppo (806cb150)", 5, 0, "a1e67b2ab9c18e10"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Snow_Gbuf2.ppo@2e0f9a28.ps", "attr4", "cb2", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Snow_Gbuf2.ppo (2e0f9a28)", 6, 0, "1a42cc280bccbd43"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Snow_Gbuf2_[A].ppo@bd9f1566.ps", "attr4", "cb2", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Snow_Gbuf2_[A].ppo (bd9f1566)", 6, 0, "539a0553ee136295"},
    {"GXFlver_ColDifSpcBumpMulMaskEnvDOL_Snow_Gbuf_[A].ppo@379756fb.ps", "attr6", "cb3", "// GXFlver_ColDifSpcBumpMulMaskEnvDOL_Snow_Gbuf_[A].ppo (379756fb)", 5, 0, "27141ab49cf51106"},
    {"GXFlver_ColDifSpcPomDOL_Gbuf.ppo@053bbf3b.ps", "attr4", "cb2", "// GXFlver_ColDifSpcPomDOL_Gbuf.ppo (053bbf3b)", 8, 0, "b7b1e1b509961431"},
    {"GXFlver_ColDifSpcPomDOL_Gbuf.ppo@053bbf3b.ps~16135a1d1d44b5cd", "attr4", "cb2", "// GXFlver_ColDifSpcPomDOL_Gbuf.ppo (053bbf3b)", 8, 1, "16135a1d1d44b5cd"},
    {"GXFlver_ColDifSpcPomDOL_Gbuf.ppo@053bbf3b.ps~92281976c9b605cd", "attr4", "cb2", "// GXFlver_ColDifSpcPomDOL_Gbuf.ppo (053bbf3b)", 8, 1, "92281976c9b605cd"},
    {"GXFlver_ColDifSpcPomDOL_Gbuf.ppo@053bbf3b.ps~540c0fcf5911c927", "attr4", "cb2", "// GXFlver_ColDifSpcPomDOL_Gbuf.ppo (053bbf3b)", 8, 1, "540c0fcf5911c927"},
    {"GXFlver_ColDifSpcPomDOL_Gbuf.ppo@053bbf3b.ps~b7b1e1b509961431", "attr4", "cb2", "// GXFlver_ColDifSpcPomDOL_Gbuf.ppo (053bbf3b)", 8, 1, "b7b1e1b509961431"},
    {"GXFlver_ColDifSpcPomDOL_Gbuf.ppo@053bbf3b.ps~55e8e631ad6a359f", "attr4", "cb2", "// GXFlver_ColDifSpcPomDOL_Gbuf.ppo (053bbf3b)", 8, 1, "55e8e631ad6a359f"},
    {"GXFlver_ColDifSpcPomDOL_Gbuf.ppo@053bbf3b.ps~1373fa99fb439f03", "attr4", "cb2", "// GXFlver_ColDifSpcPomDOL_Gbuf.ppo (053bbf3b)", 8, 1, "1373fa99fb439f03"},
    {"GXFlver_ColDifSpcPomDOL_Gbuf_[A].ppo@01d570b2.ps", "attr4", "cb2", "// GXFlver_ColDifSpcPomDOL_Gbuf_[A].ppo (01d570b2)", 8, 0, "da5a828db354725c"},
    {"GXFlver_ColDifSpcPomEnvDOL_Gbuf.ppo@bf4e1684.ps", "attr4", "cb2", "// GXFlver_ColDifSpcPomEnvDOL_Gbuf.ppo (bf4e1684)", 8, 0, "af5688932ca9f975"},
    {"GXFlver_ColDifSpcPomEnvDOL_Gbuf_[A].ppo@f6250d60.ps", "attr4", "cb2", "// GXFlver_ColDifSpcPomEnvDOL_Gbuf_[A].ppo (f6250d60)", 8, 0, "6f1d7ee18e3bc25a"},
    {"GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo@08ccd4c7.ps", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo (08ccd4c7)", 8, 0, "bcdfa1c7790010ff"},
    {"GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo@08ccd4c7.ps~bcdfa1c7790010ff", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo (08ccd4c7)", 8, 1, "bcdfa1c7790010ff"},
    {"GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo@08ccd4c7.ps~5d548ca307cc4040", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo (08ccd4c7)", 8, 1, "5d548ca307cc4040"},
    {"GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo@08ccd4c7.ps~61d76a134b023102", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo (08ccd4c7)", 8, 1, "61d76a134b023102"},
    {"GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo@08ccd4c7.ps~d3dabe30b7269519", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo (08ccd4c7)", 8, 1, "d3dabe30b7269519"},
    {"GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo@08ccd4c7.ps~eb49b39db7c98348", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo (08ccd4c7)", 8, 1, "eb49b39db7c98348"},
    {"GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo@08ccd4c7.ps~eed8f5db2488ac78", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskDOL_Gbuf.ppo (08ccd4c7)", 8, 1, "eed8f5db2488ac78"},
    {"GXFlver_ColDifSpcPomMulMaskDOL_Gbuf_[A].ppo@e7088569.ps", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskDOL_Gbuf_[A].ppo (e7088569)", 8, 0, "4d14a2f6b7bfe41e"},
    {"GXFlver_ColDifSpcPomMulMaskEnvDOL_Gbuf.ppo@8a4ae47d.ps", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskEnvDOL_Gbuf.ppo (8a4ae47d)", 8, 0, "2673b97391838d54"},
    {"GXFlver_ColDifSpcPomMulMaskEnvDOL_Gbuf_[A].ppo@bf838991.ps", "attr6", "cb3", "// GXFlver_ColDifSpcPomMulMaskEnvDOL_Gbuf_[A].ppo (bf838991)", 8, 0, "c0f8d2b8366a7d0b"},
};
