/*
	Yelo: Open Sauce SDK
		Halo 1 (CE) Edition

	See license\OpenSauce\Halo1_CE for specific license information
*/
#include "Common/Precompile.hpp"

#include <psapi.h>
#include <tlhelp32.h>
#pragma comment (lib, "psapi.lib")

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "Memory/MemoryInterface.hpp"
#include "Common/GameSystems.hpp"

#if PLATFORM_IS_USER && defined(DX_WRAPPER)
	#include "Game/EngineFunctions.hpp"
	#include "Rasterizer/DX9/DxWrapper.hpp"
#endif


namespace Yelo
{
	namespace Enums
	{
		enum version_result_code : long_enum
		{
			_version_result_code_invalid,	// An unsupported program is trying to run us. Go to hell.
			_version_result_code_valid,		// A supported version of Halo is trying to run it
			_version_result_code_dx9_app,	// A known DX9 application, ie sapien, is trying to run this

			k_number_of_version_result_codes
		};
	};

	namespace Main
	{
		static struct {
			bool enabled;
			PAD24;
			HMODULE module_handle;
		}_main_globals = {
			false,
			nullptr
		};

		bool IsYeloEnabled()
		{
			return _main_globals.enabled;
		}

		HMODULE& YeloModuleHandle()
		{
			return _main_globals.module_handle;
		}

		/* ------------------------------------------------------------------ */
		/* unconditional boot log + silent Large Map patch MessageBox          */
		/* ------------------------------------------------------------------ */

		static FILE* g_boot_log = nullptr;

		void BootLog(const char* format, ...)
		{
			if(!g_boot_log)
				return;
			va_list args;
			va_start(args, format);
			vfprintf(g_boot_log, format, args);
			va_end(args);
			fputc('\n', g_boot_log);
			fflush(g_boot_log);
		}

		static void BootLogOpen()
		{
			char path[MAX_PATH] = {0};
			if(GetModuleFileNameA(nullptr, path, MAX_PATH) == 0)
				return;

			char* slash = strrchr(path, '\\');
			if(!slash)
				return;
			slash[1] = 0;
			strcat_s(path, "opence_boot.log");
			fopen_s(&g_boot_log, path, "a");
			if(g_boot_log)
			{
				fprintf(g_boot_log, "===== opence boot =====\n");
				fflush(g_boot_log);
			}
		}

		typedef int (WINAPI* tMessageBoxA)(HWND, LPCSTR, LPCSTR, UINT);
		typedef int (WINAPI* tMessageBoxW)(HWND, LPCWSTR, LPCWSTR, UINT);
		static tMessageBoxA g_message_box_a_target = nullptr;
		static tMessageBoxW g_message_box_w_target = nullptr;
		static tMessageBoxA g_message_box_a_trampoline = nullptr;
		static tMessageBoxW g_message_box_w_trampoline = nullptr;
		static DWORD g_large_map_suppressed_tick = 0;

		static bool IsHac2Loaded()
		{
			if(GetModuleHandleA("halonet_addons.dll") != nullptr)
				return true;

			char path[MAX_PATH] = {0};
			if(GetModuleFileNameA(nullptr, path, MAX_PATH) == 0)
				return false;
			char* slash = strrchr(path, '\\');
			if(!slash)
				return false;
			slash[1] = 0;
			strcat_s(path, "controls\\halonet_addons.dll");
			return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
		}

		static bool IsLargeMapTextA(LPCSTR text)
		{
			return text && (strstr(text, "Large Map patch") || strstr(text, "patch #"));
		}
		static bool IsLargeMapTextW(LPCWSTR text)
		{
			return text && (wcsstr(text, L"Large Map patch") || wcsstr(text, L"patch #"));
		}

		static int WINAPI HookedMessageBoxA(HWND window, LPCSTR text,
			LPCSTR caption, UINT type)
		{
			BootLog("MessageBoxA caller %p caption '%s' text '%s'",
				_ReturnAddress(), caption ? caption : "", text ? text : "");
			if(IsLargeMapTextA(text))
			{
				BootLog("MessageBoxA suppressed (Large Map patch): continuing");
				g_large_map_suppressed_tick = GetTickCount();
				return IDOK;
			}
			return g_message_box_a_trampoline ?
				g_message_box_a_trampoline(window, text, caption, type) : 0;
		}

