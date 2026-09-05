#pragma once

#include <Arduino.h>

enum ConnMode : uint8_t {
  CONN_NONE = 0,
  CONN_USB,
  CONN_BLE,
};

// On-device session level only. A HID media key cannot read the
// computer's volume, and this product does not run host software.
struct VolumeState {
  int8_t percent;
  bool muted;
  int8_t lastDelta;
};

void volumeInit();
VolumeState volumeGet();
ConnMode volumeActiveConn();
const char *volumeConnLabel(ConnMode mode);
bool volumeTransportReady();

bool volumeApplySwipe(int8_t dir, uint8_t steps);
bool volumeToggleMute();
bool volumePlayPause();
void volumePollConnections();
