#pragma once
#include <Arduino.h>
#include "configure.h"

#if IMMICH_FRAME_ENABLED

// One new photo per hour. Raise the value to refresh the panel less often.
#ifndef IMMICH_FRAME_INTERVAL_MIN
#define IMMICH_FRAME_INTERVAL_MIN 60
#endif

// After a failed fetch, wait this long before trying again, so an unreachable
// service is not retried on every one-minute dashboard wake.
#ifndef IMMICH_FRAME_RETRY_MIN
#define IMMICH_FRAME_RETRY_MIN 10
#endif

// True when the next photo is due. Needs a valid clock (NTP or the RTC kept in deep sleep).
bool immichFrameDue();

// Requires Wi-Fi and an NTP-synced clock. On failure the panel is untouched.
bool immichShowNextFrame(bool photoOnScreen);

#endif
