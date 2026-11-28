#pragma once
// Copy this file to include/secrets.h and fill in the real values.
// include/secrets.h is gitignored: the token must never reach the repository.

// Public URL of the frame service (Cloudflare Tunnel).
#define IMMICH_FRAME_URL      "https://e-ink.vaoi.cloud"

// LAN URL, used only after the public URL failed. Empty string disables the fallback.
#define IMMICH_FRAME_LAN_URL  "http://192.168.21.72:3571"

// Value sent as the X-Auth-Token header. /health needs no token; /next.bin does.
#define IMMICH_FRAME_TOKEN    "put-the-token-here"