		static int WINAPI HookedMessageBoxW(HWND window, LPCWSTR text,
			LPCWSTR caption, UINT type)
		{
			char narrow[512] = {0};
			if(text)
				WideCharToMultiByte(CP_ACP, 0, text, -1, narrow, sizeof(narrow), nullptr, nullptr);
			BootLog("MessageBoxW caller %p text '%s'", _ReturnAddress(), narrow);
			if(IsLargeMapTextW(text))
			{
				BootLog("MessageBoxW suppressed (Large Map patch): continuing");
				g_large_map_suppressed_tick = GetTickCount();
				return IDOK;
			}
			return g_message_box_w_trampoline ?
				g_message_box_w_trampoline(window, text, caption, type) : 0;
		}

		/* a 5 byte jmp with a trampoline that copies the original prologue
		   (MessageBoxA/W start with "mov edi,edi; push ebp; mov ebp,esp") */
		static void* InstallInlineHook(void* target, void* hook, const char* name)
		{
			if(!target)
				return nullptr;

			const BYTE expected[5] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
			const BYTE* bytes = reinterpret_cast<const BYTE*>(target);
			if(memcmp(bytes, expected, sizeof(expected)) != 0)
			{
				BootLog("%s: unexpected prologue, inline hook skipped", name);
				return nullptr;
			}

			BYTE* trampoline = reinterpret_cast<BYTE*>(VirtualAlloc(nullptr, 32,
				MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
			if(!trampoline)
				return nullptr;

			memcpy(trampoline, target, 5);
			trampoline[5] = 0xE9;
			*reinterpret_cast<int32*>(trampoline + 6) =
				static_cast<int32>(reinterpret_cast<BYTE*>(target) + 5 -
					(trampoline + 10));

			DWORD old = 0;
			if(!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old))
				return nullptr;
			bytes = reinterpret_cast<const BYTE*>(target);
			const_cast<BYTE*>(bytes)[0] = 0xE9;
			*reinterpret_cast<int32*>(const_cast<BYTE*>(bytes) + 1) =
				static_cast<int32>(reinterpret_cast<BYTE*>(hook) -
					(reinterpret_cast<BYTE*>(target) + 5));
			VirtualProtect(target, 5, old, &old);
			FlushInstructionCache(GetCurrentProcess(), target, 5);
			BootLog("%s: inline trampoline at %p", name, trampoline);
			return trampoline;
		}

		/* replace a user32 import in every module's IAT */
		static void PatchIatAllModules(const char* procedure, void* original,
			void* replacement)
		{
			HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,
				GetCurrentProcessId());
			if(snapshot == INVALID_HANDLE_VALUE)
				return;

			MODULEENTRY32 entry = {};
			entry.dwSize = sizeof(entry);

			for(BOOL more = Module32First(snapshot, &entry); more;
				more = Module32Next(snapshot, &entry))
			{
				BYTE* base = entry.modBaseAddr;
				auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
				if(dos->e_magic != IMAGE_DOS_SIGNATURE)
					continue;
				auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
				auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
				if(directory.VirtualAddress == 0)
					continue;

				auto* descriptor = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(
					base + directory.VirtualAddress);
				for(; descriptor->Name != 0; descriptor++)
				{
					(void)procedure;
					if(!descriptor->FirstThunk)
						continue;

					auto* thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(
						base + descriptor->FirstThunk);
					for(; thunk->u1.Function != 0; thunk++)
					{
						void** pointer = reinterpret_cast<void**>(&thunk->u1.Function);
						if(*pointer != original)
							continue;

						DWORD old = 0;
						if(VirtualProtect(pointer, sizeof(*pointer),
							PAGE_EXECUTE_READWRITE, &old))
						{
							*pointer = replacement;
							VirtualProtect(pointer, sizeof(*pointer), old, &old);
						}
					}
				}
			}
			CloseHandle(snapshot);
		}

