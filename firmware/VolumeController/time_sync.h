#pragma once

#include <Arduino.h>
#include <time.h>

void timeSyncBegin();
void timeSyncTick();
void timeSyncNow(struct tm *out);
void timeSyncAdjust(int32_t deltaSec);
bool timeSyncFromNetwork();
bool timeSyncConsumeHostUpdate();
bool timeSyncApplyHostLine(const char *line);
