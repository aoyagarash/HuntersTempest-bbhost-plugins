typedef struct UiPageInfo { const char *key;const wchar_t *label;const char *help; } UiPageInfo; /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
static const UiPageInfo UI_PAGES[] = {
    {"ground_wet",L"Ground wet","Hunter's Tempest: wet ground."}, /* 2.0.0 text */
    {"puddles_film",L"Puddles & film","Puddles and the wet film."},
    {"fine_tuning",L"Fine tuning","Finer settings and checks."},
    {"status",L"Ground status","What the plugin sees now."}, /* r4b: bbhost fix6's label (the key stays "status") */
    {"enemy_wet",L"Enemy wet","Hunter's Tempest: wet enemies and objects."}, /* 2.0.0 text */
    {"status",L"Enemy status","What the plugin sees now."}, /* r4b: bbhost fix6's label */
};
static const UiPageInfo UI_STATUS[] = {
    {"state",L"Rain here","Rain, film W, puddles P."},
    {"area",L"Area / wetness","Area slot and Wetness."},
    {"signal",L"Signal","What says it rains."},
    {"puddle",L"Puddles","Look, T, pool, dark."},
    {"walls",L"Walls","Walls row, wall W."},
    {"pool",L"Film / pool","Film dark, gloss, sheen."},
    {"extra",L"Sheen / rip / down","Area, ripples, down faces"},
    {"slope",L"Slope","Puddle slope, its normal."},
    {"warp",L"Warp reset","A warp: all maps dry."},
    {"rain",L"Rain switch","HT flag 70009960."},
    {"keys",L"Keys","The six keys."},
    {"prep",L"Wet look","Shaders ready / all."},
    {"rain",L"Rain here","HT rain and the area W."},
    {"area",L"Area / timing","Area slot and timing."},
    {"boxes",L"Boxes","HT boxes sent / in range."},
    {"player",L"Player","In an HT box? (dry there)"},
    {"shaders",L"Overrides","Taken / refused shaders."},
    /* 2.0.0: the build tags ("B: ", "e009: " .. "e016: ") are gone from the help texts; the same words as the bbhost 2.0.0
     * enemy plugin (the plugins' src/enemy/ht_enemy_wet_debug.c status_init) */
    {"player_b",L"Player images","The player's paint images."},
    {"meters",L"Map meters","Wetness across map seams."},
    {"indoor",L"Indoor boxes","The ground's indoor boxes, up to 64."},
    {"warp",L"Warp reset","A warp: all maps dry."},
    {"dry",L"Dry enemies","Enemies in dry_enemies.txt."},
    {"shelter",L"Shelter map","The ground's shelter files."},
    {"tint",L"Tint colours","View Tint: dry white, wet cyan."},
};
