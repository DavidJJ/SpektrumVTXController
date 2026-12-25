#pragma once
#include <stddef.h>

// Longest DNS label (RFC 1123), so the longest Bonjour name before ".local"
static constexpr size_t HOSTNAME_MAX_LEN = 63;
// Used when the hotspot name has no letters or digits to build a name from
static constexpr const char* HOSTNAME_DEFAULT = "srxl-vtx-ctrl";

// Turns a hotspot name into the Bonjour/mDNS and DHCP hostname, so the web UI
// is at http://<hostname>.local. Lowercases letters, keeps digits, turns every
// run of anything else into one hyphen, drops hyphens at either end and cuts
// to HOSTNAME_MAX_LEN. "My Quad #2" -> "my-quad-2".
// `out` must hold at least HOSTNAME_MAX_LEN + 1 bytes.
void hostnameFromSsid(const char* ssid, char* out);
