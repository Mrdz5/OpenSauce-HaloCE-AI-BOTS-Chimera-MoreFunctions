#include "log.h"
#include "settings.h"
#include "campaign.h"
#include "menu.h"
#include "script.h"
#include "../engine/halo_api.h"

#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <atomic>

static HMODULE g_module = nullptr;
static HANDLE  g_campaign_thread = nullptr;
static bool    g_running = false;
static std::atomic<bool> g_started(false);

static DWORD WINAPI CampaignThread(void*)
{
	while(g_running)
	{
		CampaignTick();
		ScriptOnTick(static_cast<long>(GetTickCount64() / 33));
		Sleep(16);
	}
	return 0;
}

static void Start()
{
	/* both dsound.dll and version.dll (or the bootstrap export after
	   DllMain) can reach here: only the first call may install anything */
	if(g_started.exchange(true))
		return;

	char exe[MAX_PATH] = {0};
	GetModuleFileNameA(GetModuleHandleA(nullptr), exe, MAX_PATH);

	char* slash = strrchr(exe, '\\');
	const char* name = slash ? slash + 1 : exe;
	if(_stricmp(name, "haloce.exe") != 0 && _stricmp(name, "haloceded.exe") != 0)
		return;

	char log[MAX_PATH] = {0};
	if(slash)
	{
		slash[1] = 0;
		_snprintf_s(log, sizeof(log), _TRUNCATE, "%sopence_bots_standalone.log", exe);
	}
	else
	{
		strcpy_s(log, "opence_bots_standalone.log");
	}

	ObLogOpen(log);
	{
		char process[MAX_PATH] = {0};
		char* process_name = process;
		if(GetModuleFileNameA(nullptr, process, MAX_PATH) == 0)
			strcpy_s(process, "?");
		else
		{
			char* process_slash = strrchr(process, '\\');
			if(process_slash)
				process_name = process_slash + 1;
		}
		ObLog("bootstrap: start (process '%s', module '%s')", process_name, name);
	}
	ObSettingsInit();

	ObLog("bootstrap: resolving haloce 1.10.0.621 ...");
	const bool ok = HaloResolve("haloce.exe");
	ObLog("bootstrap: resolve done, verified %d (version '%s', players %p, objects %p)",
		ok ? 1 : 0, HaloAPI().version, HaloAPI().players, HaloAPI().object_headers);

	ObLog("bootstrap: campaign init ...");
	CampaignInit();
	ObLog("bootstrap: lua init ...");
	ScriptInit();
	ScriptOnMapLoad("");

	ObLog("bootstrap: starting threads ...");
	g_running = true;
	g_campaign_thread = CreateThread(nullptr, 0, CampaignThread, nullptr, 0, nullptr);
	ObLog("bootstrap: menu init ...");
	MenuInit();

	ObLog("bootstrap: core started (campaign %s)", CampaignIsActive() ? "active" : "not a campaign map");
}

static void Stop()
{
	g_running = false;
	MenuShutdown();
	if(g_campaign_thread)
	{
		WaitForSingleObject(g_campaign_thread, 200);
		CloseHandle(g_campaign_thread);
		g_campaign_thread = nullptr;
	}
	CampaignShutdown();
	ScriptShutdown();
	ObLogClose();
}

static HANDLE g_start_thread = nullptr;

static DWORD WINAPI StartThread(void*)
{
	Start();
	return 0;
}

extern "C" __declspec(dllexport) void opence_bots_bootstrap(HMODULE module)
{
	g_module = module;
	Start();
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
	if(reason == DLL_PROCESS_ATTACH)
	{
		g_module = module;
		DisableThreadLibraryCalls(module);
		/* the engine resolution walks the whole image: never do it in
		   DllMain (the loader lock would freeze the game, and it blocked
		   the main thread when OpenSauce's dinput8.dll was not loaded) */
		g_start_thread = CreateThread(nullptr, 0, StartThread, nullptr, 0, nullptr);
	}
	else if(reason == DLL_PROCESS_DETACH)
	{
		Stop();
		if(g_start_thread)
		{
			WaitForSingleObject(g_start_thread, 500);
			CloseHandle(g_start_thread);
			g_start_thread = nullptr;
		}
	}
	return TRUE;
}