		typedef VOID (WINAPI* tExitProcess)(UINT);
		static tExitProcess g_exit_process_target = nullptr;

		static bool CallerIsHac2(void* caller)
		{
			HMODULE module = nullptr;
			if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
				GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				reinterpret_cast<LPCSTR>(caller), &module) || !module)
				return false;

			char path[MAX_PATH] = {0};
			if(GetModuleFileNameA(module, path, MAX_PATH) == 0)
				return false;
			_strlwr_s(path);
			return strstr(path, "halonet_addons") != nullptr;
		}

		static VOID WINAPI HookedExitProcess(UINT code)
		{
			const DWORD now = GetTickCount();
			const bool after_patch = g_large_map_suppressed_tick != 0 &&
				(now - g_large_map_suppressed_tick) < 3000;
			const bool from_hac2 = CallerIsHac2(_ReturnAddress());

			BootLog("ExitProcess(%u) caller %p after_patch %d from_hac2 %d",
				code, _ReturnAddress(), after_patch ? 1 : 0, from_hac2 ? 1 : 0);

			if(after_patch || from_hac2)
			{
				BootLog("ExitProcess suppressed: continuing the game");
				ExitThread(0);
			}

			if(g_exit_process_target)
				g_exit_process_target(code);
		}

		typedef HANDLE (WINAPI* tCreateMutexA)(LPSECURITY_ATTRIBUTES, BOOL, LPCSTR);
		typedef HANDLE (WINAPI* tCreateMutexW)(LPSECURITY_ATTRIBUTES, BOOL, LPCWSTR);
		typedef HANDLE (WINAPI* tOpenMutexA)(DWORD, BOOL, LPCSTR);
		typedef HANDLE (WINAPI* tOpenMutexW)(DWORD, BOOL, LPCWSTR);
		static tCreateMutexA g_create_mutex_a = nullptr;
		static tCreateMutexW g_create_mutex_w = nullptr;
		static tOpenMutexA g_open_mutex_a = nullptr;
		static tOpenMutexW g_open_mutex_w = nullptr;

		static bool IsHaloMutexA(LPCSTR name)
		{
			return name && _stricmp(name, "Halo") == 0;
		}
		static bool IsHaloMutexW(LPCWSTR name)
		{
			return name && _wcsicmp(name, L"Halo") == 0;
		}

		/* a per-process name lets two haloce.exe windows run at once */
		static HANDLE WINAPI HookedCreateMutexA(LPSECURITY_ATTRIBUTES attributes,
			BOOL initial_owner, LPCSTR name)
		{
			if(IsHaloMutexA(name))
			{
				char unique[64];
				_snprintf_s(unique, sizeof(unique), _TRUNCATE, "Halo_%lu",
					GetCurrentProcessId());
				BootLog("CreateMutexA(\"Halo\") -> '%s' (multi-instance)", unique);
				return g_create_mutex_a(attributes, initial_owner, unique);
			}
			return g_create_mutex_a(attributes, initial_owner, name);
		}

		static HANDLE WINAPI HookedCreateMutexW(LPSECURITY_ATTRIBUTES attributes,
			BOOL initial_owner, LPCWSTR name)
		{
			if(IsHaloMutexW(name))
			{
				wchar_t unique[64];
				_snwprintf_s(unique, _countof(unique), _TRUNCATE, L"Halo_%lu",
					GetCurrentProcessId());
				BootLog("CreateMutexW(\"Halo\") -> multi-instance");
				return g_create_mutex_w(attributes, initial_owner, unique);
			}
			return g_create_mutex_w(attributes, initial_owner, name);
		}

		static HANDLE WINAPI HookedOpenMutexA(DWORD access, BOOL inherit, LPCSTR name)
		{
			if(IsHaloMutexA(name))
			{
				char unique[64];
				_snprintf_s(unique, sizeof(unique), _TRUNCATE, "Halo_%lu",
					GetCurrentProcessId());
				return g_open_mutex_a(access, inherit, unique);
			}
			return g_open_mutex_a(access, inherit, name);
		}

		static HANDLE WINAPI HookedOpenMutexW(DWORD access, BOOL inherit, LPCWSTR name)
		{
			if(IsHaloMutexW(name))
			{
				wchar_t unique[64];
				_snwprintf_s(unique, _countof(unique), _TRUNCATE, L"Halo_%lu",
					GetCurrentProcessId());
				return g_open_mutex_w(access, inherit, unique);
			}
			return g_open_mutex_w(access, inherit, name);
		}

		static void InstallMultiInstanceHooks()
		{
			HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
			if(!kernel32)
				return;

			g_create_mutex_a = reinterpret_cast<tCreateMutexA>(
				GetProcAddress(kernel32, "CreateMutexA"));
			g_create_mutex_w = reinterpret_cast<tCreateMutexW>(
				GetProcAddress(kernel32, "CreateMutexW"));
			g_open_mutex_a = reinterpret_cast<tOpenMutexA>(
				GetProcAddress(kernel32, "OpenMutexA"));
			g_open_mutex_w = reinterpret_cast<tOpenMutexW>(
				GetProcAddress(kernel32, "OpenMutexW"));

			if(g_create_mutex_a)
				PatchIatAllModules("CreateMutexA",
					reinterpret_cast<void*>(g_create_mutex_a),
					reinterpret_cast<void*>(&HookedCreateMutexA));
			if(g_create_mutex_w)
				PatchIatAllModules("CreateMutexW",
					reinterpret_cast<void*>(g_create_mutex_w),
					reinterpret_cast<void*>(&HookedCreateMutexW));
			if(g_open_mutex_a)
				PatchIatAllModules("OpenMutexA",
					reinterpret_cast<void*>(g_open_mutex_a),
					reinterpret_cast<void*>(&HookedOpenMutexA));
			if(g_open_mutex_w)
				PatchIatAllModules("OpenMutexW",
					reinterpret_cast<void*>(g_open_mutex_w),
					reinterpret_cast<void*>(&HookedOpenMutexW));

			BootLog("multi-instance mutex hooks installed");
		}

		static void InstallMessageBoxFilter(HMODULE yelo_module)
		{
			(void)yelo_module;
			HMODULE user32 = GetModuleHandleA("user32.dll");
			if(!user32)
				return;

			g_message_box_a_target = reinterpret_cast<tMessageBoxA>(
				GetProcAddress(user32, "MessageBoxA"));
			g_message_box_w_target = reinterpret_cast<tMessageBoxW>(
				GetProcAddress(user32, "MessageBoxW"));

			/* inline hooks first (catches direct calls/getproc), then the IAT
			   of every loaded module (dsound, dinput8, the exe, ...) */
			if(g_message_box_a_target)
				g_message_box_a_trampoline = reinterpret_cast<tMessageBoxA>(
					InstallInlineHook(reinterpret_cast<void*>(g_message_box_a_target),
						reinterpret_cast<void*>(&HookedMessageBoxA), "MessageBoxA"));
			if(g_message_box_w_target)
				g_message_box_w_trampoline = reinterpret_cast<tMessageBoxW>(
					InstallInlineHook(reinterpret_cast<void*>(g_message_box_w_target),
						reinterpret_cast<void*>(&HookedMessageBoxW), "MessageBoxW"));

			if(g_message_box_a_target)
				PatchIatAllModules("MessageBoxA",
					reinterpret_cast<void*>(g_message_box_a_target),
					reinterpret_cast<void*>(&HookedMessageBoxA));
			if(g_message_box_w_target)
				PatchIatAllModules("MessageBoxW",
					reinterpret_cast<void*>(g_message_box_w_target),
					reinterpret_cast<void*>(&HookedMessageBoxW));

			/* HAC2 (controls\halonet_addons.dll) calls ExitProcess right after
			   its Large Map patch dialog: keep the process alive */
			g_exit_process_target = reinterpret_cast<tExitProcess>(
				GetProcAddress(GetModuleHandleA("kernel32.dll"), "ExitProcess"));
			if(g_exit_process_target)
				PatchIatAllModules("ExitProcess",
					reinterpret_cast<void*>(g_exit_process_target),
					reinterpret_cast<void*>(&HookedExitProcess));

			BootLog("MessageBox filter installed (A %p, W %p, ExitProcess %p, hac2 %d)",
				g_message_box_a_target, g_message_box_w_target, g_exit_process_target,
				IsHac2Loaded() ? 1 : 0);

			InstallMultiInstanceHooks();
		}

		static Enums::version_result_code GetVersionResultCode()
		{
			Enums::version_result_code result_code = Enums::_version_result_code_invalid;

			char dir[MAX_PATH];
			GetCurrentDirectory(NUMBEROF(dir), dir);

			char name[64];
			GetModuleBaseName(GetCurrentProcess(), GetModuleHandle(nullptr), name, NUMBEROF(name));
			_strlwr_s(name);

			// Ok, the warning message will get annoying after a while for sapien (and tool) users
			if ( strstr(name,"sapien") != nullptr || strstr(name,"hobo") != nullptr || 
				 strstr(name,"tool") != nullptr )
				return Enums::_version_result_code_dx9_app;

			// Enable OS for any CE 1.10 executable (retail, HXE, SPV3, 4GB/
			// No-CD/FOV patched, Multiclient): the code layout is the same
			// and the bot hooks are AOB-verified at runtime.
			_main_globals.enabled =
				(strstr(name, "haloce") != nullptr) ||
				(strstr(name, "hxe") != nullptr) ||
				(strstr(name, "spv3") != nullptr) ||
				(strstr(name, "multiclient") != nullptr) ||
				(strstr(name, "mc_") != nullptr) ||
				(strcmp(name, PLATFORM_VALUE("haloce.exe","os_haloceded.exe")) == 0);

			return Enums::_version_result_code_valid;
		}
	};
};

