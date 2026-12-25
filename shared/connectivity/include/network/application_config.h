#pragma once

#if APP_BACKEND_TEST || APP_WIFI_DEFAULTS
#ifdef APP_CONFIG_HEADER
#include APP_CONFIG_HEADER
#else
// Keep the normal include literal: PlatformIO/SCons must track edits to this
// local header so changing defaults rebuilds the application.
#if APP_EMBED_LOCAL_DEFAULTS && __has_include("application.local.h")
#include "application.local.h"
#else
#include "application.example.h"
#endif
#endif
static_assert(sizeof(app_config::kWifiSsid) <= 33,
              "Set a 1-32 byte default SSID in config/application.local.h");
static_assert(sizeof(app_config::kWifiPassword) == 1 ||
              (sizeof(app_config::kWifiPassword) >= 9 && sizeof(app_config::kWifiPassword) <= 65),
              "Set a default Wi-Fi password (8-63 bytes or 64 hex), or empty for open Wi-Fi");
#endif
