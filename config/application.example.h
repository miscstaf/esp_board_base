#pragma once

// Device-provisioned Wi-Fi takes priority. Empty defaults permit offline startup.
// Optional: copy to application.local.h and build bringup_es3c28p_defaults.
// Only that explicit opt-in embeds local secrets in firmware/build artifacts.
namespace app_config {
constexpr char kWifiSsid[] = "";
constexpr char kWifiPassword[] = "";
// Optional LAN demo, e.g. http://192.0.2.1:8080/api/state (replace with your host).
constexpr char kBackendUrl[] = "";
}
