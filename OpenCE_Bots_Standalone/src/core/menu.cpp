#include "menu.h"
#include "campaign.h"
#include "settings.h"
#include "script.h"
#include "log.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

static HWND  g_window = nullptr;
static bool  g_visible = false;
static int   g_selected = 0;
static bool  g_running = false;
static DWORD g_thread = 0;
static bool  g_key_down[256];

static int MultiplayerCount()
{
	return ObSettingGetInt("mp_count", 0);
}

static void SetMultiplayerCount(int count)
{
	if(count < 0) count = 0;
	if(count > 15) count = 15;
	ObSettingSetInt("mp_count", count);
}

static const char* SkillName(int index)
{
	static const char* names[4] = { "easy", "normal", "heroic", "legendary" };
	if(index < 0 || index > 3) index = 1;
	return names[index];
}

static const char* TeamsName(int index)
{
	static const char* names[4] = { "balanced", "team 0", "team 1", "ffa" };
	if(index < 0 || index > 3) index = 0;
	return names[index];
}

static bool Edge(int key)
{
	const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
	const bool edge = down && !g_key_down[key & 0xFF];
	g_key_down[key & 0xFF] = down;
	return edge;
}

static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	if(message == WM_PAINT)
	{
		PAINTSTRUCT paint;
		HDC dc = BeginPaint(window, &paint);
		RECT client;
		GetClientRect(window, &client);

		HBRUSH background = CreateSolidBrush(RGB(18, 18, 24));
		FillRect(dc, &client, background);
		DeleteObject(background);

		SetBkMode(dc, TRANSPARENT);
		SetTextColor(dc, RGB(140, 200, 255));
		TextOutA(dc, 12, 8, "OpenCE Bots (standalone) - F8", 29);

		const bool campaign = CampaignIsActive();
		char line[128];

		SetTextColor(dc, g_selected == 0 ? RGB(255, 230, 90) : RGB(230, 230, 230));
		if(campaign)
			_snprintf_s(line, sizeof(line), _TRUNCATE, "Multiplayer Bots:  N/A (Campaign)");
		else
			_snprintf_s(line, sizeof(line), _TRUNCATE, "Multiplayer Bots:  %d", MultiplayerCount());
		TextOutA(dc, 12, 36, line, static_cast<int>(strlen(line)));

		SetTextColor(dc, g_selected == 1 ? RGB(255, 230, 90) : RGB(230, 230, 230));
		if(campaign)
			_snprintf_s(line, sizeof(line), _TRUNCATE, "Campaign Bots:     %d", CampaignGetCount());
		else
			_snprintf_s(line, sizeof(line), _TRUNCATE, "Campaign Bots:     N/A (Multiplayer)");
		TextOutA(dc, 12, 56, line, static_cast<int>(strlen(line)));

		SetTextColor(dc, RGB(160, 160, 160));
		TextOutA(dc, 12, 84, "Up/Down select   Left/Right change   F8 close", 47);

		SetTextColor(dc, g_selected == 2 ? RGB(255, 230, 90) : RGB(230, 230, 230));
		_snprintf_s(line, sizeof(line), _TRUNCATE, "Skill:             %s", SkillName(ObSettingGetInt("skill", 1)));
		TextOutA(dc, 12, 104, line, static_cast<int>(strlen(line)));

		SetTextColor(dc, g_selected == 3 ? RGB(255, 230, 90) : RGB(230, 230, 230));
		_snprintf_s(line, sizeof(line), _TRUNCATE, "Team Mode:         %s", TeamsName(ObSettingGetInt("teams", 0)));
		TextOutA(dc, 12, 124, line, static_cast<int>(strlen(line)));

		SetTextColor(dc, RGB(140, 200, 255));
		TextOutA(dc, 12, 150, "Lua scripts (Enter toggles, F9 reloads):", 41);

		for(int index = 0; index < ScriptCount(); index++)
		{
			SetTextColor(dc, g_selected == 4 + index ? RGB(255, 230, 90) : RGB(210, 210, 210));
			_snprintf_s(line, sizeof(line), _TRUNCATE, "  %-40s [%s]",
				ScriptName(index), ScriptEnabled(index) ? "ON" : "OFF");
			TextOutA(dc, 12, 172 + index * 18, line, static_cast<int>(strlen(line)));
		}

		EndPaint(window, &paint);
		return 0;
	}

	return DefWindowProcA(window, message, wparam, lparam);
}

