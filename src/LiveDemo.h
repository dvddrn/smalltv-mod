#pragma once
#include <ArduinoJson.h>
bool liveActive();
void liveSetGame(const char* game, bool restart);
void liveSetEnabled(bool enabled);
void liveSetPosition(int x, int y);
void liveSetText(const char* text);
void liveRender();
void liveService();
void liveResetStats();
void liveStats(JsonObject out);

void liveInvalidate();
void liveShowIdle(const char* ip);

void livePlatformInput(int move, uint32_t jumpSequence);
