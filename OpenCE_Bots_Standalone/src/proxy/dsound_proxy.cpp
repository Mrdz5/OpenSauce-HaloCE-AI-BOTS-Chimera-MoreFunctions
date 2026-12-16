#include <windows.h>
#include <dsound.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static HMODULE g_system = nullptr;
static HMODULE g_self = nullptr;
static HMODULE g_core = nullptr;
static INIT_ONCE g_init_once = INIT_ONCE_STATIC_INIT;
static FILE* g_log = nullptr;

extern "C" void opence_bots_bootstrap(HMODULE module);

static void ProxyLog(const char* format, ...)
{
	if(!g_log)
		return;
	va_list args;
	va_start(args, format);
	vfprintf(g_log, format, args);
	va_end(args);
	fputc('\n', g_log);
	fflush(g_log);
}

static BOOL CALLBACK LoadSystemDSound(PINIT_ONCE, PVOID, PVOID*)
{
	/* keep a local DSOAL/OpenAL if the user had one: dsound_orig.dll next
	   to the executable wins over the system DLL */
	char self[MAX_PATH];
	GetModuleFileNameA(g_self, self, MAX_PATH);
	char* slash = strrchr(self, '\\');
	if(slash)
	{
		slash[1] = 0;
		char local[MAX_PATH];
		_snprintf_s(local, sizeof(local), _TRUNCATE, "%sdsound_orig.dll", self);
		g_system = LoadLibraryA(local);
		if(g_system)
		{
			ProxyLog("dsound: using local dsound_orig.dll (%s)", local);
			return TRUE;
		}
	}

	char path[MAX_PATH];
	GetSystemDirectoryA(path, MAX_PATH);
	strcat_s(path, "\\dsound.dll");

	GetModuleFileNameA(g_self, self, MAX_PATH);
	if(_stricmp(path, self) != 0)
		g_system = LoadLibraryA(path);

	ProxyLog("dsound: system module %s -> %p", path, g_system);
	return TRUE;
}

static HMODULE SystemDSound()
{
	InitOnceExecuteOnce(&g_init_once, LoadSystemDSound, nullptr, nullptr);
	return g_system;
}

static FARPROC P(const char* name)
{
	HMODULE module = SystemDSound();
	return module ? GetProcAddress(module, name) : nullptr;
}

