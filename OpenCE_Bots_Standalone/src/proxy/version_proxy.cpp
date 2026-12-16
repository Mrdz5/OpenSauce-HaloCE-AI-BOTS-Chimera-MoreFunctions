#include <windows.h>
#include <winver.h>
#include <stdio.h>
#include <string.h>

static HMODULE g_system = nullptr;
static HMODULE g_self = nullptr;
static HMODULE g_core = nullptr;

extern "C" void opence_bots_bootstrap(HMODULE module);

static HMODULE SystemVersion()
{
	if(g_system)
		return g_system;

	char path[MAX_PATH];
	GetSystemDirectoryA(path, MAX_PATH);
	strcat_s(path, "\\version.dll");

	char self[MAX_PATH];
	GetModuleFileNameA(g_self, self, MAX_PATH);
	if(_stricmp(path, self) == 0)
		return nullptr;	/* we are the system copy: never recurse */

	g_system = LoadLibraryA(path);
	return g_system;
}

static FARPROC SystemProc(const char* name)
{
	HMODULE module = SystemVersion();
	return module ? GetProcAddress(module, name) : nullptr;
}

/* ---- forwarded version.dll exports ---------------------------------- */

extern "C" DWORD APIENTRY GetFileVersionInfoSizeA(LPCSTR file, LPDWORD handle)
{
	typedef DWORD (APIENTRY* fn_t)(LPCSTR, LPDWORD);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("GetFileVersionInfoSizeA"));
	return fn ? fn(file, handle) : 0;
}

extern "C" DWORD APIENTRY GetFileVersionInfoSizeW(LPCWSTR file, LPDWORD handle)
{
	typedef DWORD (APIENTRY* fn_t)(LPCWSTR, LPDWORD);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("GetFileVersionInfoSizeW"));
	return fn ? fn(file, handle) : 0;
}

extern "C" BOOL APIENTRY GetFileVersionInfoA(LPCSTR file, DWORD handle, DWORD length, LPVOID data)
{
	typedef BOOL (APIENTRY* fn_t)(LPCSTR, DWORD, DWORD, LPVOID);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("GetFileVersionInfoA"));
	return fn ? fn(file, handle, length, data) : FALSE;
}

extern "C" BOOL APIENTRY GetFileVersionInfoW(LPCWSTR file, DWORD handle, DWORD length, LPVOID data)
{
	typedef BOOL (APIENTRY* fn_t)(LPCWSTR, DWORD, DWORD, LPVOID);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("GetFileVersionInfoW"));
	return fn ? fn(file, handle, length, data) : FALSE;
}

extern "C" BOOL APIENTRY VerQueryValueA(LPCVOID block, LPCSTR sub, LPVOID* buffer, PUINT length)
{
	typedef BOOL (APIENTRY* fn_t)(LPCVOID, LPCSTR, LPVOID*, PUINT);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("VerQueryValueA"));
	return fn ? fn(block, sub, buffer, length) : FALSE;
}

extern "C" BOOL APIENTRY VerQueryValueW(LPCVOID block, LPCWSTR sub, LPVOID* buffer, PUINT length)
{
	typedef BOOL (APIENTRY* fn_t)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("VerQueryValueW"));
	return fn ? fn(block, sub, buffer, length) : FALSE;
}

extern "C" DWORD APIENTRY GetFileVersionInfoSizeExA(DWORD flags, LPCSTR file, LPDWORD handle)
{
	typedef DWORD (APIENTRY* fn_t)(DWORD, LPCSTR, LPDWORD);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("GetFileVersionInfoSizeExA"));
	return fn ? fn(flags, file, handle) : 0;
}

extern "C" DWORD APIENTRY GetFileVersionInfoSizeExW(DWORD flags, LPCWSTR file, LPDWORD handle)
{
	typedef DWORD (APIENTRY* fn_t)(DWORD, LPCWSTR, LPDWORD);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("GetFileVersionInfoSizeExW"));
	return fn ? fn(flags, file, handle) : 0;
}

extern "C" BOOL APIENTRY GetFileVersionInfoExA(DWORD flags, LPCSTR file, DWORD handle, DWORD length, LPVOID data)
{
	typedef BOOL (APIENTRY* fn_t)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("GetFileVersionInfoExA"));
	return fn ? fn(flags, file, handle, length, data) : FALSE;
}

extern "C" BOOL APIENTRY GetFileVersionInfoExW(DWORD flags, LPCWSTR file, DWORD handle, DWORD length, LPVOID data)
{
	typedef BOOL (APIENTRY* fn_t)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("GetFileVersionInfoExW"));
	return fn ? fn(flags, file, handle, length, data) : FALSE;
}

