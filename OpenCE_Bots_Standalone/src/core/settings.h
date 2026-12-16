#pragma once

void  ObSettingsInit();
int   ObSettingGetInt(const char* key, int fallback);
void  ObSettingSetInt(const char* key, int value);
const char* ObSettingPath();