extern "C" HRESULT WINAPI DirectSoundCreate(LPCGUID guid, LPDIRECTSOUND* sound, LPUNKNOWN outer)
{
	typedef HRESULT (WINAPI* fn_t)(LPCGUID, LPDIRECTSOUND*, LPUNKNOWN);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundCreate"));
	return fn ? fn(guid, sound, outer) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DirectSoundCreate8(LPCGUID guid, LPDIRECTSOUND8* sound, LPUNKNOWN outer)
{
	typedef HRESULT (WINAPI* fn_t)(LPCGUID, LPDIRECTSOUND8*, LPUNKNOWN);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundCreate8"));
	return fn ? fn(guid, sound, outer) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DirectSoundEnumerateA(LPDSENUMCALLBACKA callback, LPVOID context)
{
	typedef HRESULT (WINAPI* fn_t)(LPDSENUMCALLBACKA, LPVOID);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundEnumerateA"));
	return fn ? fn(callback, context) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DirectSoundEnumerateW(LPDSENUMCALLBACKW callback, LPVOID context)
{
	typedef HRESULT (WINAPI* fn_t)(LPDSENUMCALLBACKW, LPVOID);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundEnumerateW"));
	return fn ? fn(callback, context) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DirectSoundCaptureCreate(LPCGUID guid, LPDIRECTSOUNDCAPTURE* capture, LPUNKNOWN outer)
{
	typedef HRESULT (WINAPI* fn_t)(LPCGUID, LPDIRECTSOUNDCAPTURE*, LPUNKNOWN);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundCaptureCreate"));
	return fn ? fn(guid, capture, outer) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DirectSoundCaptureCreate8(LPCGUID guid, LPDIRECTSOUNDCAPTURE8* capture, LPUNKNOWN outer)
{
	typedef HRESULT (WINAPI* fn_t)(LPCGUID, LPDIRECTSOUNDCAPTURE8*, LPUNKNOWN);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundCaptureCreate8"));
	return fn ? fn(guid, capture, outer) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DirectSoundCaptureEnumerateA(LPDSENUMCALLBACKA callback, LPVOID context)
{
	typedef HRESULT (WINAPI* fn_t)(LPDSENUMCALLBACKA, LPVOID);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundCaptureEnumerateA"));
	return fn ? fn(callback, context) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DirectSoundCaptureEnumerateW(LPDSENUMCALLBACKW callback, LPVOID context)
{
	typedef HRESULT (WINAPI* fn_t)(LPDSENUMCALLBACKW, LPVOID);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundCaptureEnumerateW"));
	return fn ? fn(callback, context) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DirectSoundFullDuplexCreate(LPCGUID capture_guid, LPCGUID play_guid,
	LPCDSCBUFFERDESC capture_desc, LPCDSBUFFERDESC play_desc, HWND window,
	DWORD cooperative, LPDIRECTSOUNDFULLDUPLEX* duplex, LPDIRECTSOUNDCAPTUREBUFFER8* capture,
	LPDIRECTSOUNDBUFFER8* play, LPUNKNOWN outer)
{
	typedef HRESULT (WINAPI* fn_t)(LPCGUID, LPCGUID, LPCDSCBUFFERDESC, LPCDSBUFFERDESC, HWND, DWORD,
		LPDIRECTSOUNDFULLDUPLEX*, LPDIRECTSOUNDCAPTUREBUFFER8*, LPDIRECTSOUNDBUFFER8*, LPUNKNOWN);
	fn_t fn = reinterpret_cast<fn_t>(P("DirectSoundFullDuplexCreate"));
	return fn ? fn(capture_guid, play_guid, capture_desc, play_desc, window, cooperative,
		duplex, capture, play, outer) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI GetDeviceID(LPCGUID source, LPGUID destination)
{
	typedef HRESULT (WINAPI* fn_t)(LPCGUID, LPGUID);
	fn_t fn = reinterpret_cast<fn_t>(P("GetDeviceID"));
	return fn ? fn(source, destination) : DSERR_NODRIVER;
}

extern "C" HRESULT WINAPI DllCanUnloadNow() { return S_FALSE; }

extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, LPVOID* out)
{
	typedef HRESULT (WINAPI* fn_t)(REFCLSID, REFIID, LPVOID*);
	fn_t fn = reinterpret_cast<fn_t>(P("DllGetClassObject"));
	return fn ? fn(clsid, iid, out) : CLASS_E_CLASSNOTAVAILABLE;
}

extern "C" HRESULT WINAPI DllRegisterServer()
{
	typedef HRESULT (WINAPI* fn_t)();
	fn_t fn = reinterpret_cast<fn_t>(P("DllRegisterServer"));
	return fn ? fn() : E_FAIL;
}

extern "C" HRESULT WINAPI DllUnregisterServer()
{
	typedef HRESULT (WINAPI* fn_t)();
	fn_t fn = reinterpret_cast<fn_t>(P("DllUnregisterServer"));
	return fn ? fn() : E_FAIL;
}

static bool IsGameProcess()
{
	char exe[MAX_PATH] = {0};
	GetModuleFileNameA(GetModuleHandleA(nullptr), exe, MAX_PATH);
	char* slash = strrchr(exe, '\\');
	const char* name = slash ? slash + 1 : exe;
	return _stricmp(name, "haloce.exe") == 0 || _stricmp(name, "hxe.exe") == 0 ||
		_stricmp(name, "haloceded.exe") == 0;
}

static void LoadCore()
{
	char path[MAX_PATH];
	GetModuleFileNameA(g_self, path, MAX_PATH);
	char* slash = strrchr(path, '\\');
	if(!slash)
		return;
	slash[1] = 0;
	strcat_s(path, "opence_bots.dll");

	ProxyLog("dsound: loading core %s", path);
	g_core = LoadLibraryA(path);
	if(!g_core)
	{
		ProxyLog("dsound: core load failed (%lu)", GetLastError());
		return;
	}
	ProxyLog("dsound: core loaded at %p", g_core);

	typedef void (__cdecl* bootstrap_t)(HMODULE);
	bootstrap_t bootstrap = reinterpret_cast<bootstrap_t>(
		GetProcAddress(g_core, "opence_bots_bootstrap"));
	ProxyLog("dsound: bootstrap %p", bootstrap);
	if(bootstrap)
		bootstrap(g_core);
}

static DWORD WINAPI LoadCoreThread(void*)
{
	/* preload the real System32/SysWOW64 dsound.dll off the loader lock */
	SystemDSound();
	LoadCore();
	return 0;
}

static void OpenProxyLog()
{
	char path[MAX_PATH];
	GetModuleFileNameA(g_self, path, MAX_PATH);
	char* slash = strrchr(path, '\\');
	if(!slash)
		return;
	slash[1] = 0;
	strcat_s(path, "dsound_proxy.log");
	fopen_s(&g_log, path, "a");
	if(g_log)
	{
		fprintf(g_log, "===== dsound proxy =====\n");
		fflush(g_log);
	}
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
	if(reason == DLL_PROCESS_ATTACH)
	{
		g_self = module;
		DisableThreadLibraryCalls(module);
		OpenProxyLog();
		ProxyLog("dsound: DLL_PROCESS_ATTACH");

		HMODULE existing = GetModuleHandleA("dsound.dll");
		if(existing && existing != module)
		{
			ProxyLog("dsound: another dsound already loaded (%p), staying out", existing);
			return TRUE;
		}

		if(IsGameProcess())
		{
			ProxyLog("dsound: game process, starting loader thread");
			HANDLE thread = CreateThread(nullptr, 0, LoadCoreThread, nullptr, 0, nullptr);
			if(thread)
				CloseHandle(thread);
		}
		else
			ProxyLog("dsound: not a game process, idle");
	}
	else if(reason == DLL_PROCESS_DETACH)
	{
		if(g_core)
		{
			FreeLibrary(g_core);
			g_core = nullptr;
		}
	}
	return TRUE;
}


