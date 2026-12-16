/*
 * OpenCE bots -> OpenSauce: external Win32 master window (160a Paso 2).
 *
 * Panels:
 *   1) Encounters & Squads: catalog from the loaded scenario; checkbox runs
 *      (ai_place "enc/squad") / (ai_erase "enc/squad"), per-squad .lua script
 *      assignment, Freeze/Wake (ai_braindead "enc/squad" 1/0).
 *   2) Sapien Objects (vehicles/bipeds/weapons): object_names from scenario;
 *      checkbox runs (object_create "name") / (object_destroy "name").
 *   3) HSC Console & Scripts: inject HaloScript expressions / bots\hsc_scripts
 *      *.hsc line by line, plus allied bots and Lua script state.
 */
#include "Common/Precompile.hpp"
#include "OpenCE/bots/opence_master_window.hpp"
#include "OpenCE/bots/opence_bots_module.hpp"
#include "OpenCE/bots/opence_bots_lua.hpp"
#include "OpenCE/bots/opence_lua_bridge.hpp"

#include <blamlib/Halo1/scenario/scenario.hpp>
#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/scenario/scenario_definitions.hpp>

#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#pragma comment(lib, "comctl32.lib")

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace MasterWindow
			{
				enum {
					ID_TAB_ENC = 1001, ID_TAB_OBJ, ID_TAB_CON,
					ID_LV_ENC = 1101, ID_CB_SCRIPT, ID_BTN_ASSIGN, ID_BTN_FREEZE, ID_BTN_ENC_REFRESH, ID_CB_VOLUME, ID_BTN_RUN_THAW, ID_CB_OBJ_FILTER,
					ID_LV_OBJ = 1201, ID_BTN_OBJ_REFRESH,
					ID_ED_HSC = 1301, ID_BTN_HSC_EXEC, ID_LB_HSC, ID_BTN_HSC_RUN, ID_BTN_HSC_RELOAD,
					ID_ED_STATUS, ID_LB_SCR, ID_BTN_SCR_WAKE, ID_BTN_SCR_RUN, ID_BTN_SCR_RELOAD,
					ID_CB_HSC_PRESET = 1401, ID_BTN_HSC_PRESET_RUN, ID_BTN_HSC_PAUSE, ID_BTN_HSC_STOP,
					ID_CB_ENC_PRESET, ID_BTN_ENC_PRESET_RUN, ID_BTN_CLEAN_DEBRIS,
					ID_BTN_AUTO_SPAWN
				};

#ifndef LVM_SETTOPINDEX
#define LVM_SETTOPINDEX (LVM_FIRST + 39)
#endif

				static const int k_panels = 3;
				static const int k_max_enc_rows = 256;
				static const int k_max_obj_rows = 512;
				static const int k_max_assignments = 256;
				static const int k_max_hsc_files = 64;

				struct s_enc_row
				{
					char encounter[33];
					char squad[33];
					char script[128];
					bool checked;
					bool frozen;
				};
				struct s_obj_row
				{
					char name[33];
					char kind[16];
					int type;
					bool checked;
				};
				struct s_assignment
				{
					char encounter[33];
					char squad[33];
					char script[128];
					char volume[128];
				};

				static s_enc_row g_enc_rows[k_max_enc_rows];
				static int g_enc_row_count = 0;
				static char g_enc_sig[4096] = {0};
				static s_obj_row g_obj_rows[k_max_obj_rows];
				static int g_obj_row_count = 0;
				static char g_obj_sig[4096] = {0};
				struct s_hsc_file_entry
				{
					char path[MAX_PATH];
					char label[160];
				};
				static s_assignment g_assignments[k_max_assignments];
				static int g_assignment_count = 0;
				static s_hsc_file_entry g_hsc_files[k_max_hsc_files];
				static int g_hsc_file_count = 0;
				static char g_scr_names[256][64];
				static int g_scr_count = 0;
				static char g_scr_sig[4096] = {0};

				static HWND g_hwnd = nullptr;
				static HWND g_all_controls[128];
				static int g_all_control_count = 0;
				static HWND g_panel_controls[k_panels][48];
				static int g_panel_control_count[k_panels] = {0, 0, 0};
				static HWND g_tab_buttons[k_panels];
				static HWND g_lvEnc = nullptr, g_cbScript = nullptr, g_cbVolume = nullptr;
				static HWND g_cbObjFilter = nullptr;
				static HWND g_cbHscPreset = nullptr, g_cbEncPreset = nullptr;
				static HWND g_btnAutoSpawn = nullptr;
				static int g_auto_enter_tick[k_max_enc_rows] = {};
				static bool g_auto_done[k_max_enc_rows] = {};
				static bool g_auto_init = false;
				static HWND g_lvObj = nullptr;
				static HWND g_edHsc = nullptr, g_edStatus = nullptr, g_lbHsc = nullptr, g_lbScr = nullptr;
				static bool g_created = false;
				static bool g_open = false;
				static bool g_refreshing = false;
				static int g_active_panel = 0;
				static bool g_f10_down = false;
				static DWORD g_last_status_ms = 0;
				static char g_last_map[128] = {0};
				static char g_native_scripts_dir[MAX_PATH] = {0};
				static char g_last_action[512] = "Listo.";

				static void CopyText(char* dst, int dst_size, const char* src)
				{
					if(!dst || dst_size <= 0)
						return;
					if(!src)
						src = "";
					strncpy_s(dst, static_cast<size_t>(dst_size), src, _TRUNCATE);
				}

				static void GetExeDir(char* out, int out_size)
				{
					char path[MAX_PATH] = {0};
					GetModuleFileNameA(nullptr, path, MAX_PATH);
					char* slash = strrchr(path, '\\');
					if(slash)
						*slash = 0;
					CopyText(out, out_size, path);
				}

				const char* NativeScriptsDir()
				{
					if(g_native_scripts_dir[0])
						return g_native_scripts_dir;
					char exe[MAX_PATH] = {0};
					GetExeDir(exe, sizeof(exe));
					char bots[MAX_PATH] = {0};
					_snprintf_s(bots, sizeof(bots), _TRUNCATE, "%s\\bots", exe);
					CreateDirectoryA(bots, nullptr);
					_snprintf_s(g_native_scripts_dir, sizeof(g_native_scripts_dir), _TRUNCATE,
						"%s\\native_scripts", bots);
					CreateDirectoryA(g_native_scripts_dir, nullptr);
					return g_native_scripts_dir;
				}

				static void GetScriptsDir(char* out, int out_size)
				{
					CopyText(out, out_size, NativeScriptsDir());
				}

				static void GetHscDir(char* out, int out_size)
				{
					char exe[MAX_PATH] = {0};
					GetExeDir(exe, sizeof(exe));
					char bots[MAX_PATH] = {0};
					_snprintf_s(bots, sizeof(bots), _TRUNCATE, "%s\\bots", exe);
					CreateDirectoryA(bots, nullptr);
					_snprintf_s(out, static_cast<size_t>(out_size), _TRUNCATE,
						"%s\\hsc_scripts", bots);
					CreateDirectoryA(out, nullptr);
				}

				static void SetLastAction(const char* text)
				{
					CopyText(g_last_action, sizeof(g_last_action), text);
				}

				/* 160b: never overwrite text the user is typing while a
				   HSC/script list entry is selected. */
				static void SetHscEditIfIdle(const char* text)
				{
					if(!g_edHsc)
						return;
					if((g_lbHsc && SendMessageA(g_lbHsc, LB_GETCURSEL, 0, 0) != LB_ERR) ||
					   (g_lbScr && SendMessageA(g_lbScr, LB_GETCURSEL, 0, 0) != LB_ERR))
						return;
					char current[256] = {0};
					GetWindowTextA(g_edHsc, current, sizeof(current));
					const char* value = text ? text : "";
					if(strcmp(current, value) == 0)
						return;
					SetWindowTextA(g_edHsc, value);
				}

				static void EnqueueHsc(const char* expression)
				{
					const bool ok = HscExecuteEnqueue(expression);
					char msg[512];
					_snprintf_s(msg, sizeof(msg), _TRUNCATE, "%s %s",
						ok ? "HSC encolado:" : "HSC rechazado (cola llena):", expression);
					SetLastAction(msg);
				}

				static const char* FindAssignment(const char* enc, const char* squad)
				{
					for(int i = 0; i < g_assignment_count; i++)
					{
						if(_stricmp(g_assignments[i].encounter, enc) == 0 &&
						   _stricmp(g_assignments[i].squad, squad) == 0)
							return g_assignments[i].script;
					}
					return nullptr;
				}

				static void SetAssignment(const char* enc, const char* squad,
					const char* script, const char* volume)
				{
					for(int i = 0; i < g_assignment_count; i++)
					{
						if(_stricmp(g_assignments[i].encounter, enc) == 0 &&
						   _stricmp(g_assignments[i].squad, squad) == 0)
						{
							CopyText(g_assignments[i].script, sizeof(g_assignments[i].script), script);
							CopyText(g_assignments[i].volume, sizeof(g_assignments[i].volume),
								volume ? volume : "");
							return;
						}
					}
					if(g_assignment_count >= k_max_assignments)
						return;
					s_assignment& a = g_assignments[g_assignment_count++];
					CopyText(a.encounter, sizeof(a.encounter), enc);
					CopyText(a.squad, sizeof(a.squad), squad);
					CopyText(a.script, sizeof(a.script), script);
					CopyText(a.volume, sizeof(a.volume), volume ? volume : "");
				}

				bool GetSquadScript(const char* encounter, const char* squad,
				                    char* out, int out_size)
				{
					if(!encounter || !squad || !out || out_size <= 0)
						return false;
					const char* script = FindAssignment(encounter, squad);
					if(!script || !script[0])
						return false;
					CopyText(out, out_size, script);
					return true;
				}

				static bool IsMasterPreset(const char* script)
				{
					return script && _strnicmp(script, "ai_master_", 10) == 0;
				}

				bool GetSquadTriggerVolume(const char* encounter, const char* squad,
					char* out, int out_size)
				{
					if(!encounter || !squad || !out || out_size <= 0)
						return false;
					for(int i = 0; i < g_assignment_count; i++)
					{
						if(_stricmp(g_assignments[i].encounter, encounter) == 0 &&
						   _stricmp(g_assignments[i].squad, squad) == 0)
						{
							CopyText(out, out_size, g_assignments[i].volume);
							return g_assignments[i].volume[0] != 0;
						}
					}
					out[0] = 0;
					return false;
				}

				static const char* StateText(const s_enc_row& row)
				{
					static char text[64];
					_snprintf_s(text, sizeof(text), _TRUNCATE, "%s%s",
						row.checked ? "placed" : "erased",
						row.frozen ? ", frozen" : "");
					return text;
				}

				static void UpdateStatus()
				{
					if(!g_edStatus)
						return;
					char buffer[4096];
					int used = _snprintf_s(buffer, sizeof(buffer), _TRUNCATE,
						"Bots aliados (propios): %d\r\nScripts Lua:\r\n",
						BotCount());
					const int scripts = Lua::ScriptCount();
					for(int i = 0; i < scripts && used > 0 && used < (int)sizeof(buffer) - 160; i++)
					{
						char name[128] = {0};
						bool enabled = false;
						if(Lua::GetScriptEntry(i, name, sizeof(name), &enabled))
							used += _snprintf_s(buffer + used, sizeof(buffer) - used, _TRUNCATE,
								"  %s [%s]\r\n", name, enabled ? "ON" : "OFF");
					}
					if(used > 0)
						_snprintf_s(buffer + used, sizeof(buffer) - used, _TRUNCATE,
							"\r\nUltima accion: %s\r\nF10 oculta/muestra esta ventana. "
							"Foco fuera del juego bloqueado (sin pausa).",
							g_last_action);
					SetWindowTextA(g_edStatus, buffer);
				}

				static void RefreshScriptCombo()
				{
					if(!g_cbScript)
						return;
					char previous[128] = {0};
					const LRESULT prev_sel = SendMessageA(g_cbScript, CB_GETCURSEL, 0, 0);
					if(prev_sel != CB_ERR)
						SendMessageA(g_cbScript, CB_GETLBTEXT, prev_sel,
							reinterpret_cast<LPARAM>(previous));
					SendMessageA(g_cbScript, CB_RESETCONTENT, 0, 0);
					SendMessageA(g_cbScript, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("(none)"));
					char dir[MAX_PATH] = {0};
					GetScriptsDir(dir, sizeof(dir));
					char pattern[MAX_PATH] = {0};
					_snprintf_s(pattern, sizeof(pattern), _TRUNCATE, "%s\\*.lua", dir);
					WIN32_FIND_DATAA found;
					HANDLE search = FindFirstFileA(pattern, &found);
					if(search != INVALID_HANDLE_VALUE)
					{
						do
						{
							if(!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
								SendMessageA(g_cbScript, CB_ADDSTRING, 0,
									reinterpret_cast<LPARAM>(found.cFileName));
						} while(FindNextFileA(search, &found));
						FindClose(search);
					}
					LRESULT restore = 0;
					if(previous[0])
					{
						const LRESULT match = SendMessageA(g_cbScript, CB_FINDSTRINGEXACT,
							static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(previous));
						if(match != CB_ERR)
							restore = match;
					}
					SendMessageA(g_cbScript, CB_SETCURSEL, restore, 0);
				}

				/* 160b: optional per-squad trigger volume. Empty selection
				   ("(always active)") means the script always fires. */
				static void RefreshVolumeCombo()
				{
					if(!g_cbVolume)
						return;
					char previous[128] = {0};
					const LRESULT prev_sel = SendMessageA(g_cbVolume, CB_GETCURSEL, 0, 0);
					if(prev_sel != CB_ERR)
						SendMessageA(g_cbVolume, CB_GETLBTEXT, prev_sel,
							reinterpret_cast<LPARAM>(previous));
					SendMessageA(g_cbVolume, CB_RESETCONTENT, 0, 0);
					SendMessageA(g_cbVolume, CB_ADDSTRING, 0,
						reinterpret_cast<LPARAM>("(always active)"));
					const int count = Yelo::OpenCE::Bots::LuaBridge::TriggerVolumeCount();
					for(int i = 0; i < count; i++)
					{
						char name[33] = {0};
						if(Yelo::OpenCE::Bots::LuaBridge::TriggerVolumeName(i, name, sizeof(name)))
							SendMessageA(g_cbVolume, CB_ADDSTRING, 0,
								reinterpret_cast<LPARAM>(name));
					}
					LRESULT restore = 0;
					if(previous[0])
					{
						const LRESULT match = SendMessageA(g_cbVolume, CB_FINDSTRINGEXACT,
							static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(previous));
						if(match != CB_ERR)
							restore = match;
					}
					SendMessageA(g_cbVolume, CB_SETCURSEL, restore, 0);
				}

				static void UpdateEncRowText(int index)
				{
					if(!g_lvEnc || index < 0 || index >= g_enc_row_count)
						return;
					ListView_SetItemText(g_lvEnc, index, 2,
						const_cast<char*>(g_enc_rows[index].script));
					ListView_SetItemText(g_lvEnc, index, 3,
						const_cast<char*>(StateText(g_enc_rows[index])));
				}

				/* 160a fix: checkboxes always reflect the real placed/created
				   state stored per row (applied explicitly with
				   ListView_SetCheckState after any rebuild/tab switch). */
				static void ApplyEncounterCheckStates()
				{
					if(!g_lvEnc)
						return;
					for(int i = 0; i < g_enc_row_count; i++)
						ListView_SetCheckState(g_lvEnc, i, g_enc_rows[i].checked ? TRUE : FALSE);
				}

				static void ApplyObjectCheckStates()
				{
					if(!g_lvObj)
						return;
					for(int i = 0; i < g_obj_row_count; i++)
						ListView_SetCheckState(g_lvObj, i, g_obj_rows[i].checked ? TRUE : FALSE);
				}

				static void RefreshEncounterList(bool force)
				{
					if(!g_lvEnc)
						return;
					const int enc_total = LuaBridge::ScenarioCatalogEncounterCount();
					char sig[4096] = {0};
					int used = _snprintf_s(sig, sizeof(sig), _TRUNCATE, "%d;", enc_total);
					for(int e = 0; e < enc_total && used > 0 && used < (int)sizeof(sig) - 100; e++)
					{
						char name[33] = {0};
						int sc = 0;
						if(!LuaBridge::ScenarioCatalogEncounter(e, name, sizeof(name), &sc))
							continue;
						used += _snprintf_s(sig + used, sizeof(sig) - used, _TRUNCATE,
							"%d:%s:%d;", e, name, sc);
						for(int s = 0; s < sc && s < 16 &&
						    used > 0 && used < (int)sizeof(sig) - 60; s++)
						{
							char sname[33] = {0};
							if(LuaBridge::ScenarioCatalogSquad(e, s, sname, sizeof(sname)))
								used += _snprintf_s(sig + used, sizeof(sig) - used, _TRUNCATE,
									"%s;", sname);
						}
					}
					if(!force && strcmp(sig, g_enc_sig) == 0)
						return;
					CopyText(g_enc_sig, sizeof(g_enc_sig), sig);

					std::vector<s_enc_row> old_rows;
					for(int i = 0; i < g_enc_row_count; i++)
						old_rows.push_back(g_enc_rows[i]);
					const int old_sel = ListView_GetNextItem(g_lvEnc, -1, LVNI_SELECTED);
					const int old_top = ListView_GetTopIndex(g_lvEnc);

					g_refreshing = true;
					ListView_DeleteAllItems(g_lvEnc);
					g_enc_row_count = 0;
					for(int e = 0; e < enc_total && g_enc_row_count < k_max_enc_rows; e++)
					{
						char enc[33] = {0};
						int sc = 0;
						if(!LuaBridge::ScenarioCatalogEncounter(e, enc, sizeof(enc), &sc))
							continue;
						const int rows = sc > 0 ? sc : 1;
						for(int s = 0; s < rows && g_enc_row_count < k_max_enc_rows; s++)
						{
							s_enc_row& row = g_enc_rows[g_enc_row_count];
							memset(&row, 0, sizeof(row));
							CopyText(row.encounter, sizeof(row.encounter), enc);
							if(sc > 0)
							{
								char sname[33] = {0};
								if(LuaBridge::ScenarioCatalogSquad(e, s, sname, sizeof(sname)))
									CopyText(row.squad, sizeof(row.squad), sname);
							}
							for(size_t o = 0; o < old_rows.size(); o++)
							{
								if(_stricmp(old_rows[o].encounter, row.encounter) == 0 &&
								   _stricmp(old_rows[o].squad, row.squad) == 0)
								{
									row.checked = old_rows[o].checked;
									row.frozen = old_rows[o].frozen;
									break;
								}
							}
							const char* script = FindAssignment(row.encounter, row.squad);
							if(script)
								CopyText(row.script, sizeof(row.script), script);

							char full[80];
							if(row.squad[0])
								_snprintf_s(full, sizeof(full), _TRUNCATE, "%s/%s",
									row.encounter, row.squad);
							else
								_snprintf_s(full, sizeof(full), _TRUNCATE, "%s", row.encounter);

							LVITEMA item;
							memset(&item, 0, sizeof(item));
							item.mask = LVIF_TEXT | LVIF_STATE;
							item.iItem = g_enc_row_count;
							item.pszText = row.encounter;
							item.state = INDEXTOSTATEIMAGEMASK(row.checked ? 2 : 1);
							item.stateMask = LVIS_STATEIMAGEMASK;
							ListView_InsertItem(g_lvEnc, &item);
							ListView_SetItemText(g_lvEnc, g_enc_row_count, 1, row.squad);
							ListView_SetItemText(g_lvEnc, g_enc_row_count, 2, row.script);
							ListView_SetItemText(g_lvEnc, g_enc_row_count, 3,
								const_cast<char*>(StateText(row)));
							(void)full;
							g_enc_row_count++;
						}
					}
					if(old_sel >= 0 && old_sel < g_enc_row_count)
						ListView_SetItemState(g_lvEnc, old_sel,
							LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
					if(old_top >= 0 && old_top < g_enc_row_count)
						SendMessageA(g_lvEnc, LVM_SETTOPINDEX, static_cast<WPARAM>(old_top), 0);
					ApplyEncounterCheckStates();
					g_refreshing = false;
				}

				static const char* ObjStateText(const s_obj_row& row)
				{
					return row.checked ? "created" : "not created";
				}

				static const char* ObjectFilterKind()
				{
					if(!g_cbObjFilter)
						return "";
					const LRESULT cur = SendMessageA(g_cbObjFilter, CB_GETCURSEL, 0, 0);
					if(cur == CB_ERR || cur <= 0)
						return "";
					static char value[32] = {0};
					value[0] = 0;
					SendMessageA(g_cbObjFilter, CB_GETLBTEXT, cur,
						reinterpret_cast<LPARAM>(value));
					return value;
				}

				static void RefreshObjectList(bool force)
				{
					if(!g_lvObj)
						return;
					const int total = LuaBridge::ScenarioCatalogObjectNameCount();
					const char* kind_filter = ObjectFilterKind();
					char sig[4096] = {0};
					int used = _snprintf_s(sig, sizeof(sig), _TRUNCATE, "%d;", total);
					for(int i = 0; i < total && used > 0 && used < (int)sizeof(sig) - 60; i++)
					{
						char name[33] = {0};
						int type = 0;
						const char* kind = "other";
						if(!LuaBridge::ScenarioCatalogObjectName(i, name, sizeof(name), &type, &kind))
							continue;
						if(kind_filter[0] && _stricmp(kind, kind_filter) != 0)
							continue;
						if(strcmp(kind, "vehicle") == 0 || strcmp(kind, "biped") == 0 ||
						   strcmp(kind, "weapon") == 0 || strcmp(kind, "equipment") == 0 ||
						   strcmp(kind, "scenery") == 0 || strcmp(kind, "machine") == 0)
							used += _snprintf_s(sig + used, sizeof(sig) - used, _TRUNCATE,
								"%s:%s;", name, kind);
					}
					if(!force && strcmp(sig, g_obj_sig) == 0)
						return;
					CopyText(g_obj_sig, sizeof(g_obj_sig), sig);

					std::vector<s_obj_row> old_rows;
					for(int i = 0; i < g_obj_row_count; i++)
						old_rows.push_back(g_obj_rows[i]);
					const int old_sel = ListView_GetNextItem(g_lvObj, -1, LVNI_SELECTED);
					const int old_top = ListView_GetTopIndex(g_lvObj);

					g_refreshing = true;
					ListView_DeleteAllItems(g_lvObj);
					g_obj_row_count = 0;
					for(int i = 0; i < total && g_obj_row_count < k_max_obj_rows; i++)
					{
						char name[33] = {0};
						int type = 0;
						const char* kind = "other";
						if(!LuaBridge::ScenarioCatalogObjectName(i, name, sizeof(name), &type, &kind))
							continue;
						if(kind_filter[0] && _stricmp(kind, kind_filter) != 0)
							continue;
						if(strcmp(kind, "vehicle") != 0 && strcmp(kind, "biped") != 0 &&
						   strcmp(kind, "weapon") != 0 && strcmp(kind, "equipment") != 0 &&
						   strcmp(kind, "scenery") != 0 && strcmp(kind, "machine") != 0)
							continue;
						s_obj_row& row = g_obj_rows[g_obj_row_count];
						memset(&row, 0, sizeof(row));
						CopyText(row.name, sizeof(row.name), name);
						CopyText(row.kind, sizeof(row.kind), kind);
						row.type = type;
						for(size_t o = 0; o < old_rows.size(); o++)
						{
							if(_stricmp(old_rows[o].name, row.name) == 0 &&
							   _stricmp(old_rows[o].kind, row.kind) == 0)
							{
								row.checked = old_rows[o].checked;
								break;
							}
						}
						LVITEMA item;
						memset(&item, 0, sizeof(item));
						item.mask = LVIF_TEXT | LVIF_STATE;
						item.iItem = g_obj_row_count;
						item.pszText = row.name;
						item.state = INDEXTOSTATEIMAGEMASK(row.checked ? 2 : 1);
						item.stateMask = LVIS_STATEIMAGEMASK;
						ListView_InsertItem(g_lvObj, &item);
						ListView_SetItemText(g_lvObj, g_obj_row_count, 1, row.kind);
						char type_buf[32];
						_snprintf_s(type_buf, sizeof(type_buf), _TRUNCATE, "%d", row.type);
						ListView_SetItemText(g_lvObj, g_obj_row_count, 2, type_buf);
						ListView_SetItemText(g_lvObj, g_obj_row_count, 3,
							const_cast<char*>(ObjStateText(row)));
						g_obj_row_count++;
					}
					if(old_sel >= 0 && old_sel < g_obj_row_count)
						ListView_SetItemState(g_lvObj, old_sel,
							LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
					if(old_top >= 0 && old_top < g_obj_row_count)
						SendMessageA(g_lvObj, LVM_SETTOPINDEX, static_cast<WPARAM>(old_top), 0);
					ApplyObjectCheckStates();
					g_refreshing = false;
				}

				static void AppendHscDir(const char* dir, const char* prefix)
				{
					char pattern[MAX_PATH] = {0};
					_snprintf_s(pattern, sizeof(pattern), _TRUNCATE, "%s\\*.hsc", dir);
					WIN32_FIND_DATAA found;
					HANDLE search = FindFirstFileA(pattern, &found);
					if(search == INVALID_HANDLE_VALUE)
						return;
					do
					{
						if(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
							continue;
						if(g_hsc_file_count >= k_max_hsc_files)
							break;
						s_hsc_file_entry& entry = g_hsc_files[g_hsc_file_count++];
						_snprintf_s(entry.path, sizeof(entry.path), _TRUNCATE, "%s\\%s",
							dir, found.cFileName);
						_snprintf_s(entry.label, sizeof(entry.label), _TRUNCATE, "%s%s",
							prefix, found.cFileName);
						SendMessageA(g_lbHsc, LB_ADDSTRING, 0,
							reinterpret_cast<LPARAM>(entry.label));
					} while(FindNextFileA(search, &found));
					FindClose(search);
				}

				static void ReloadHscFiles()
				{
					if(!g_lbHsc)
						return;
					char previous[160] = {0};
					const LRESULT prev_sel = SendMessageA(g_lbHsc, LB_GETCURSEL, 0, 0);
					if(prev_sel != LB_ERR)
						SendMessageA(g_lbHsc, LB_GETTEXT, prev_sel,
							reinterpret_cast<LPARAM>(previous));
					const LRESULT prev_top = SendMessageA(g_lbHsc, LB_GETTOPINDEX, 0, 0);

					SendMessageA(g_lbHsc, LB_RESETCONTENT, 0, 0);
					g_hsc_file_count = 0;
					char dir[MAX_PATH] = {0};
					GetHscDir(dir, sizeof(dir));
					AppendHscDir(dir, "[bots] ");
					/* also data\levels\<mapa>\scripts\*.hsc */
					const char* map = LuaBridge::CurrentMapName();
					if(map && map[0])
					{
						char exe[MAX_PATH] = {0};
						GetExeDir(exe, sizeof(exe));
						char level_dir[MAX_PATH] = {0};
						_snprintf_s(level_dir, sizeof(level_dir), _TRUNCATE,
							"%s\\data\\levels\\%s\\scripts", exe, map);
						AppendHscDir(level_dir, "[data] ");
					}
					if(previous[0])
					{
						const LRESULT match = SendMessageA(g_lbHsc, LB_FINDSTRINGEXACT,
							static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(previous));
						if(match != LB_ERR)
							SendMessageA(g_lbHsc, LB_SETCURSEL, match, 0);
					}
					if(prev_top != LB_ERR)
						SendMessageA(g_lbHsc, LB_SETTOPINDEX, prev_top, 0);
				}

				static void RefreshScenarioScripts(bool force)
				{
					if(!g_lbScr)
						return;
					const int total = LuaBridge::ScenarioCatalogScriptCount();
					char sig[4096] = {0};
					int used = _snprintf_s(sig, sizeof(sig), _TRUNCATE, "%d;", total);
					for(int i = 0; i < total && used > 0 && used < (int)sizeof(sig) - 70; i++)
					{
						char name[33] = {0};
						if(!LuaBridge::ScenarioCatalogScriptName(i, name, sizeof(name)))
							continue;
						used += _snprintf_s(sig + used, sizeof(sig) - used, _TRUNCATE,
							"%s;", name);
					}
					if(!force && strcmp(sig, g_scr_sig) == 0)
						return;
					CopyText(g_scr_sig, sizeof(g_scr_sig), sig);

					char previous[64] = {0};
					const LRESULT prev_sel = SendMessageA(g_lbScr, LB_GETCURSEL, 0, 0);
					if(prev_sel != LB_ERR)
						SendMessageA(g_lbScr, LB_GETTEXT, prev_sel,
							reinterpret_cast<LPARAM>(previous));
					const LRESULT prev_top = SendMessageA(g_lbScr, LB_GETTOPINDEX, 0, 0);

					SendMessageA(g_lbScr, LB_RESETCONTENT, 0, 0);
					g_scr_count = 0;
					for(int i = 0; i < total && g_scr_count < 256; i++)
					{
						char name[33] = {0};
						if(!LuaBridge::ScenarioCatalogScriptName(i, name, sizeof(name)))
							continue;
						CopyText(g_scr_names[g_scr_count], 64, name);
						SendMessageA(g_lbScr, LB_ADDSTRING, 0,
							reinterpret_cast<LPARAM>(g_scr_names[g_scr_count]));
						g_scr_count++;
					}
					if(previous[0])
					{
						const LRESULT match = SendMessageA(g_lbScr, LB_FINDSTRINGEXACT,
							static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(previous));
						if(match != LB_ERR)
							SendMessageA(g_lbScr, LB_SETCURSEL, match, 0);
					}
					if(prev_top != LB_ERR)
						SendMessageA(g_lbScr, LB_SETTOPINDEX, prev_top, 0);
				}

				static int EnqueueHscBlockFile(const char* path, int* failed_out)
				{
					int queued = 0, failed = 0;
					FILE* file = nullptr;
					if(fopen_s(&file, path, "rb") != 0 || !file)
					{
						if(failed_out) *failed_out = 1;
						return 0;
					}
					fseek(file, 0, SEEK_END);
					const long size = ftell(file);
					fseek(file, 0, SEEK_SET);
					if(size <= 0 || size > 4 * 1024 * 1024)
					{
						fclose(file);
						if(failed_out) *failed_out = 0;
						return 0;
					}
					std::string data;
					data.resize(static_cast<size_t>(size));
					const size_t read = fread(&data[0], 1, static_cast<size_t>(size), file);
					fclose(file);
					data.resize(read);

					std::string current;
					int depth = 0;
					bool in_string = false, escape = false, in_comment = false;
					for(size_t i = 0; i < data.size(); i++)
					{
						const char c = data[i];
						if(in_comment)
						{
							if(c == '\n') in_comment = false;
							continue;
						}
						if(in_string)
						{
							current.push_back(c);
							if(escape) escape = false;
							else if(c == '\\') escape = true;
							else if(c == '"') in_string = false;
							continue;
						}
						if(c == ';') { in_comment = true; continue; }
						if(c == '"' && depth > 0)
						{
							in_string = true;
							current.push_back(c);
							continue;
						}
						if(c == '(')
						{
							if(depth == 0)
								current.clear();
							current.push_back(c);
							depth++;
							continue;
						}
						if(c == ')' && depth > 0)
						{
							current.push_back(c);
							depth--;
							if(depth == 0)
							{
								size_t start = 0;
								while(start < current.size() &&
								      (current[start] == ' ' || current[start] == '\t' ||
								       current[start] == '\r' || current[start] == '\n'))
									start++;
								size_t end = current.size();
								while(end > start &&
								      (current[end - 1] == ' ' || current[end - 1] == '\t' ||
								       current[end - 1] == '\r' || current[end - 1] == '\n'))
									end--;
								if(end > start)
								{
									std::string expr = current.substr(start, end - start);
									if(HscExecuteEnqueue(expr.c_str()))
										queued++;
									else
									{
										failed++;
										break;
									}
								}
								current.clear();
							}
							continue;
						}
						if(depth > 0)
							current.push_back(c);
					}
					if(failed_out) *failed_out = failed;
					return queued;
				}

				static const struct s_hsc_preset
				{
					const char* name;
					const char* text;
				}
				g_hsc_presets[] =
				{
					{ "Levitación (Solo IA)",
					  "(unit_suspended (unit (list_get (ai_actors \"%TARGET%\") 0)) true)\n"
					  "(unit_suspended (unit (list_get (ai_actors \"%TARGET%\") 1)) true)\n"
					  "(unit_suspended (unit (list_get (ai_actors \"%TARGET%\") 2)) true)\n"
					  "(unit_suspended (unit (list_get (ai_actors \"%TARGET%\") 3)) true)\n"
					  "(unit_suspended (unit (list_get (ai_actors \"%TARGET%\") 4)) true)\n"
					  "(unit_suspended (unit (list_get (ai_actors \"%TARGET%\") 5)) true)\n"
					  "(unit_suspended (unit (list_get (ai_actors \"%TARGET%\") 6)) true)\n"
					  "(unit_suspended (unit (list_get (ai_actors \"%TARGET%\") 7)) true)\n"
					  "(sleep 15)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 0)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 1)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 2)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 3)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 4)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 5)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 6)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 7)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(sleep 15)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 0)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 1)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 2)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 3)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 4)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 5)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 6)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 7)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(sleep 15)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 0)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 1)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 2)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 3)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 4)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 5)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 6)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 7)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(sleep 15)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 0)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 1)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 2)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 3)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 4)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 5)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 6)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 7)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(sleep 15)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 0)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 1)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 2)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 3)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 4)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 5)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 6)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 7)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(sleep 15)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 0)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 1)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 2)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 3)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 4)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 5)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 6)) \"transitional_velocity\" \"k\" 0.08)\n"
					  "(object_data_set_real (unit (list_get (ai_actors \"%TARGET%\") 7)) \"transitional_velocity\" \"k\" 0.08)" },
					{ "Camuflaje Activo (Forzado)",
					  "(unit_set_active_camo (unit (list_get (ai_actors \"%TARGET%\") 0)) true)\n"
					  "(unit_set_active_camo (unit (list_get (ai_actors \"%TARGET%\") 1)) true)\n"
					  "(unit_set_active_camo (unit (list_get (ai_actors \"%TARGET%\") 2)) true)\n"
					  "(unit_set_active_camo (unit (list_get (ai_actors \"%TARGET%\") 3)) true)\n"
					  "(unit_set_active_camo (unit (list_get (ai_actors \"%TARGET%\") 4)) true)\n"
					  "(unit_set_active_camo (unit (list_get (ai_actors \"%TARGET%\") 5)) true)\n"
					  "(unit_set_active_camo (unit (list_get (ai_actors \"%TARGET%\") 6)) true)\n"
					  "(unit_set_active_camo (unit (list_get (ai_actors \"%TARGET%\") 7)) true)" },
					{ "Berserk + Ver Jugador",
					  "(ai_braindead \"%TARGET%\" 0)\n"
					  "(ai_force_active \"%TARGET%\" 1)\n"
					  "(ai_berserk \"%TARGET%\" 1)\n"
					  "(ai_magically_see_players \"%TARGET%\")" },
					{ "Inmortal + Vitalidad 500",
					  "(unit_set_current_vitality (unit (list_get (ai_actors \"%TARGET%\") 0)) 500.0 500.0)\n"
					  "(unit_set_current_vitality (unit (list_get (ai_actors \"%TARGET%\") 1)) 500.0 500.0)\n"
					  "(unit_set_current_vitality (unit (list_get (ai_actors \"%TARGET%\") 2)) 500.0 500.0)\n"
					  "(unit_set_current_vitality (unit (list_get (ai_actors \"%TARGET%\") 3)) 500.0 500.0)\n"
					  "(unit_set_current_vitality (unit (list_get (ai_actors \"%TARGET%\") 4)) 500.0 500.0)\n"
					  "(unit_set_current_vitality (unit (list_get (ai_actors \"%TARGET%\") 5)) 500.0 500.0)\n"
					  "(unit_set_current_vitality (unit (list_get (ai_actors \"%TARGET%\") 6)) 500.0 500.0)\n"
					  "(unit_set_current_vitality (unit (list_get (ai_actors \"%TARGET%\") 7)) 500.0 500.0)" },
					{ "Aliado Humano",
					  "(ai_allegiance \"covenant\" \"human\")\n"
					  "(ai_allegiance \"sentinel\" \"human\")" },
					{ "Batalla Inteligente (Buscar + Vehículos + Perseguir)",
					  "(ai_braindead \"%TARGET%\" 0)\n"
					  "(ai_force_active \"%TARGET%\" 1)\n"
					  "(ai_allow_dormant \"%TARGET%\" 0)\n"
					  "(ai_allow_charge \"%TARGET%\" 1)\n"
					  "(ai_magically_see_players \"%TARGET%\")\n"
					  "(ai_follow_target_players \"%TARGET%\")\n"
					  "(ai_follow_distance \"%TARGET%\" 4.0)\n"
					  "(ai_attack \"%TARGET%\")" },
				};
				static const int g_hsc_preset_count =
					sizeof(g_hsc_presets) / sizeof(g_hsc_presets[0]);

				static void FillPresetCombo(HWND combo)
				{
					if(!combo)
						return;
					SendMessageA(combo, CB_RESETCONTENT, 0, 0);
					for(int i = 0; i < g_hsc_preset_count; i++)
						SendMessageA(combo, CB_ADDSTRING, 0,
							reinterpret_cast<LPARAM>(g_hsc_presets[i].name));
					SendMessageA(combo, CB_SETCURSEL, 0, 0);
				}

				static void SquadTarget(const s_enc_row& row, char* out, int size);

				static bool SelectedSquadTarget(char* out, int size)
				{
					out[0] = 0;
					if(!g_lvEnc)
						return false;
					const int sel = ListView_GetNextItem(g_lvEnc, -1, LVNI_SELECTED);
					if(sel < 0 || sel >= g_enc_row_count)
						return false;
					SquadTarget(g_enc_rows[sel], out, size);
					return out[0] != 0;
				}

				static char g_last_targets[16][128] = {};
				static int g_last_target_count = 0;

				static bool StartPresetThread(int preset_index, const char* target,
					const char* encounter, const char* squad)
				{
					if(preset_index < 0 || preset_index >= g_hsc_preset_count ||
					   !target || !target[0])
						return false;
					std::string text = g_hsc_presets[preset_index].text;
					if(preset_index == 5)	/* Batalla Inteligente */
					{
						const int count = LuaBridge::ScenarioCatalogObjectNameCount();
						for(int i = 0; i < count; i++)
						{
							char name[33] = {0};
							int type = 0;
							const char* kind = "other";
							if(!LuaBridge::ScenarioCatalogObjectName(i, name, sizeof(name), &type, &kind))
								continue;
							if(strcmp(kind, "vehicle") != 0 || !name[0])
								continue;
							char line[256];
							_snprintf_s(line, sizeof(line), _TRUNCATE,
								"(ai_vehicle_enterable_team \"%s\" covenant)\n", name);
							text += line;
							_snprintf_s(line, sizeof(line), _TRUNCATE,
								"(ai_vehicle_enterable_team \"%s\" human)\n", name);
							text += line;
							_snprintf_s(line, sizeof(line), _TRUNCATE,
								"(ai_vehicle_enterable_distance \"%s\" 25.0)\n", name);
							text += line;
						}
					}
					const bool ok = Yelo::OpenCE::Bots::HscThreadStartText(
						text.c_str(), target, g_hsc_presets[preset_index].name);
					if(ok && preset_index == 0)	/* Levitación (Solo IA) */
					{
						bool seen = false;
						for(int t = 0; t < g_last_target_count; t++)
							if(strcmp(g_last_targets[t], target) == 0) { seen = true; break; }
						if(!seen && g_last_target_count < 16)
							CopyText(g_last_targets[g_last_target_count++], 128, target);
					}
					if(ok && preset_index == 1 && encounter && squad)
						LuaBridge::ForceCamoRegister(encounter, squad);
					return ok;
				}

				static void RunPresetFromCombo(HWND combo)
				{
					if(!combo)
						return;
					const LRESULT sel = SendMessageA(combo, CB_GETCURSEL, 0, 0);
					if(sel == CB_ERR || sel < 0 || sel >= g_hsc_preset_count)
					{
						SetLastAction("Preset HSC: ninguno seleccionado");
						return;
					}
					if(!g_lvEnc)
						return;
					Yelo::OpenCE::Bots::HscThreadStopAll();
					if(sel == 0)
						g_last_target_count = 0;
					int started = 0;
					int item = -1;
					char first_target[128] = {0};
					while((item = ListView_GetNextItem(g_lvEnc, item, LVNI_SELECTED)) >= 0)
					{
						if(item >= g_enc_row_count)
							continue;
						char target[128] = {0};
						SquadTarget(g_enc_rows[item], target, sizeof(target));
						if(!target[0])
							continue;
						if(!first_target[0])
							CopyText(first_target, sizeof(first_target), target);
						if(StartPresetThread(sel, target, g_enc_rows[item].encounter,
							g_enc_rows[item].squad))
							started++;
					}
					char msg[256];
					_snprintf_s(msg, sizeof(msg), _TRUNCATE,
						"Preset '%s' -> %d hilo(s) (target %s)",
						g_hsc_presets[sel].name, started,
						first_target[0] ? first_target : "(ningun squad seleccionado)");
					SetLastAction(msg);
				}

				static bool SelectedHscPath(char* out, int size, char* label, int label_size)
				{
					if(!g_lbHsc)
						return false;
					const LRESULT sel = SendMessageA(g_lbHsc, LB_GETCURSEL, 0, 0);
					if(sel == LB_ERR || sel < 0 || sel >= g_hsc_file_count)
						return false;
					CopyText(out, size, g_hsc_files[sel].path);
					if(label && label_size > 0)
						CopyText(label, label_size, g_hsc_files[sel].label);
					return out[0] != 0;
				}

				static void RunSelectedHscFile()
				{
					char path[MAX_PATH] = {0};
					char label[160] = {0};
					if(!SelectedHscPath(path, sizeof(path), label, sizeof(label)))
					{
						SetLastAction(".hsc: ningun archivo seleccionado");
						return;
					}
					Yelo::OpenCE::Bots::HscThreadStopAll();
					int started = 0;
					int item = -1;
					char first_target[128] = {0};
					while(g_lvEnc && (item = ListView_GetNextItem(g_lvEnc, item, LVNI_SELECTED)) >= 0)
					{
						if(item >= g_enc_row_count)
							continue;
						char target[128] = {0};
						SquadTarget(g_enc_rows[item], target, sizeof(target));
						if(!target[0])
							continue;
						if(!first_target[0])
							CopyText(first_target, sizeof(first_target), target);
						if(Yelo::OpenCE::Bots::HscThreadStartFile(path, target))
							started++;
					}
					char msg[512];
					_snprintf_s(msg, sizeof(msg), _TRUNCATE,
						".hsc '%s': %d hilo(s) iniciado(s) (target %s)",
						label, started,
						first_target[0] ? first_target : "(selecciona un squad en Encounters)");
					SetLastAction(msg);
				}

				static void RunSelectedScenarioScript(bool wake)
				{
					if(!g_lbScr)
						return;
					const LRESULT sel = SendMessageA(g_lbScr, LB_GETCURSEL, 0, 0);
					if(sel == LB_ERR || sel < 0 || sel >= g_scr_count)
					{
						SetLastAction("Script .scenario: ningun script seleccionado");
						return;
					}
					char expr[256];
					if(wake)
						_snprintf_s(expr, sizeof(expr), _TRUNCATE,
							"(wake \"%s\")", g_scr_names[sel]);
					else
						_snprintf_s(expr, sizeof(expr), _TRUNCATE,
							"(%s)", g_scr_names[sel]);
					EnqueueHsc(expr);
					UpdateStatus();
				}

				static HWND CreateControl(const char* cls, const char* text, DWORD style,
					DWORD ex_style, int x, int y, int w, int h, int id, int panel)
				{
					HWND control = CreateWindowExA(ex_style, cls, text, style | WS_CHILD,
						x, y, w, h, g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
						GetModuleHandleA(nullptr), nullptr);
					if(control)
					{
						if(g_all_control_count < 96)
							g_all_controls[g_all_control_count++] = control;
						if(panel >= 0 && panel < k_panels &&
						   g_panel_control_count[panel] < 40)
							g_panel_controls[panel][g_panel_control_count[panel]++] = control;
					}
					return control;
				}

				static void ShowPanel(int panel)
				{
					if(panel < 0 || panel >= k_panels)
						return;
					g_active_panel = panel;
					for(int p = 0; p < k_panels; p++)
					{
						ShowWindow(g_tab_buttons[p], SW_SHOW);
						for(int c = 0; c < g_panel_control_count[p]; c++)
							ShowWindow(g_panel_controls[p][c], p == panel ? SW_SHOW : SW_HIDE);
					}
					if(panel == 0)
					{
						RefreshEncounterList(false);
						ApplyEncounterCheckStates();
					}
					else if(panel == 1)
					{
						RefreshObjectList(false);
						ApplyObjectCheckStates();
					}
					else if(panel == 2)
						UpdateStatus();
				}

				static void SquadTarget(const s_enc_row& row, char* out, int size)
				{
					if(row.squad[0])
						_snprintf_s(out, size, _TRUNCATE, "%s/%s",
							row.encounter, row.squad);
					else
						CopyText(out, size, row.encounter);
				}

				/* 160b: enable the guard and the director and force a reload so
				   their chunks are compiled/executed in this very frame. */
				static void WakeNativeScripts()
				{
					bool changed = false;
					if(Lua::EnsureScriptEnabledForReload("0_forge_guard_master.lua")) changed = true;
					if(Lua::EnsureScriptEnabledForReload("4_native_ai_director.lua")) changed = true;
					if(changed)
						Lua::Reload(true);
				}

				static void ApplySelectedScript(bool thaw)
				{
					if(!g_lvEnc || !g_cbScript)
						return;
					char script[128] = {0};
					const LRESULT cur = SendMessageA(g_cbScript, CB_GETCURSEL, 0, 0);
					if(cur != CB_ERR && cur > 0)
						SendMessageA(g_cbScript, CB_GETLBTEXT, cur,
							reinterpret_cast<LPARAM>(script));
					char volume[128] = {0};
					if(g_cbVolume)
					{
						const LRESULT vcur = SendMessageA(g_cbVolume, CB_GETCURSEL, 0, 0);
						if(vcur != CB_ERR && vcur > 0)
							SendMessageA(g_cbVolume, CB_GETLBTEXT, vcur,
								reinterpret_cast<LPARAM>(volume));
					}
					int applied = 0;
					int item = -1;
					while((item = ListView_GetNextItem(g_lvEnc, item, LVNI_SELECTED)) >= 0)
					{
						if(item >= g_enc_row_count)
							continue;
						s_enc_row& row = g_enc_rows[item];
						SetAssignment(row.encounter, row.squad, script, volume);
						CopyText(row.script, sizeof(row.script), script);
						UpdateEncRowText(item);
						applied++;
					}
					/* 160b order: assign, then load the Lua chunks, then thaw.
					   native_levitate.lua owns its own braindead state. */
					if(applied > 0 && script[0])
						WakeNativeScripts();
					if(thaw && applied > 0 && _stricmp(script, "native_levitate.lua") != 0)
					{
						item = -1;
						while((item = ListView_GetNextItem(g_lvEnc, item, LVNI_SELECTED)) >= 0)
						{
							if(item >= g_enc_row_count)
								continue;
							s_enc_row& row = g_enc_rows[item];
							row.frozen = false;
							char target[80], expr[160];
							SquadTarget(row, target, sizeof(target));
							_snprintf_s(expr, sizeof(expr), _TRUNCATE,
								"(ai_braindead \"%s\" 0)", target);
							EnqueueHsc(expr);
							UpdateEncRowText(item);
						}
					}
					char msg[256];
					_snprintf_s(msg, sizeof(msg), _TRUNCATE,
						"%s '%s' -> %d squad(s) (volume %s)%s",
						thaw ? "Lua+descongelar" : IsMasterPreset(script) ? "Preset maestro" : "Script asignado",
						script[0] ? script : "(none)", applied,
						volume[0] ? volume : "(always active)",
						IsMasterPreset(script) ? " [IA nativa]" : "");
					SetLastAction(msg);
					UpdateStatus();
				}

				static void AssignSelectedScript()
				{
					ApplySelectedScript(false);
				}

				static void RunLuaAndThawSelected()
				{
					ApplySelectedScript(true);
				}

				static void ToggleFreezeSelected()
				{
					if(!g_lvEnc)
						return;
					int applied = 0;
					int item = -1;
					while((item = ListView_GetNextItem(g_lvEnc, item, LVNI_SELECTED)) >= 0)
					{
						if(item >= g_enc_row_count)
							continue;
						s_enc_row& row = g_enc_rows[item];
						row.frozen = !row.frozen;
						char target[80], expr[160];
						SquadTarget(row, target, sizeof(target));
						_snprintf_s(expr, sizeof(expr), _TRUNCATE,
							"(ai_braindead \"%s\" %d)", target, row.frozen ? 1 : 0);
						EnqueueHsc(expr);
						UpdateEncRowText(item);
						applied++;
					}
					SetLastAction(applied ? "Freeze/Wake aplicado a los squads seleccionados"
					                       : "Freeze/Wake: selecciona un squad en la lista");
					UpdateStatus();
				}

				static LRESULT CALLBACK MasterWndProc(HWND hwnd, UINT message,
				                                      WPARAM wparam, LPARAM lparam)
				{
					switch(message)
					{
					case WM_CLOSE:
						ShowWindow(hwnd, SW_HIDE);
						g_open = false;
						return 0;
					case WM_DESTROY:
						return 0;	/* never PostQuitMessage: the game loop owns the thread */
					case WM_COMMAND:
					{
						const int id = LOWORD(wparam);
						const int code = HIWORD(wparam);
						if(id == ID_TAB_ENC) { ShowPanel(0); return 0; }
						if(id == ID_TAB_OBJ) { ShowPanel(1); return 0; }
						if(id == ID_TAB_CON) { ShowPanel(2); return 0; }
						if(id == ID_BTN_ENC_REFRESH && code == BN_CLICKED)
						{
							RefreshEncounterList(true);
							ApplyEncounterCheckStates();
							RefreshScriptCombo();
							RefreshVolumeCombo();
							SetLastAction("Catalogo de encounters/squads recargado");
							UpdateStatus();
							return 0;
						}
						if(id == ID_BTN_ASSIGN && code == BN_CLICKED)
						{
							AssignSelectedScript();
							return 0;
						}
						if(id == ID_BTN_RUN_THAW && code == BN_CLICKED)
						{
							RunLuaAndThawSelected();
							return 0;
						}
						if(id == ID_BTN_FREEZE && code == BN_CLICKED)
						{
							ToggleFreezeSelected();
							return 0;
						}
						if(id == ID_CB_OBJ_FILTER && code == CBN_SELCHANGE)
						{
							RefreshObjectList(true);
							ApplyObjectCheckStates();
							return 0;
						}
						if(id == ID_BTN_OBJ_REFRESH && code == BN_CLICKED)
						{
							RefreshObjectList(true);
							ApplyObjectCheckStates();
							SetLastAction("Catalogo de objetos Sapien recargado");
							UpdateStatus();
							return 0;
						}
						if(id == ID_BTN_HSC_EXEC && code == BN_CLICKED)
						{
							char expr[256] = {0};
							if(g_edHsc)
								GetWindowTextA(g_edHsc, expr, sizeof(expr));
							if(expr[0])
							{
								EnqueueHsc(expr);
								SetHscEditIfIdle("");
								UpdateStatus();
							}
							return 0;
						}
						if(id == ID_BTN_HSC_RUN && code == BN_CLICKED)
						{
							RunSelectedHscFile();
							UpdateStatus();
							return 0;
						}
						if(id == ID_BTN_HSC_PRESET_RUN && code == BN_CLICKED)
						{
							RunPresetFromCombo(g_cbHscPreset);
							return 0;
						}
						if(id == ID_BTN_ENC_PRESET_RUN && code == BN_CLICKED)
						{
							RunPresetFromCombo(g_cbEncPreset);
							return 0;
						}
						if(id == ID_BTN_HSC_PAUSE && code == BN_CLICKED)
						{
							Yelo::OpenCE::Bots::HscThreadPauseToggle();
							SetLastAction("Hilos HSC: pausa/reanudar conmutado");
							return 0;
						}
						if(id == ID_BTN_HSC_STOP && code == BN_CLICKED)
						{
							Yelo::OpenCE::Bots::HscThreadStopAll();
							Yelo::OpenCE::Bots::LuaBridge::ForceCamoClear();
							if(g_last_target_count > 0)
							{
								std::string restore;
								for(int t = 0; t < g_last_target_count; t++)
								{
									for(int i = 0; i < 8; i++)
									{
										char line[256];
										_snprintf_s(line, sizeof(line), _TRUNCATE,
											"(unit_suspended (unit (list_get (ai_actors \"%s\") %d)) false)\n",
											g_last_targets[t], i);
										restore += line;
									}
								}
								Yelo::OpenCE::Bots::HscThreadStartText(
									restore.c_str(), "", "Restaurar Levitacion");
								g_last_target_count = 0;
							}
							SetLastAction("Hilos HSC detenidos, camuflaje forzado liberado, levitacion restaurada");
							return 0;
						}
						if(id == ID_BTN_CLEAN_DEBRIS && code == BN_CLICKED)
						{
							Yelo::OpenCE::Bots::CleanBattlefieldDebris();
							SetLastAction("Limpieza de cadáveres y armas sueltas encolada para el proximo tick");
							return 0;
						}
						if(id == ID_BTN_HSC_RELOAD && code == BN_CLICKED)
						{
							ReloadHscFiles();
							SetLastAction("Lista de .hsc recargada");
							UpdateStatus();
							return 0;
						}
						if(id == ID_BTN_SCR_WAKE && code == BN_CLICKED)
						{
							RunSelectedScenarioScript(true);
							return 0;
						}
						if(id == ID_BTN_SCR_RUN && code == BN_CLICKED)
						{
							RunSelectedScenarioScript(false);
							return 0;
						}
						if(id == ID_BTN_SCR_RELOAD && code == BN_CLICKED)
						{
							RefreshScenarioScripts(true);
							SetLastAction("Scripts del .scenario recargados");
							UpdateStatus();
							return 0;
						}
						break;
					}
					case WM_NOTIFY:
					{
						NMHDR* header = reinterpret_cast<NMHDR*>(lparam);
						if(!header)
							break;
						if(header->idFrom == ID_LV_ENC && header->code == LVN_ITEMCHANGED)
						{
							if(g_refreshing)
								return 0;
							NMLISTVIEW* item = reinterpret_cast<NMLISTVIEW*>(lparam);
							if(item->iItem < 0 || item->iItem >= g_enc_row_count)
								return 0;
							if((item->uChanged & LVIF_STATE) == 0)
								return 0;
							const int old_state = (item->uOldState & LVIS_STATEIMAGEMASK) >> 12;
							const int new_state = (item->uNewState & LVIS_STATEIMAGEMASK) >> 12;
							if(old_state == new_state)
								return 0;
							s_enc_row& row = g_enc_rows[item->iItem];
							row.checked = (new_state == 2);
							if(!row.checked && item->iItem < k_max_enc_rows)
							{
								g_auto_done[item->iItem] = false;
								g_auto_enter_tick[item->iItem] = -1;
							}
							char target[80], expr[160];
							SquadTarget(row, target, sizeof(target));
							_snprintf_s(expr, sizeof(expr), _TRUNCATE,
								"(%s \"%s\")", row.checked ? "ai_place" : "ai_erase", target);
							EnqueueHsc(expr);
							UpdateEncRowText(item->iItem);
							g_refreshing = true;
							int other = -1;
							while((other = ListView_GetNextItem(g_lvEnc, other, LVNI_SELECTED)) >= 0)
							{
								if(other == item->iItem || other >= g_enc_row_count)
									continue;
								s_enc_row& srow = g_enc_rows[other];
								srow.checked = row.checked;
								char starget[80], sexpr[160];
								SquadTarget(srow, starget, sizeof(starget));
								_snprintf_s(sexpr, sizeof(sexpr), _TRUNCATE,
									"(%s \"%s\")", srow.checked ? "ai_place" : "ai_erase", starget);
								EnqueueHsc(sexpr);
								UpdateEncRowText(other);
							}
							g_refreshing = false;
							UpdateStatus();
							return 0;
						}
						if(header->idFrom == ID_LV_OBJ && header->code == LVN_ITEMCHANGED)
						{
							if(g_refreshing)
								return 0;
							NMLISTVIEW* item = reinterpret_cast<NMLISTVIEW*>(lparam);
							if(item->iItem < 0 || item->iItem >= g_obj_row_count)
								return 0;
							if((item->uChanged & LVIF_STATE) == 0)
								return 0;
							const int old_state = (item->uOldState & LVIS_STATEIMAGEMASK) >> 12;
							const int new_state = (item->uNewState & LVIS_STATEIMAGEMASK) >> 12;
							if(old_state == new_state)
								return 0;
							s_obj_row& row = g_obj_rows[item->iItem];
							row.checked = (new_state == 2);
							char expr[160];
							_snprintf_s(expr, sizeof(expr), _TRUNCATE,
								"(%s \"%s\")",
								row.checked ? "object_create" : "object_destroy", row.name);
							EnqueueHsc(expr);
							ListView_SetItemText(g_lvObj, item->iItem, 3,
								const_cast<char*>(ObjStateText(row)));
							g_refreshing = true;
							int other = -1;
							while((other = ListView_GetNextItem(g_lvObj, other, LVNI_SELECTED)) >= 0)
							{
								if(other == item->iItem || other >= g_obj_row_count)
									continue;
								s_obj_row& orow = g_obj_rows[other];
								orow.checked = row.checked;
								char oexpr[160];
								_snprintf_s(oexpr, sizeof(oexpr), _TRUNCATE,
									"(%s \"%s\")",
									orow.checked ? "object_create" : "object_destroy", orow.name);
								EnqueueHsc(oexpr);
								ListView_SetItemText(g_lvObj, other, 3,
									const_cast<char*>(ObjStateText(orow)));
							}
							g_refreshing = false;
							UpdateStatus();
							return 0;
						}
						break;
					}
					case WM_CTLCOLORSTATIC:
						return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
					default:
						break;
					}
					return DefWindowProcA(hwnd, message, wparam, lparam);
				}

				static void AddColumn(HWND list, int index, const char* text, int width)
				{
					LVCOLUMNA column;
					memset(&column, 0, sizeof(column));
					column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
					column.iSubItem = index;
					column.pszText = const_cast<char*>(text);
					column.cx = width;
					ListView_InsertColumn(list, index, &column);
				}

				static void CreateMasterWindow()
				{
					INITCOMMONCONTROLSEX icc;
					icc.dwSize = sizeof(icc);
					icc.dwICC = ICC_LISTVIEW_CLASSES;
					InitCommonControlsEx(&icc);

					WNDCLASSEXA wc;
					memset(&wc, 0, sizeof(wc));
					wc.cbSize = sizeof(wc);
					wc.lpfnWndProc = MasterWndProc;
					wc.hInstance = GetModuleHandleA(nullptr);
					wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
					wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
					wc.lpszClassName = "OpenCE_MasterWindowClass";
					if(!RegisterClassExA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
						return;

					g_hwnd = CreateWindowExA(WS_EX_TOOLWINDOW, "OpenCE_MasterWindowClass",
						"OpenCE Master Window - Encounters / Sapien Objects / HSC",
						WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
						CW_USEDEFAULT, CW_USEDEFAULT, 860, 775,
						nullptr, nullptr, GetModuleHandleA(nullptr), nullptr);
					if(!g_hwnd)
						return;

					HFONT font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

					g_tab_buttons[0] = CreateControl("BUTTON", "Encounters & Squads",
						BS_PUSHBUTTON, 0, 8, 8, 210, 26, ID_TAB_ENC, -1);
					g_tab_buttons[1] = CreateControl("BUTTON", "Objetos Sapien",
						BS_PUSHBUTTON, 0, 222, 8, 210, 26, ID_TAB_OBJ, -1);
					g_tab_buttons[2] = CreateControl("BUTTON", "Consola HSC & Scripts",
						BS_PUSHBUTTON, 0, 436, 8, 210, 26, ID_TAB_CON, -1);

					/* Panel 0: encounters & squads */
					g_lvEnc = CreateControl(WC_LISTVIEWA, "",
						LVS_REPORT | LVS_SHOWSELALWAYS, WS_EX_CLIENTEDGE,
						8, 44, 808, 320, ID_LV_ENC, 0);
					if(g_lvEnc)
					{
						ListView_SetExtendedListViewStyle(g_lvEnc,
							LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
						AddColumn(g_lvEnc, 0, "Encounter", 170);
						AddColumn(g_lvEnc, 1, "Squad", 170);
						AddColumn(g_lvEnc, 2, "Script .lua", 250);
						AddColumn(g_lvEnc, 3, "Estado", 190);
					}
					CreateControl("STATIC", "Native script .lua por squad (bots\\native_scripts):",
						SS_LEFT, 0, 8, 380, 300, 20, 0, 0);
					g_cbScript = CreateControl("COMBOBOX", "",
						CBS_DROPDOWNLIST | WS_VSCROLL, 0, 172, 376, 260, 200, ID_CB_SCRIPT, 0);
					CreateControl("BUTTON", "Asignar script",
						BS_PUSHBUTTON, 0, 442, 376, 130, 26, ID_BTN_ASSIGN, 0);
					CreateControl("STATIC", "Trigger Volume (opcional):",
						SS_LEFT, 0, 582, 356, 220, 20, 0, 0);
					g_cbVolume = CreateControl("COMBOBOX", "",
						CBS_DROPDOWNLIST | WS_VSCROLL, 0, 582, 376, 220, 200, ID_CB_VOLUME, 0);
					CreateControl("BUTTON", "Ejecutar Lua y Descongelar",
						BS_PUSHBUTTON, 0, 582, 418, 220, 28, ID_BTN_RUN_THAW, 0);
					CreateControl("BUTTON", "Freeze / Wake (ai_braindead)",
						BS_PUSHBUTTON, 0, 8, 418, 240, 28, ID_BTN_FREEZE, 0);
					CreateControl("BUTTON", "Recargar catalogo",
						BS_PUSHBUTTON, 0, 258, 418, 150, 28, ID_BTN_ENC_REFRESH, 0);
					g_cbEncPreset = CreateControl("COMBOBOX", "",
						CBS_DROPDOWNLIST | WS_VSCROLL, 0, 412, 418, 160, 180,
						ID_CB_ENC_PRESET, 0);
					FillPresetCombo(g_cbEncPreset);
					CreateControl("BUTTON", "Ejecutar Preset HSC",
						BS_PUSHBUTTON, 0, 412, 448, 160, 28, ID_BTN_ENC_PRESET_RUN, 0);
					CreateControl("STATIC",
						"Marcar = (ai_place \"enc/squad\")  |  Desmarcar = (ai_erase \"enc/squad\"). "
						"Selecciona una fila para asignar script o Freeze/Wake.",
						SS_LEFT, 0, 8, 460, 808, 40, 0, 0);
					g_btnAutoSpawn = CreateControl("BUTTON",
						"Auto-Spawn + Batalla al pisar Trigger Volume",
						BS_AUTOCHECKBOX, 0, 8, 502, 360, 24, ID_BTN_AUTO_SPAWN, 0);

					/* Panel 1: Sapien objects */
					g_lvObj = CreateControl(WC_LISTVIEWA, "",
						LVS_REPORT | LVS_SHOWSELALWAYS, WS_EX_CLIENTEDGE,
						8, 44, 808, 440, ID_LV_OBJ, 1);
					if(g_lvObj)
					{
						ListView_SetExtendedListViewStyle(g_lvObj,
							LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
						AddColumn(g_lvObj, 0, "Object name", 380);
						AddColumn(g_lvObj, 1, "Tipo", 160);
						AddColumn(g_lvObj, 2, "Type", 80);
						AddColumn(g_lvObj, 3, "Estado", 160);
					}
					CreateControl("BUTTON", "Recargar catalogo Sapien",
						BS_PUSHBUTTON, 0, 8, 500, 200, 28, ID_BTN_OBJ_REFRESH, 1);
					g_cbObjFilter = CreateControl("COMBOBOX", "",
						CBS_DROPDOWNLIST | WS_VSCROLL, 0, 620, 500, 190, 180,
						ID_CB_OBJ_FILTER, 1);
					if(g_cbObjFilter)
					{
						static const char* kinds[] = { "(all)", "biped", "vehicle",
							"weapon", "equipment", "scenery", "machine" };
						for(int k = 0; k < 7; k++)
							SendMessageA(g_cbObjFilter, CB_ADDSTRING, 0,
								reinterpret_cast<LPARAM>(kinds[k]));
						SendMessageA(g_cbObjFilter, CB_SETCURSEL, 0, 0);
					}
					CreateControl("STATIC",
						"Marcar = (object_create \"nombre\")  |  Desmarcar = (object_destroy \"nombre\")",
						SS_LEFT, 0, 220, 505, 590, 22, 0, 1);

					/* Panel 2: HSC console & scripts */
					CreateControl("STATIC", "Expresion HaloScript:",
						SS_LEFT, 0, 8, 44, 300, 18, 0, 2);
					g_edHsc = CreateControl("EDIT", "",
						ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 8, 64, 520, 24, ID_ED_HSC, 2);
					CreateControl("BUTTON", "Ejecutar HSC",
						BS_PUSHBUTTON, 0, 536, 62, 130, 28, ID_BTN_HSC_EXEC, 2);
					CreateControl("STATIC", "Bloques .hsc (bots\\hsc_scripts\\ y data\\levels\\<mapa>\\scripts\\):",
						SS_LEFT, 0, 8, 100, 500, 18, 0, 2);
					g_lbHsc = CreateControl("LISTBOX", "",
						LBS_NOTIFY | WS_VSCROLL | WS_BORDER, 0,
						8, 120, 400, 160, ID_LB_HSC, 2);
					CreateControl("BUTTON", "Cargar y ejecutar .hsc",
						BS_PUSHBUTTON, 0, 416, 120, 190, 28, ID_BTN_HSC_RUN, 2);
					CreateControl("BUTTON", "Recargar lista .hsc",
						BS_PUSHBUTTON, 0, 416, 158, 190, 28, ID_BTN_HSC_RELOAD, 2);
					CreateControl("STATIC", "Presets HSC inmediatos:",
						SS_LEFT, 0, 416, 230, 190, 18, 0, 2);
					g_cbHscPreset = CreateControl("COMBOBOX", "",
						CBS_DROPDOWNLIST | WS_VSCROLL, 0, 416, 250, 190, 180,
						ID_CB_HSC_PRESET, 2);
					FillPresetCombo(g_cbHscPreset);
					CreateControl("BUTTON", "Ejecutar Preset",
						BS_PUSHBUTTON, 0, 416, 280, 190, 28, ID_BTN_HSC_PRESET_RUN, 2);
					CreateControl("BUTTON", "Pausar / Reanudar Hilos",
						BS_PUSHBUTTON, 0, 416, 312, 190, 28, ID_BTN_HSC_PAUSE, 2);
					CreateControl("BUTTON", "Detener Todo",
						BS_PUSHBUTTON, 0, 416, 344, 190, 28, ID_BTN_HSC_STOP, 2);
					CreateControl("BUTTON", "Limpiar Cadáveres y Armas Sueltas",
						BS_PUSHBUTTON, 0, 620, 344, 216, 28, ID_BTN_CLEAN_DEBRIS, 2);
					CreateControl("BUTTON", "Recargar scripts .scenario",
						BS_PUSHBUTTON, 0, 416, 196, 190, 28, ID_BTN_SCR_RELOAD, 2);
					CreateControl("STATIC", "Scripts del .scenario:",
						SS_LEFT, 0, 620, 100, 200, 18, 0, 2);
					g_lbScr = CreateControl("LISTBOX", "",
						LBS_NOTIFY | WS_VSCROLL | WS_BORDER, 0,
						620, 120, 216, 190, ID_LB_SCR, 2);
					CreateControl("BUTTON", "Wake",
						BS_PUSHBUTTON, 0, 620, 316, 104, 26, ID_BTN_SCR_WAKE, 2);
					CreateControl("BUTTON", "Run ()",
						BS_PUSHBUTTON, 0, 732, 316, 104, 26, ID_BTN_SCR_RUN, 2);
					CreateControl("STATIC", "Estado de bots aliados y scripts Lua:",
						SS_LEFT, 0, 8, 354, 360, 18, 0, 2);
					g_edStatus = CreateControl("EDIT", "",
						ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL | WS_BORDER,
						0, 8, 376, 808, 250, ID_ED_STATUS, 2);

					for(int i = 0; i < g_all_control_count; i++)
						SendMessageA(g_all_controls[i], WM_SETFONT,
							reinterpret_cast<WPARAM>(font), TRUE);

					RefreshScriptCombo();
					RefreshVolumeCombo();
					ReloadHscFiles();
					ShowPanel(0);
					g_created = true;
				}

				static void RefreshAllLists()
				{
					RefreshScriptCombo();
					RefreshVolumeCombo();
					ReloadHscFiles();
					RefreshScenarioScripts(true);
					RefreshEncounterList(true);
					RefreshObjectList(true);
					CopyText(g_last_map, sizeof(g_last_map), LuaBridge::CurrentMapName());
				}

				void Initialize()
				{
					g_created = false;
					g_open = false;
					g_enc_row_count = 0;
					g_obj_row_count = 0;
					g_assignment_count = 0;
					g_hsc_file_count = 0;
					g_scr_count = 0;
					g_enc_sig[0] = 0;
					g_obj_sig[0] = 0;
					g_scr_sig[0] = 0;
					g_last_map[0] = 0;
					g_all_control_count = 0;
					g_last_status_ms = 0;
					CopyText(g_last_action, sizeof(g_last_action), "Listo.");
				}

				void Dispose()
				{
					if(g_hwnd && IsWindow(g_hwnd))
						DestroyWindow(g_hwnd);
					g_hwnd = nullptr;
					g_created = false;
					g_open = false;
					g_all_control_count = 0;
					g_lvEnc = g_cbScript = g_cbVolume = g_cbObjFilter = g_lvObj = nullptr;
					g_cbHscPreset = g_cbEncPreset = g_btnAutoSpawn = nullptr;
					g_edHsc = g_edStatus = g_lbHsc = g_lbScr = nullptr;
				}

				bool IsOpen()
				{
					return g_open;
				}

				void Toggle()
				{
					if(!g_hwnd)
					{
						if(!g_created)
							CreateMasterWindow();
						if(!g_hwnd)
							return;
					}
					if(!g_open)
					{
						g_open = true;
						RefreshAllLists();
						UpdateStatus();
						ShowWindow(g_hwnd, SW_SHOW);
						SetForegroundWindow(g_hwnd);
						BringWindowToTop(g_hwnd);
						g_last_status_ms = GetTickCount();
					}
					else
					{
						g_open = false;
						ShowWindow(g_hwnd, SW_HIDE);
					}
				}

				void Tick()
				{
					if(!g_created)
						CreateMasterWindow();
					if(!g_hwnd)
						return;
					const bool down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
					if(down && !g_f10_down)
						Toggle();
					g_f10_down = down;
					if(!g_auto_init)
					{
						for(int i = 0; i < k_max_enc_rows; i++)
						{
							g_auto_enter_tick[i] = -1;
							g_auto_done[i] = false;
						}
						g_auto_init = true;
					}
					if(g_btnAutoSpawn && g_lvEnc &&
					   SendMessageA(g_btnAutoSpawn, BM_GETCHECK, 0, 0) == BST_CHECKED)
					{
						const long now = Yelo::blam::game_time_get();
						for(int i = 0; i < g_enc_row_count && i < k_max_enc_rows; i++)
						{
							s_enc_row& row = g_enc_rows[i];
							if(row.checked)
							{
								g_auto_enter_tick[i] = -1;
								continue;
							}
							if(g_auto_done[i])
								continue;
							char volume[128] = {0};
							if(!GetSquadTriggerVolume(row.encounter, row.squad, volume, sizeof(volume)) ||
							   !volume[0])
								continue;
							char target[80] = {0};
							SquadTarget(row, target, sizeof(target));
							if(!target[0])
								continue;
							if(LuaBridge::TestVolumeAnyFriendly(volume))
							{
								if(g_auto_enter_tick[i] < 0)
									g_auto_enter_tick[i] = static_cast<int>(now);
								if(now - g_auto_enter_tick[i] >= 60)
								{
									char expr[160];
									_snprintf_s(expr, sizeof(expr), _TRUNCATE,
										"(ai_place \"%s\")", target);
									EnqueueHsc(expr);
									StartPresetThread(5, target, row.encounter, row.squad);
									row.checked = true;
									g_auto_done[i] = true;
									g_auto_enter_tick[i] = -1;
									g_refreshing = true;
									ListView_SetCheckState(g_lvEnc, i, TRUE);
									g_refreshing = false;
									UpdateEncRowText(i);
									SetLastAction("Auto-Spawn: ai_place + Batalla Inteligente lanzados");
								}
							}
							else
								g_auto_enter_tick[i] = -1;
						}
					}
					if(!g_open)
						return;
					/* refill lists only when the map really changed (not per tick) */
					const char* map = LuaBridge::CurrentMapName();
					if(map && strcmp(map, g_last_map) != 0)
						RefreshAllLists();
					const DWORD now = GetTickCount();
					if(now - g_last_status_ms >= 600)
					{
						g_last_status_ms = now;
						UpdateStatus();
					}
				}
			};
		};
	};
};
