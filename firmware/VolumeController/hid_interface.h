// Tiny C ABI so USB TinyUSB headers and BLE Keyboard KEY_* macros
// never share a translation unit (they collide).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void usbHidBegin(void);
int  usbHidReady(void);
void usbHidVolumeSteps(int dir, int steps);
void usbHidMute(void);
void usbHidPlayPause(void);
void usbHidTick(void);

void bleHidBegin(void);
int  bleHidReady(void);
int  bleHidStarted(void);
void bleHidVolumeSteps(int dir, int steps);
void bleHidMute(void);
void bleHidPlayPause(void);

void bleHidSetEnabled(int on);
int  bleHidEnabled(void);
void bleHidStartAdvertising(void);
void bleHidStopAdvertising(void);
void bleHidDisconnect(void);
int  bleHidAdvertising(void);
int  bleHidPeerAddress(char *out, int outLen);
int  bleHidPeerName(char *out, int outLen);
int  bleHidUiState(void);   /* 0=off 1=disconnected 2=advertising 3=connected 4=connecting */
void bleHidTick(void);

#ifdef __cplusplus
}
#endif
