#include "settings.h"
#include "log.h"

#include <windows.h>
#include <stdio.h>

static char g_path[MAX_PATH] = {0};

const char* ObSettingPath() { return g_path; }

void ObSettingsInit()
{
	char exe[MAX_PATH] = {0};
	GetModuleFileNameA(GetModuleHandleA(nullptr), exe, MAX_PATH);

	char* slash = strrchr(exe, '\\');
	if(slash)
		slash[1] = 0;
	else
		exe[0] = 0;

	_snprintf_s(g_path, sizeof(g_path), _TRUNCATE, "%sopence_bots.ini", exe);
	ObLog("settings: %s", g_path);
}

int ObSettingGetInt(const char* key, int fallback)
{
	return static_cast<int>(GetPrivateProfileIntA("OpenCE.Bots", key, fallback, g_path));
}

void ObSettingSetInt(const char* key, int value)
{
	char buffer[32];
	_snprintf_s(buffer, sizeof(buffer), _TRUNCATE, "%d", value);
	WritePrivateProfileStringA("OpenCE.Bots", key, buffer, g_path);
}
