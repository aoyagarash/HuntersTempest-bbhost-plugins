#pragma once /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
/* The version used by the window, startup log, pipeline-cache ID and PE resource. */
#define HT20_MAJOR 2
#define HT20_MINOR 0
#define HT20_PATCH 0
#define HT20_DEVELOPMENT_NAME "w017L"
#define HT20_STRING1(v) #v
#define HT20_STRING(v) HT20_STRING1(v)
#define HT20_SEMVER HT20_STRING(HT20_MAJOR) "." HT20_STRING(HT20_MINOR) "." HT20_STRING(HT20_PATCH)
#ifdef HT20_RELEASE
#define HT20_PORT_LABEL HT20_SEMVER
#else
#define HT20_PORT_LABEL HT20_DEVELOPMENT_NAME
#endif
#ifdef HTWET_H1_DEBUG
#define HT20_VERSION_DISPLAY HT20_PORT_LABEL " debug"
#else
#define HT20_VERSION_DISPLAY HT20_PORT_LABEL
#endif
