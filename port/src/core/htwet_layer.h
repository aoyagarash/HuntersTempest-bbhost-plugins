/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_layer.h - shared declarations of the HT wet core (w003: w002 watch + floor SPIR-V patch + data buffer + worker). */
#pragma once
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <stdint.h>
#include <vulkan/vulkan.h>

#define HTWET_LAYER_NAME "VK_LAYER_HT_wet_watch"
#include "ht20_version.h"
#define HTWET_VERSION HT20_VERSION_DISPLAY

typedef struct HtCfg {
    int enabled;          /* 0: pure pass-through, no log */
    int layer_log;        /* 0: no log file */
    int log_cap_mb;       /* log size cap */
    int summary_sec;      /* summary line interval */
    int read_memory;      /* 0 (default): never read game memory */
    int read_interval_ms; /* game watcher interval */
    int log_watched_modules;
    int patch;            /* w003: 1 = patch the floor PS (decided at start); live 0 = data off (the game's own pixels) */
    int log_level;        /* w003: 0 errors and refusals only, 1 + one status line per second, 2 + every patched module */
    int ini_found;
    wchar_t dll_dir[1024];
} HtCfg;
extern HtCfg g_cfg;

/* stats (htwet_stats.c) */
void st_init(void);
void st_module_created(uint64_t devkey, VkShaderModule mod, const VkShaderModuleCreateInfo* ci, VkResult r, int on_device_thread);
void st_module_destroyed(uint64_t devkey, VkShaderModule mod);
void st_object_named(uint64_t devkey, const VkDebugUtilsObjectNameInfoEXT* info);
void st_pipelines(uint64_t devkey, uint32_t count, const VkGraphicsPipelineCreateInfo* cis, const VkPipeline* out, VkResult r);
void st_summary_line(void);
void st_final(const char* reason, int exiting);
void st_error(const char* what);

/* game reader (htwet_game.c), worker thread only */
enum { GAME_NO_EXPORT = 0, GAME_NO_BASE = 1, GAME_BAD_SIG = 2, GAME_OK = 3 };
typedef struct HtGameRead {
    int state;          /* GAME_* */
    uint64_t base;
    int flags_ok;       /* the event-flag manager checks (1000 / 125) passed */
    int have_player, have_block, have_region, have_pos;
    uint32_t block;
    int32_t region;
    float pos[3];
    uint32_t reads, failed;
    uint64_t chr;       /* w004b: [WorldChrMan + 0x60] (the player instance) as this reader used it, 0 none */
    uint64_t wcm;       /* w004b: WorldChrMan */
} HtGameRead;
void game_read(HtGameRead* g);
int game_flag(uint32_t id, int* value, void* user); /* HtGwFlagFn */
void game_counters(uint32_t* reads, uint32_t* failed);
/* w004b: the 10 ms position read: 12 bytes at the transform game_read validated last (re-validated every 100 ms by game_read);
 * 1 = pos set (finite), 0 = no validated transform / the read failed (ReadProcessMemory: no fault) */
int game_pos_fast(float pos[3]);
/* w004b: a bounded read-only ReadProcessMemory read (the same rules as game_read's: address window, size <= 4096); 1 = ok */
int game_read_mem(uint64_t addr, void* out, size_t n);
uint64_t game_base(void);   /* the eboot base of the last game_read whose signature matched, else 0 */
void game_set_fixed_base(uint64_t base); /* HTL-1: Lantern: 0x800000000 instead of the export (0 = the export) */
/* w015L HTR-OFF (RainOffSetting 11-26): the HT rain switch. The DLL writes ONLY the HT-reserved flags 70009960..70009991
 * (bytes 120..123 of block 70009): F_OFF 70009960 (1 = every HT rain event acts as if item 198612 were absent) and the
 * heartbeat H 70009968 (HT's watchdog 19326513 clears F_OFF when H stays 0 for 3 s). Worker thread only. */
#define HT_RSV_FLAG_LO 70009960u
#define HT_RSV_FLAG_HI 70009991u
#define HT_FLAG_F_OFF 70009960u
#define HT_FLAG_HB 70009968u
enum { GFS_SAME = 0, GFS_WRITTEN = 1, GFS_RANGE = -1, GFS_NOGAME = -2, GFS_NOBLOCK = -3, GFS_UNREADABLE = -4, GFS_PAGE = -5,
       GFS_WRITE = -6, GFS_VERIFY = -7 };
/* the switch's own read of one flag (its reads are counted apart: the [wet] line's reads / failed stay w014L's); 0 read, 1 block missing, 2 unreadable */
int game_flag_sw(uint32_t id, int* value);
/* sets one reserved flag to v (0/1): GFS_SAME (already v, nothing written), GFS_WRITTEN (1 byte written with WriteProcessMemory after
 * VirtualQuery = committed PAGE_READWRITE / PAGE_EXECUTE_READWRITE, read back and checked), else a GFS_* refusal (nothing written) */
int game_flag_set_reserved(uint32_t id, int v);
/* the address / mask of the last game_flag_set_reserved (test and log aid), 0 none */
void game_flag_last_addr(uint64_t* addr, unsigned* mask);
void game_sw_counters(uint32_t* reads, uint32_t* failed, uint32_t* writes);
