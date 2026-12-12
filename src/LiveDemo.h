#pragma once
#include <ArduinoJson.h>
bool liveActive();
void liveSetDebugUi(bool enabled);
void liveSetSelectiveRedraw(bool enabled);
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
