#pragma once

bool ScriptInit();
void ScriptShutdown();
void ScriptOnTick(long tick);
int  ScriptReload();
void ScriptOnMapLoad(const char* map);

int ScriptCount();
const char* ScriptName(int index);
bool ScriptEnabled(int index);
void ScriptSetEnabled(int index, bool enabled);