extern "C" DWORD APIENTRY VerFindFileA(DWORD flags, LPCSTR file, LPCSTR win_dir, LPCSTR app_dir,
	LPSTR cur_dir, PUINT cur_dir_len, LPSTR dest_dir, PUINT dest_dir_len)
{
	typedef DWORD (APIENTRY* fn_t)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("VerFindFileA"));
	return fn ? fn(flags, file, win_dir, app_dir, cur_dir, cur_dir_len, dest_dir, dest_dir_len) : 0;
}

extern "C" DWORD APIENTRY VerFindFileW(DWORD flags, LPCWSTR file, LPCWSTR win_dir, LPCWSTR app_dir,
	LPWSTR cur_dir, PUINT cur_dir_len, LPWSTR dest_dir, PUINT dest_dir_len)
{
	typedef DWORD (APIENTRY* fn_t)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("VerFindFileW"));
	return fn ? fn(flags, file, win_dir, app_dir, cur_dir, cur_dir_len, dest_dir, dest_dir_len) : 0;
}

extern "C" DWORD APIENTRY VerInstallFileA(DWORD flags, LPCSTR src, LPCSTR dest, LPCSTR src_dir,
	LPCSTR dest_dir, LPCSTR cur_dir, LPSTR tmp, PUINT tmp_len)
{
	typedef DWORD (APIENTRY* fn_t)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("VerInstallFileA"));
	return fn ? fn(flags, src, dest, src_dir, dest_dir, cur_dir, tmp, tmp_len) : 0;
}

extern "C" DWORD APIENTRY VerInstallFileW(DWORD flags, LPCWSTR src, LPCWSTR dest, LPCWSTR src_dir,
	LPCWSTR dest_dir, LPCWSTR cur_dir, LPWSTR tmp, PUINT tmp_len)
{
	typedef DWORD (APIENTRY* fn_t)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("VerInstallFileW"));
	return fn ? fn(flags, src, dest, src_dir, dest_dir, cur_dir, tmp, tmp_len) : 0;
}

extern "C" DWORD APIENTRY VerLanguageNameA(DWORD language, LPSTR buffer, DWORD length)
{
	typedef DWORD (APIENTRY* fn_t)(DWORD, LPSTR, DWORD);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("VerLanguageNameA"));
	return fn ? fn(language, buffer, length) : 0;
}

extern "C" DWORD APIENTRY VerLanguageNameW(DWORD language, LPWSTR buffer, DWORD length)
{
	typedef DWORD (APIENTRY* fn_t)(DWORD, LPWSTR, DWORD);
	fn_t fn = reinterpret_cast<fn_t>(SystemProc("VerLanguageNameW"));
	return fn ? fn(language, buffer, length) : 0;
}

static bool IsGameProcess()
{
	char exe[MAX_PATH] = {0};
	GetModuleFileNameA(GetModuleHandleA(nullptr), exe, MAX_PATH);
	char* slash = strrchr(exe, '\\');
	const char* name = slash ? slash + 1 : exe;
	return _stricmp(name, "haloce.exe") == 0 || _stricmp(name, "haloceded.exe") == 0;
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

	g_core = LoadLibraryA(path);
	if(!g_core)
		return;

	typedef void (__cdecl* bootstrap_t)(HMODULE);
	bootstrap_t bootstrap = reinterpret_cast<bootstrap_t>(
		GetProcAddress(g_core, "opence_bots_bootstrap"));
	if(bootstrap)
		bootstrap(g_core);
}

static DWORD WINAPI LoadCoreThread(void*)
{
	/* never do the LoadLibrary from inside DllMain: the loader lock is held
	   there and a proxy that loads the system DLL (or the core) from inside
	   it deadlocks/blocks the main thread when OpenSauce's dinput8 is not
	   present. The worker runs once the lock is released. */
	/* preload the real System32 version.dll off the loader lock, then the core */
	SystemVersion();
	LoadCore();
	return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
	if(reason == DLL_PROCESS_ATTACH)
	{
		g_self = module;
		DisableThreadLibraryCalls(module);

		/* a second, non-system version.dll already in the process: stay out */
		HMODULE existing = GetModuleHandleA("version.dll");
		if(existing && existing != module)
			return TRUE;

		if(IsGameProcess())
		{
			HANDLE thread = CreateThread(nullptr, 0, LoadCoreThread, nullptr, 0, nullptr);
			if(thread)
				CloseHandle(thread);
		}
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