bool WINAPI DllMain(HMODULE hModule, DWORD dwReason, PVOID pvReserved)
{
	static bool g_initialized = false;

	if( dwReason == DLL_PROCESS_ATTACH )
	{
		Yelo::Main::BootLogOpen();
		Yelo::Main::InstallMessageBoxFilter(hModule);
		Yelo::Main::BootLog("DLL_PROCESS_ATTACH module %p", hModule);
	}

	if(dwReason == DLL_PROCESS_ATTACH && !g_initialized)
	{
		Yelo::Main::YeloModuleHandle() = hModule;

		Yelo::Main::BootLog("version check ...");
		if(Yelo::Main::GetVersionResultCode() == Yelo::Enums::_version_result_code_invalid )
		{
			Yelo::Main::BootLog("version invalid: not loading");
			return false;
		}
		Yelo::Main::BootLog("version valid, yelo enabled %d",
			Yelo::Main::IsYeloEnabled() ? 1 : 0);

#if PLATFORM_IS_USER && defined(DX_WRAPPER)
		if(!LoadDXProxy(&hModule))
		{
			char error[128];
			sprintf_s(error,
				"Open Sauce failed to load DirectXInput."
				"\n\n"
				"Nothing left to do but crash now, good bye!");
			Yelo::PrepareToDropError(error);
			return false;
		}
#endif

		if(Yelo::Main::IsYeloEnabled())
		{
			Yelo::Main::BootLog("InsertHooks ...");
			Yelo::Main::InsertHooks();
			Yelo::Main::BootLog("InsertHooks done");
		}
		Yelo::Main::BootLog("initialized");
		g_initialized = true;
	}
	else if(dwReason == DLL_PROCESS_DETACH && g_initialized)
	{
		// component disposal occurs in GameSystems.cpp

#ifdef API_DEBUG_MEMORY
		DumpAllocatedMemory("Halo1_CE");
#endif

#if PLATFORM_IS_USER && defined(DX_WRAPPER)
		FreeDXProxy(hModule);
#endif

		Yelo::Main::YeloModuleHandle() = nullptr;
		g_initialized = false;
	}

	return true;
}