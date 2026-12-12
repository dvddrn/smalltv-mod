#pragma once
#include <ArduinoJson.h>
bool liveActive();
void liveSetEnabled(bool enabled);
void liveSetPosition(int x, int y);
void liveSetText(const char* text);
void liveRender();
void liveService();
void liveResetStats();
void liveStats(JsonObject out);
