// =============================================================
//  Volume-controller constants — tune thumb feel here.
// =============================================================
#pragma once

#include "pin_config.h"

// Serial debug. Set to 0 to silence logs in a release build.
#ifndef VC_DEBUG
#define VC_DEBUG 1
#endif

#define VC_SERIAL_BAUD          115200

// On-device session meter (starts mid-scale). Not the computer's volume.
#define LOCAL_VOLUME_DEFAULT    50
#define LOCAL_VOLUME_MIN        0
#define LOCAL_VOLUME_MAX        100
#define LOCAL_VOLUME_STEP_PCT   5

// Gesture — sized for a large thumb on a 368 px-wide panel.
// A tap or twitch is ignored. A diagonal ↗ / ↘ still counts if
// horizontal travel is dominant (see THUMB_HORIZONTAL_RATIO).
#define MIN_SWIPE_DISTANCE      40    // px; below this = tap / noise
#define MEDIUM_SWIPE_DISTANCE   110
#define LONG_SWIPE_DISTANCE     200
#define MAX_VOLUME_STEPS        5
#define SHORT_SWIPE_STEPS       1
#define MEDIUM_SWIPE_STEPS      3
#define LONG_SWIPE_STEPS        5

// |deltaX| must be at least this fraction of |deltaY|.
// 0.85 lets a sloppy thumb swipe count; 1.0 would require a
// perfectly dominant horizontal (stricter than we want).
#define THUMB_HORIZONTAL_RATIO  0.85f

#define GESTURE_COOLDOWN_MS     70
#define LONG_PRESS_MS           800
#define LONG_PRESS_SLOP_PX      28    // movement still allowed while holding
#define TAP_MAX_MS              350
#define DOUBLE_TAP_MS           420
#define TAP_SLOP_PX             36

#define TOUCH_POLL_MS           12
#define TOUCH_DEBOUNCE_COUNT    2
#define TOUCH_I2C_HZ            400000
#define FT3168_RESET_SETTLE_MS  400

#define USB_HID_HOLD_MS         6
#define USB_HID_GAP_MS          6
#define BLE_HID_HOLD_MS         40
#define BLE_HID_GAP_MS          30
#define USB_HID_SAFETY_MS       1500
#define CONN_DEBOUNCE_MS        400

#define UI_FEEDBACK_MS          400
#define CONN_POLL_MS            400
#define MEMORY_LOG_MS           60000
#define DISPLAY_BRIGHTNESS      160
#define STANDBY_IDLE_MS         8000
#define SLIDESHOW_INTERVAL_MS   7000

// Optional. If set, the idle clock syncs real time over NTP.
// Leave empty to use compile time plus elapsed seconds.
#define WIFI_SSID               ""
#define WIFI_PASS               ""
#define NTP_OFFSET_SEC          19800   // India IST = UTC+5:30

#define BLE_DEVICE_NAME         "MaTouch Volume Controller"
#define BLE_MANUFACTURER        "MaTouch"
#define BLE_TIME_SERVICE_UUID   "5e1c0001-7a4f-4b2e-9c11-8f6d2a1b0001"
#define BLE_TIME_CHAR_UUID      "5e1c0002-7a4f-4b2e-9c11-8f6d2a1b0001"

// AMOLED layout (rotation 0: origin top-left, +X right, +Y down)
#define CORNER_RADIUS           32
#define SAFE_INSET              12