static BOOL CALLBACK FindGameWindowProc(HWND window, LPARAM found)
{
	DWORD process = 0;
	GetWindowThreadProcessId(window, &process);
	if(process == GetCurrentProcessId() && IsWindowVisible(window) &&
		GetWindow(window, GW_OWNER) == nullptr)
	{
		*reinterpret_cast<HWND*>(found) = window;
		return FALSE;
	}
	return TRUE;
}

static HWND GameWindow()
{
	HWND window = FindWindowA("Halo", nullptr);
	if(window)
		return window;
	HWND found = nullptr;
	EnumWindows(FindGameWindowProc, reinterpret_cast<LPARAM>(&found));
	return found;
}

static DWORD WINAPI MenuThread(void*)
{
	/* wait for the game's own window before creating the overlay: an early
	   window/hook install was one of the startup exception paths */
	for(int wait = 0; wait < 480 && !GameWindow(); wait++)
		Sleep(250);

	ObLog("menu: game window %s", GameWindow() ? "found" : "not found (continuing)");

	WNDCLASSA wc = {};
	wc.lpfnWndProc = WindowProc;
	wc.hInstance = GetModuleHandleA(nullptr);
	wc.lpszClassName = "OpenCEBotsStandaloneMenu";
	RegisterClassA(&wc);

	g_window = CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
		wc.lpszClassName, "OpenCE Bots", WS_POPUP | WS_BORDER,
		60, 60, 520, 420, nullptr, nullptr, wc.hInstance, nullptr);

	if(!g_window)
	{
		ObLog("menu: CreateWindow failed (%lu)", GetLastError());
		return 0;
	}

	while(g_running)
	{
		if(Edge(VK_F8))
		{
			g_visible = !g_visible;
			ShowWindow(g_window, g_visible ? SW_SHOWNOACTIVATE : SW_HIDE);
		}

		if(Edge(VK_F9))
		{
			const int loaded = ScriptReload();
			ObLog("menu: F9 reloaded %d script(s)", loaded);
			InvalidateRect(g_window, nullptr, FALSE);
		}

		if(g_visible)
		{
			const int total = 4 + ScriptCount();
			if(Edge(VK_UP))
				g_selected = g_selected > 0 ? g_selected - 1 : total - 1;
			if(Edge(VK_DOWN))
				g_selected = g_selected + 1 < total ? g_selected + 1 : 0;

			if(Edge(VK_RETURN) && g_selected >= 4)
				ScriptSetEnabled(g_selected - 4, !ScriptEnabled(g_selected - 4));

			const bool campaign = CampaignIsActive();

			const bool left = Edge(VK_LEFT);
			const bool right = Edge(VK_RIGHT);

			if(left || right)
			{
				const int direction = left ? -1 : 1;

				if(g_selected == 0 && !campaign)
					SetMultiplayerCount(MultiplayerCount() + direction);
				if(g_selected == 1 && campaign)
					CampaignSetCount(CampaignGetCount() + direction);
				if(g_selected == 2)
				{
					int skill = ObSettingGetInt("skill", 1) + direction;
					if(skill < 0) skill = 3;
					if(skill > 3) skill = 0;
					ObSettingSetInt("skill", skill);
				}
				if(g_selected == 3)
				{
					int teams = ObSettingGetInt("teams", 0) + direction;
					if(teams < 0) teams = 3;
					if(teams > 3) teams = 0;
					ObSettingSetInt("teams", teams);
				}
			}

			InvalidateRect(g_window, nullptr, FALSE);
		}

		MSG message;
		while(PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&message);
			DispatchMessageA(&message);
		}

		Sleep(16);
	}

	if(g_window)
		DestroyWindow(g_window);
	g_window = nullptr;
	UnregisterClassA(wc.lpszClassName, wc.hInstance);
	return 0;
}

bool MenuInit()
{
	g_running = true;
	g_thread = 0;
	HANDLE thread = CreateThread(nullptr, 0, MenuThread, nullptr, 0, &g_thread);
	if(!thread)
		return false;
	CloseHandle(thread);
	return true;
}

void MenuShutdown()
{
	g_running = false;
	Sleep(50);
}
