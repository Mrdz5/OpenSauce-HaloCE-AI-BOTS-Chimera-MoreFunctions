/*
 * OpenCE bots -> OpenSauce: the in-game bots menu (F8).
 *
 * GDI panel over the game's window (windowed mode): dark hatched background
 * (the "semi transparent" panel), one line per entry, the selected entry in
 * yellow. The engine and its D3D device are never touched, so the panel
 * cannot disturb rendering or crash the game.
 */
#include "Common/Precompile.hpp"

#include "OpenCE/bots/opence_bots_menu.hpp"
#include "OpenCE/bots/opence_bots_lua.hpp"
#include "OpenCE/bots/opence_bots_map.hpp"	/* §158B: IsMapLoaded() */
#include "OpenCE/bots/opence_lua_bridge.hpp"	/* §156: nav/Forge persistence buttons */

#include <blamlib/Halo1/game/player_structures.hpp>
#include <blamlib/Halo1/game/game_time.hpp>
#include <blamlib/Halo1/game/players.hpp>
#include <blamlib/Halo1/objects/object_structures.hpp>
#include <blamlib/Halo1/objects/objects.hpp>
#include <blamlib/Halo1/render/render.hpp>
#include <blamlib/Halo1/units/unit_structures.hpp>

#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Menu
			{
				/* the fixed entries; the scripts come after them */
				static const int k_entry_bots = 0;
				static const int k_entry_campaign = 1;
				static const int k_entry_skill = 2;
				static const int k_entry_teams = 3;
				static const int k_entry_reload = 4;
				static const int k_entry_nametags = 5;
				static const int k_entry_esp = 6;
				static const int k_entry_ai = 7;
				static const int k_entry_scripts = 8;
				static const int k_entry_save_nav = 9;
				static const int k_entry_export_fmap = 10;
				static const int k_entry_import_fmap = 11;
				static const int k_entry_respawn = 12;
				static const int k_entry_loadout = 13;
				static const int k_entry_apply = 14;
				static const int k_fixed_entries = 15;
				static const int k_maximum_lines = k_fixed_entries + 64;

				/* one row in the main menu opens the dedicated Lua submenu */
				static bool g_scripts_submenu = false;
				static bool g_forge_menu_active = false;   /* §143/§144 F6 panel */
				static HWND g_overlay_hwnd = NULL;
				static HWND g_halo_hwnd = NULL;
				static HWND g_menu_hwnd = NULL;      /* small opaque menu window */
				static unsigned long g_menu_signature = 0; /* redraw on change only */

				static HWND GameWindow();
				static LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
				{
					if(message == WM_ERASEBKGND)
						return 1;                       /* never erase: no flicker */
					if(message == WM_PAINT)
					{
						PAINTSTRUCT paint;
						BeginPaint(hwnd, &paint);
						EndPaint(hwnd, &paint);         /* painting is done by Draw() */
						return 0;
					}
					return DefWindowProcA(hwnd, message, wparam, lparam);
				}

				static bool g_open = false;
				static int g_selected = 0;
				static bool g_key_state[256];
				/* the nametags over the bots (main.cpp's polar WorldToScreen on
				   the live camera of the local player) */
				static bool g_nametags = false;
				/* the ESP boxes (main.cpp's boxes + distance) */
				static bool g_esp = false;
				/* the read-only probe of the local aim */
				static bool g_aim_probe = false;
				/* the aimbot and its lead */
				static bool g_aimbot = false;
				static bool g_lead = false;

				void SetAimbot(bool enabled) { g_aimbot = enabled; }
				bool Aimbot() { return g_aimbot; }
				void SetLead(bool enabled) { g_lead = enabled; }
				bool Lead() { return g_lead; }

				/* the aimbot: the nearest bot inside a 25 degree cone (60 u) is
				   aimed at, with lead when the option is on. The aim is written
				   on the local unit's aiming/looking vectors (the same ones the
				   camera uses) */
				static void ApplyAimbot()
				{
					auto& players = Yelo::Players::Players();
					Yelo::Objects::s_unit_datum* local = nullptr;
					int index;

					if(!g_aimbot || !Map::IsMapLoaded())
						return;

					for(index = 0; index < players.Header.max_datum; index++)
					{
						const auto& player = players.Datums()[index];

						if(player.GetHeader() == 0 || player.local_player_index < 0)
							continue;
						if(player.slave_unit_index.IsNull())
							continue;

						local = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
							player.slave_unit_index);
						break;
					}

					if(!local)
						return;

					{
						float forward[3] = { local->unit.aiming_vector.i,
							local->unit.aiming_vector.j, local->unit.aiming_vector.k };
						const Yelo::Objects::s_object_data* best = nullptr;
						float best_angle = 0.35f;	/* ~20 degrees */
						float best_distance = 0.0f;

						for(index = 0; index < players.Header.max_datum; index++)
						{
							const auto& player = players.Datums()[index];
							const Yelo::Objects::s_object_data* object;
							float dx, dy, dz, distance, dot, angle;

							if(player.GetHeader() == 0 || player.local_player_index >= 0)
								continue;
							if(player.network_player.machine_index < 1 ||
								player.network_player.machine_index > 15)
								continue;
							if(player.slave_unit_index.IsNull())
								continue;

							{
								Yelo::datum_index unit_index = player.slave_unit_index;
								auto& headers = Yelo::Objects::ObjectHeader();

								if(unit_index.index < 0 || unit_index.index >= headers.Header.max_datum)
									continue;
								{
									auto& header = headers.Datums()[unit_index.index];

									if(!header.GetHeader() ||
										static_cast<unsigned short>(header.GetHeader()) !=
										static_cast<unsigned short>(unit_index.salt))
										continue;
									object = reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
								}
							}

							if(!object)
								continue;

							dx = object->position.x - local->object.position.x;
							dy = object->position.y - local->object.position.y;
							dz = object->position.z + 0.65f - local->object.position.z;
							distance = (float)sqrt(dx*dx + dy*dy + dz*dz);

							if(distance < 0.5f || distance > 60.0f)
								continue;

							dot = (dx*forward[0] + dy*forward[1] + dz*forward[2]) / distance;
							angle = (float)acos(dot > 1.0f ? 1.0f : (dot < -1.0f ? -1.0f : dot));

							if(angle < best_angle)
							{
								best_angle = angle;
								best = object;
								best_distance = distance;
							}
						}

						if(!best)
							return;

						{
							float dx = best->position.x - local->object.position.x;
							float dy = best->position.y - local->object.position.y;
							float dz = best->position.z + 0.65f - local->object.position.z;

							if(g_lead)
							{
								/* the target's velocity over the projectile's
								   flight (a conservative 300 wu/s) */
								const float time = best_distance / 300.0f;

								dx += best->transitional_velocity.i * time;
								dy += best->transitional_velocity.j * time;
								dz += best->transitional_velocity.k * time;
							}

							{
								const float length = (float)sqrt(dx*dx + dy*dy + dz*dz);

								if(length > 0.0001f)
								{
									local->unit.aiming_vector.i = dx / length;
									local->unit.aiming_vector.j = dy / length;
									local->unit.aiming_vector.k = dz / length;
									local->unit.looking_vector.i = dx / length;
									local->unit.looking_vector.j = dy / length;
									local->unit.looking_vector.k = dz / length;
								}
							}
						}
					}
				}

				void SetNametags(bool enabled) { g_nametags = enabled; }
				bool Nametags() { return g_nametags; }
				void SetEsp(bool enabled) { g_esp = enabled; }
				bool Esp() { return g_esp; }
				void SetAimProbe(bool enabled) { g_aim_probe = enabled; }
				bool AimProbe() { return g_aim_probe; }

				/* the polar projection of main.cpp (no D3D matrices): the
				   camera at the local unit's head, its looking angles as the
				   view direction, and the screen's own size as the viewport.
				   False when the point is behind the view or out of it. */
				/* the projection over the engine's own render camera (BlamLib's
				   RenderGlobals()->camera: point, forward, up, vertical fov and
				   viewport). Every first/third person and vehicle camera is
				   already applied there, so the overlay follows the game. */
				static bool WorldToScreen(const float* cam, const float* forward, const float* up,
					const float* target, float vertical_fov, int width, int height,
					float* out_x, float* out_y)
				{
					float right[3];
					float length;
					float dx, dy, dz;
					float view_x, view_y, view_z;
					float tan_v, tan_h, scale_y;

					if(width < 1 || height < 1)
						return false;

					/* right = forward x up (Halo is x forward, y left, z up) */
					right[0] = forward[1]*up[2] - forward[2]*up[1];
					right[1] = forward[2]*up[0] - forward[0]*up[2];
					right[2] = forward[0]*up[1] - forward[1]*up[0];
					length = (float)sqrt(right[0]*right[0] + right[1]*right[1] + right[2]*right[2]);
					if(length < 0.0001f)
						return false;
					right[0] /= length; right[1] /= length; right[2] /= length;

					dx = target[0] - cam[0];
					dy = target[1] - cam[1];
					dz = target[2] - cam[2];

					view_x = dx*right[0] + dy*right[1] + dz*right[2];
					view_y = dx*up[0] + dy*up[1] + dz*up[2];
					view_z = dx*forward[0] + dy*forward[1] + dz*forward[2];

					if(view_z < 0.5f)
						return false;	/* behind or on the camera */

					if(!(vertical_fov > 0.05f && vertical_fov < 3.0f))
						vertical_fov = 1.2f;	/* a sane vertical field of view */

					tan_v = (float)tan(vertical_fov * 0.5f);
					tan_h = tan_v * ((float)width / (float)height);
					if((float)fabs(tan_v) < 0.000001f || (float)fabs(tan_h) < 0.000001f)
						return false;

					scale_y = ((float)height * 0.5f) / tan_v;

					*out_x = (float)width * 0.5f + (view_x / view_z) * (((float)width * 0.5f) / tan_h);
					*out_y = (float)height * 0.5f - (view_y / view_z) * scale_y;
					return true;
				}

				/* the bots' names over their heads, with their distance */
				static void DrawNametags()
				{
					static HFONT font = nullptr;
					HWND window;
					HDC dc;
					RECT client;
					auto& players = Yelo::Players::Players();
					float camera[3] = { 0.0f, 0.0f, 0.0f };
					float fov = 0.0f;
					float forward[3] = { 1.0f, 0.0f, 0.0f };
					float up[3] = { 0.0f, 0.0f, 1.0f };
					bool have_camera = false;
					int index;

					/* §158B: nothing of the overlay is read while the engine is
					   still loading a map (the player and object tables are in
					   flux and the game has no camera yet) */
					if(!Map::IsMapLoaded())
						return;

					if(!g_nametags && !g_esp)
						return;

					/* the camera the engine really uses: 0x6474EC (+0x1C is the
					   field of view), with the view direction rebuilt from the
					   local unit: yaw from its object.forward (horizontal) and
					   pitch from looking_angles (the only one that carries it) */
					{
						const float* engine_camera = reinterpret_cast<const float*>(0x6474EC);

						camera[0] = engine_camera[0];
						camera[1] = engine_camera[1];
						camera[2] = engine_camera[2];
						fov = *reinterpret_cast<const float*>(0x6474EC + 0x1C);
						have_camera = fov > 0.05f && fov < 3.0f &&
							(camera[0] != 0.0f || camera[1] != 0.0f || camera[2] != 0.0f);
					}

					if(have_camera)
					{
						for(index = 0; index < players.Header.max_datum; index++)
						{
							const auto& player = players.Datums()[index];

							if(player.GetHeader() == 0 || player.local_player_index < 0)
								continue;
							if(player.slave_unit_index.IsNull())
								continue;

							{
								auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
									player.slave_unit_index);

								if(unit)
								{
									/* the real aim of the frame: aiming_vector. The
									   looking_angles fields are misaligned in this
									   build (they hold aiming x/y), which is what
									   made the overlay lag behind the view */
									forward[0] = unit->unit.aiming_vector.i;
									forward[1] = unit->unit.aiming_vector.j;
									forward[2] = unit->unit.aiming_vector.k;

									{
										const float length = (float)sqrt(
											forward[0]*forward[0] + forward[1]*forward[1] + forward[2]*forward[2]);

										if(length > 0.0001f)
										{
											forward[0] /= length;
											forward[1] /= length;
											forward[2] /= length;
										}

										/* up: the world's z without the component
										   along the view */
										up[0] = -forward[0] * forward[2];
										up[1] = -forward[1] * forward[2];
										up[2] = 1.0f - forward[2] * forward[2];

										{
											const float up_length = (float)sqrt(
												up[0]*up[0] + up[1]*up[1] + up[2]*up[2]);

											if(up_length > 0.0001f)
											{
												up[0] /= up_length;
												up[1] /= up_length;
												up[2] /= up_length;
											}
											else
											{
												up[0] = 0.0f; up[1] = 0.0f; up[2] = 1.0f;
											}
										}
									}
								}
							}
							break;
						}
					}

					if(!have_camera)
						return;

					window = GameWindow();
					if(!window)
						return;

					GetClientRect(window, &client);

					/* a click-through layered window over the game: GDI over
					   the game's own DC is erased by every Present (flicker),
					   this one is composited by Windows and stays put */
					{
						static HWND overlay = NULL;
						static const COLORREF key = RGB(255, 0, 255);

						if(!overlay)
						{
							WNDCLASSA window_class = {};

							window_class.lpfnWndProc = OverlayWndProc;
							window_class.hInstance = GetModuleHandleA(NULL);
							window_class.lpszClassName = "OpenceBotsOverlay";
							RegisterClassA(&window_class);

							overlay = CreateWindowExA(
								WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
								WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
								"OpenceBotsOverlay", "", WS_POPUP,
								0, 0, 10, 10, NULL, NULL, window_class.hInstance, NULL);

							if(overlay)
							{
								g_overlay_hwnd = overlay;
								SetLayeredWindowAttributes(overlay, key, 255, LWA_COLORKEY);
								ShowWindow(overlay, SW_SHOWNOACTIVATE);
							}
						}

						if(overlay)
						{
							static RECT last_place = { -1, -1, -1, -1 };
							POINT origin = { 0, 0 };
							RECT place;

							ClientToScreen(window, &origin);

							place.left = origin.x;
							place.top = origin.y;
							place.right = origin.x + (client.right - client.left);
							place.bottom = origin.y + (client.bottom - client.top);

							/* only move the overlay when it really changed: a
							   SetWindowPos every frame is what made it blink */
							if(place.left != last_place.left || place.top != last_place.top ||
								place.right != last_place.right || place.bottom != last_place.bottom)
							{
								SetWindowPos(overlay, HWND_TOPMOST, place.left, place.top,
									place.right - place.left, place.bottom - place.top,
									SWP_NOACTIVATE | SWP_SHOWWINDOW);
								last_place = place;
							}

							window = overlay;
						}
					}

					dc = GetDC(window);
					if(!dc)
						return;

					/* the transparent background of the overlay */
					{
						HBRUSH background = CreateSolidBrush(RGB(255, 0, 255));
						RECT full = { 0, 0, client.right - client.left, client.bottom - client.top };

						FillRect(dc, &full, background);
						DeleteObject(background);
					}

					if(!font)
						font = CreateFontA(14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
							DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
							DEFAULT_QUALITY, DEFAULT_PITCH, "Consolas");

					SelectObject(dc, font);
					SetBkMode(dc, TRANSPARENT);

					/* the same data goes to a log once a second (the panel is
					   not there to copy from when the game loses focus) */
					static DWORD last_log = 0;
					bool logging = (GetTickCount() - last_log) > 1000;
					FILE* log = nullptr;

					if(logging)
					{
						log = fopen("C:\\HALOCE\\opence_bots_overlay.log", "a");
						if(log)
						{
							last_log = GetTickCount();
							fprintf(log,
								"--- cam %.2f %.2f %.2f | fwd %.3f %.3f %.3f | up %.3f %.3f %.3f | vfov %.3f | viewport %ldx%ld\n",
								camera[0], camera[1], camera[2],
								forward[0], forward[1], forward[2],
								up[0], up[1], up[2], fov,
								(long)(client.right - client.left), (long)(client.bottom - client.top));
						}
					}

					/* (the per-bot debug lines are gone: the overlay log keeps
					   that information, the HUD stays clean) */

					for(index = 0; index < players.Header.max_datum; index++)
					{
						const auto& player = players.Datums()[index];
						const Yelo::Objects::s_object_data* object;
						char name[64];
						char text[96];
						float head[3], screen_x, screen_y;
						float dx, dy, dz, distance;
						COLORREF color;

						if(player.GetHeader() == 0 || player.local_player_index >= 0)
							continue;
						if(player.network_player.machine_index < 1 ||
							player.network_player.machine_index > 15)
							continue;
						if(player.slave_unit_index.IsNull())
							continue;

						object = nullptr;
						{
							Yelo::datum_index unit_index = player.slave_unit_index;
							auto& headers = Yelo::Objects::ObjectHeader();

							if(unit_index.index >= 0 && unit_index.index < headers.Header.max_datum)
							{
								auto& header = headers.Datums()[unit_index.index];

								if(header.GetHeader() &&
									static_cast<unsigned short>(header.GetHeader()) ==
									static_cast<unsigned short>(unit_index.salt))
									object = reinterpret_cast<const Yelo::Objects::s_object_data*>(header.address);
							}
						}

						if(!object)
							continue;

						head[0] = object->position.x;
						head[1] = object->position.y;
						head[2] = object->position.z + 0.65f;

						dx = head[0] - camera[0];
						dy = head[1] - camera[1];
						dz = head[2] - camera[2];
						distance = (float)sqrt(dx*dx + dy*dy + dz*dz);

						if(distance > 60.0f)
							continue;

						if(!WorldToScreen(camera, forward, up, head, fov,
							client.right - client.left, client.bottom - client.top,
							&screen_x, &screen_y))
						{
							if(log)
								fprintf(log, "p%d m%d u0x%08X pos %.2f %.2f %.2f dist %.1f screen BEHIND\n",
									index, static_cast<int>(player.network_player.machine_index),
									static_cast<unsigned>(player.slave_unit_index.handle),
									head[0], head[1], head[2], distance);
							continue;
						}

						if(log)
							fprintf(log, "p%d m%d u0x%08X pos %.2f %.2f %.2f dist %.1f screen %.0f %.0f\n",
								index, static_cast<int>(player.network_player.machine_index),
								static_cast<unsigned>(player.slave_unit_index.handle),
								head[0], head[1], head[2], distance, screen_x, screen_y);

						/* its name (the roster's) and the distance in metres */
						if(player.team_index == 0)		color = RGB(255, 90, 90);
						else if(player.team_index == 1)	color = RGB(110, 160, 255);
						else							color = RGB(235, 235, 235);

						/* main.cpp's ESP: a box round the body (bigger in a
						   vehicle) and the flat distance under it */
						if(g_esp)
						{
							const bool in_vehicle = !object->parent_object_index.IsNull();
							const float box_width = in_vehicle ? 70.0f : 30.0f;
							const float box_height = in_vehicle ? 90.0f : 60.0f;
							const float top = screen_y - (in_vehicle ? 45.0f : 10.0f);
							HPEN pen = CreatePen(PS_SOLID, 2, color);
							HPEN old_pen = static_cast<HPEN>(SelectObject(dc, pen));
							HBRUSH old_brush = static_cast<HBRUSH>(
								SelectObject(dc, GetStockObject(HOLLOW_BRUSH)));

							Rectangle(dc,
								(int)(screen_x - box_width * 0.5f), (int)top,
								(int)(screen_x + box_width * 0.5f), (int)(top + box_height));

							SelectObject(dc, old_brush);
							SelectObject(dc, old_pen);
							DeleteObject(pen);

							{
								const float dx2 = head[0] - camera[0];
								const float dy2 = head[1] - camera[1];

								sprintf(text, "%.0f m", (float)sqrt(dx2*dx2 + dy2*dy2));
							}

							SetTextColor(dc, RGB(0, 0, 0));
							TextOutA(dc, (int)screen_x + 1, (int)screen_y + 31, text, (int)strlen(text));
							SetTextColor(dc, color);
							TextOutA(dc, (int)screen_x, (int)screen_y + 30, text, (int)strlen(text));
						}

						if(g_nametags)
						{
							{
								WideCharToMultiByte(CP_ACP, 0, player.network_player.name, -1,
									name, sizeof(name), NULL, NULL);
								name[sizeof(name) - 1] = 0;
							}
							sprintf(text, "%s %.0fm", name[0] ? name : "bot", distance * 0.33f);

							SetTextColor(dc, RGB(0, 0, 0));
							TextOutA(dc, (int)screen_x + 1, (int)screen_y + 1, text, (int)strlen(text));
							SetTextColor(dc, color);
							TextOutA(dc, (int)screen_x, (int)screen_y, text, (int)strlen(text));
						}
					}

					if(log)
					{
						fflush(log);
						fclose(log);
					}

					ReleaseDC(window, dc);
				}

				/* read-only probe of the local aim: writes the floats of the
				   addresses main.cpp calls the camera, the yaw and the pitch,
				   plus the local unit's own angles, so the aimbot can be built
				   on the ones that really move with the view */
				static void ProbeLocalAim()
				{
					static DWORD last_probe = 0;
					const DWORD now = GetTickCount();
					FILE* log;
					auto& players = Yelo::Players::Players();
					int index;

					if(!g_aim_probe || !Map::IsMapLoaded() || now - last_probe < 1000)
						return;
					last_probe = now;

					log = fopen("C:\\HALOCE\\opence_bots_aim_probe.log", "a");
					if(!log)
						return;

					fprintf(log, "--- probe\n");

					{
						const float* observer = reinterpret_cast<const float*>(0x64758C);
						int i;

						fprintf(log, "observer 0x64758C:");
						for(i = 0; i < 20; i++)
							fprintf(log, " %.3f", observer[i]);
						fprintf(log, "\n");
					}

					{
						const float* camera = reinterpret_cast<const float*>(0x6474EC);
						const float* yaw = reinterpret_cast<const float*>(0x402AD4B8);
						const float* pitch = reinterpret_cast<const float*>(0x402AD4BC);

						fprintf(log, "cam 0x6474EC: %.3f %.3f %.3f fov %.3f\n",
							camera[0], camera[1], camera[2],
							*reinterpret_cast<const float*>(0x6474EC + 0x1C));
						fprintf(log, "yaw 0x402AD4B8: %.4f  pitch 0x402AD4BC: %.4f\n",
							*yaw, *pitch);
					}

					for(index = 0; index < players.Header.max_datum; index++)
					{
						const auto& player = players.Datums()[index];

						if(player.GetHeader() == 0 || player.local_player_index < 0)
							continue;
						if(player.slave_unit_index.IsNull())
							continue;

						{
							auto* unit = Yelo::blam::object_get_and_verify_type<Yelo::Objects::s_unit_datum>(
								player.slave_unit_index);

							if(!unit)
								continue;

							fprintf(log, "local p%d unit0x%08X pos %.2f %.2f %.2f | look yaw %.4f pitch %.4f | fwd %.3f %.3f %.3f | up %.3f %.3f %.3f\n",
								index, static_cast<unsigned>(player.slave_unit_index.handle),
								unit->object.position.x, unit->object.position.y, unit->object.position.z,
								unit->unit.looking_angles.yaw, unit->unit.looking_angles.pitch,
								unit->object.forward.i, unit->object.forward.j, unit->object.forward.k,
								unit->object.up.i, unit->object.up.j, unit->object.up.k);
							fprintf(log, "  aiming %.3f %.3f %.3f | aiming_vel %.3f %.3f %.3f | looking %.3f %.3f %.3f\n",
								unit->unit.aiming_vector.i, unit->unit.aiming_vector.j, unit->unit.aiming_vector.k,
								unit->unit.aiming_velocity.i, unit->unit.aiming_velocity.j, unit->unit.aiming_velocity.k,
								unit->unit.looking_vector.i, unit->unit.looking_vector.j, unit->unit.looking_vector.k);
						}
						break;
					}

					fflush(log);
					fclose(log);
				}

				static bool KeyDownEdge(int key)
				{
					const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
					const bool edge = down && !g_key_state[key];

					g_key_state[key] = down;
					return edge;
				}

				bool IsOpen()
				{
					return g_open;
				}

				void Initialize()
				{
					g_open = false;
					g_selected = 0;
					for(int index = 0; index < 256; index++)
						g_key_state[index] = false;
				}

				void Dispose()
				{
					g_open = false;
				}

				/* the lines of the panel, one per entry */
				static HWND GameWindow()
				{
					if(!g_halo_hwnd || !IsWindow(g_halo_hwnd))
						g_halo_hwnd = FindWindowA("Halo", NULL);
					if(g_halo_hwnd && !IsIconic(g_halo_hwnd))
						return g_halo_hwnd;
					return GetForegroundWindow();
				}

				static int LineCount()
				{
					if(g_scripts_submenu)
						return Lua::ScriptCount() + 1;  /* + "< Volver ]" */
					return k_fixed_entries;
				}

				static void Activate(int entry, int direction)
				{
					if(g_scripts_submenu)
					{
						if(entry >= Lua::ScriptCount())
						{
							g_scripts_submenu = false;
							g_selected = k_entry_scripts;
							return;
						}
						char name[64];
						bool enabled = true;
						if(!Lua::GetScriptEntry(entry, name, sizeof(name), &enabled))
							return;
						Lua::SetScriptEnabled(name, !enabled);
						Lua::Reload();
						return;
					}

					if(entry == k_entry_ai)
					{
						int mode = MenuHost::CampaignAiMode();
						mode += (direction >= 0) ? 1 : 2;
						mode %= 3;
						MenuHost::SetCampaignAiMode(mode);
						return;
					}

					if(entry == k_entry_scripts)
					{
						if(direction > 0)
						{
							g_scripts_submenu = true;
							g_selected = 0;
						}
						return;
					}

					if(entry == k_entry_save_nav || entry == k_entry_export_fmap ||
					   entry == k_entry_import_fmap)
					{
						/* Lua::OnTick consumes the request and calls the
						   script's opence_nav_save / opence_forge_export /
						   opence_forge_import callback */
						LuaBridge::RequestAction(entry == k_entry_save_nav ? 1 :
						                         entry == k_entry_export_fmap ? 2 : 3);
						return;
					}

					if(entry == k_entry_respawn)
					{
						int index = MenuHost::RespawnTimeIndex() + direction;
						if(index < 0) index = 3;
						if(index > 3) index = 0;
						MenuHost::SetRespawnTimeIndex(index);
						return;
					}

					if(entry == k_entry_loadout)
					{
						int index = MenuHost::LoadoutIndex() + direction;
						if(index < 0) index = 4;
						if(index > 4) index = 0;
						MenuHost::SetLoadoutIndex(index);
						return;
					}

					if(entry == k_entry_apply)
					{
						MenuHost::ApplyLoadoutNow();
						return;
					}

					if(entry == k_entry_bots || entry == k_entry_campaign)
					{
						const bool campaign = MenuHost::IsCampaign();

						/* each row only edits its own mode */
						if(entry == k_entry_bots && campaign)
							return;
						if(entry == k_entry_campaign && !campaign)
							return;

						int count = MenuHost::BotCount();

						count += direction;
						if(count < 0) count = 0;
						if(count > 15) count = 15;
						MenuHost::SetBotCount(count);
						return;
					}

					if(entry == k_entry_skill)
					{
						int index = MenuHost::SkillIndex() + direction;

						if(index < 0) index = 3;
						if(index > 3) index = 0;
						MenuHost::SetSkillIndex(index);
						return;
					}

					if(entry == k_entry_teams)
					{
						int index = MenuHost::TeamsIndex() + direction;

						if(index < 0) index = 3;
						if(index > 3) index = 0;
						MenuHost::SetTeamsIndex(index);
						return;
					}

					if(entry == k_entry_reload)
					{
						Lua::Reload();
						return;
					}

					if(entry == k_entry_nametags)
					{
						g_nametags = !g_nametags;
						return;
					}

					if(entry == k_entry_esp)
					{
						g_esp = !g_esp;
						return;
					}

					/* a script's switch */
					{
						const int script = entry - k_fixed_entries;
						char name[64];
						bool enabled = true;

						if(!Lua::GetScriptEntry(script, name, sizeof(name), &enabled))
							return;

						Lua::SetScriptEnabled(name, !enabled);
						Lua::Reload();
					}
				}

				static unsigned long MenuSignature(const char* const* lines,
				    const char* const* values, int count)
				{
					unsigned long hash = 2166136261UL ^ static_cast<unsigned long>(g_selected) ^
					                     (g_scripts_submenu ? 0x9E3779B9UL : 0UL);
					for(int i = 0; i < count; i++)
					{
						const char* a = lines[i] ? lines[i] : "";
						const char* b = values[i] ? values[i] : "";
						for(const char* p = a; *p; p++) hash = (hash ^ *p) * 16777619UL;
						for(const char* p = b; *p; p++) hash = (hash ^ *p) * 16777619UL;
					}
					return hash;
				}

				static void Draw(const char* const* lines, const char* const* values, int count)
				{
					/* the overlay stays visible while the game window exists,
					   even when another window has the focus (clean captures) */
					/* small opaque popup sized to the panel itself: no magenta
					   colour key over the whole screen, nothing to flicker */
					HWND game = GameWindow();
					if(!game || IsIconic(game))
						return;
					if(!g_menu_hwnd || !IsWindow(g_menu_hwnd))
					{
						WNDCLASSA wc = {};
						wc.lpfnWndProc = OverlayWndProc;
						wc.hInstance = GetModuleHandleA(NULL);
						wc.lpszClassName = "OpenceBotsMenu";
						RegisterClassA(&wc);
						g_menu_hwnd = CreateWindowExA(
							WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
							"OpenceBotsMenu", "", WS_POPUP,
							0, 0, 10, 10, game, NULL, wc.hInstance, NULL);
						if(g_menu_hwnd)
							ShowWindow(g_menu_hwnd, SW_SHOWNOACTIVATE);
					}
					if(!g_menu_hwnd)
						return;
					{
						const int width = 460;
						const int line_height = 22;
						const int height = 34 + line_height * count;
						POINT origin = { 0, 0 };
						RECT place;
						ClientToScreen(game, &origin);
						place.left = origin.x + 60;
						place.top = origin.y + 60;
						place.right = place.left + width;
						place.bottom = place.top + height;
						static RECT last_menu_place = { -1, -1, -1, -1 };
						if(memcmp(&place, &last_menu_place, sizeof(place)) != 0)
						{
							SetWindowPos(g_menu_hwnd, HWND_TOPMOST, place.left, place.top,
							             width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
							last_menu_place = place;
						}
					}
					HWND window = g_menu_hwnd;
					HDC screen_dc;
					HDC dc;
					HBITMAP bitmap;
					HBITMAP old_bitmap;
					RECT client;
					RECT panel;
					HBRUSH brush;
					HBRUSH old_brush;
					HFONT font;
					HFONT old_font;
					const int line_height = 22;
					const int width = 460;
					const int x = 0;   /* the popup itself is already at (60,60) */
					const int y = 0;
					int index;

					if(!window)
						return;

					screen_dc = GetDC(window);
					if(!screen_dc)
						return;

					GetClientRect(window, &client);

					/* double buffering: everything is painted on a bitmap in
					   memory and blitted in one shot, so nothing flickers */
					dc = CreateCompatibleDC(screen_dc);
					bitmap = CreateCompatibleBitmap(screen_dc,
					                                client.right > 0 ? client.right : 800,
					                                client.bottom > 0 ? client.bottom : 600);
					if(!dc || !bitmap)
					{
						if(dc) DeleteDC(dc);
						if(bitmap) DeleteObject(bitmap);
						ReleaseDC(window, screen_dc);
						return;
					}
					old_bitmap = static_cast<HBITMAP>(SelectObject(dc, bitmap));
					/* the window is exactly the panel: no colour key needed */

					panel.left = x;
					panel.top = y;
					panel.right = x + width;
					panel.bottom = y + 34 + line_height * count;

					/* the panel: a dark hatch (the see-through look) */
					brush = CreateHatchBrush(HS_DIAGCROSS, RGB(24, 24, 30));
					old_brush = static_cast<HBRUSH>(SelectObject(dc, brush));
					SetBkColor(dc, RGB(12, 14, 20));
					FillRect(dc, &panel, brush);
					SelectObject(dc, old_brush);
					DeleteObject(brush);

					/* the border */
					{
						HPEN pen = CreatePen(PS_SOLID, 1, RGB(90, 160, 220));
						HPEN old_pen = static_cast<HPEN>(SelectObject(dc, pen));

						MoveToEx(dc, panel.left, panel.top, NULL);
						LineTo(dc, panel.right, panel.top);
						LineTo(dc, panel.right, panel.bottom);
						LineTo(dc, panel.left, panel.bottom);
						LineTo(dc, panel.left, panel.top);

						SelectObject(dc, old_pen);
						DeleteObject(pen);
					}

					font = CreateFontA(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
						DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
						DEFAULT_QUALITY, DEFAULT_PITCH, "Consolas");
					old_font = static_cast<HFONT>(SelectObject(dc, font));
					SetBkMode(dc, TRANSPARENT);

					SetTextColor(dc, RGB(160, 210, 255));
					{
						const char* header = g_forge_menu_active
						    ? "OpenCE Forge & AI Director - F6 close, arrows, Enter"
						    : (g_scripts_submenu
						        ? "Lua Scripts - Enter toggle, Backspace return"
						        : "OpenCE bots - F8 close, arrows, Enter");
						TextOutA(dc, x + 12, y + 8, header, static_cast<int>(strlen(header)));
					}

					for(index = 0; index < count; index++)
					{
						char line[160];
						const bool selected = index == g_selected;

						sprintf(line, "%s %-30s %s",
							selected ? ">" : " ",
							lines[index] ? lines[index] : "",
							values[index] ? values[index] : "");

						SetTextColor(dc, selected ? RGB(255, 230, 120) : RGB(225, 228, 232));
						TextOutA(dc, x + 12, y + 30 + index * line_height, line, (int)strlen(line));
					}

					SelectObject(dc, old_font);
					DeleteObject(font);

					/* one visible blit, no erase, no flicker */
					BitBlt(screen_dc, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
					SelectObject(dc, old_bitmap);
					DeleteObject(bitmap);
					DeleteDC(dc);
					ReleaseDC(window, screen_dc);
				}

				/* §143: second menu (F6), same double-buffered Draw() */
				static bool g_forge_open = false;
				static int g_forge_selected = 0;
				static int g_forge_submenu = 0;   /* §158: 0 palette, 1 transform, 2 maps */
				static int g_forge_category = 0;
				static int g_forge_item = 0;
				static int g_forge_biped = 0;
				static bool g_forge_ally = true;
				static int g_grid_index = 3;      /* default 1.00 u */
				static int g_angle_index = 2;      /* default 15° */
				static int g_speed_index = 1;      /* default Normal */
				static char g_presets[32][64] = {};
				static int g_preset_count = 0;
				static int g_preset_index = 0;

				static void ScanPresets()
				{
					g_preset_count = 0;
					const char* core = LuaBridge::ForgeCorePath();
					char folder[MAX_PATH] = {};
					char pattern[MAX_PATH] = {};
					if(core && core[0])
					{
						strncpy_s(folder, core, MAX_PATH - 1);
						char* slash = strrchr(folder, '\\');
						if(slash) slash[1] = 0;
						strcat_s(folder, "..\\forge_presets");
					}
					else
						strcpy_s(folder, "bots\\forge_presets");
					sprintf_s(pattern, "%s\\*.lua", folder);
					WIN32_FIND_DATAA found;
					HANDLE search = FindFirstFileA(pattern, &found);
					if(search != INVALID_HANDLE_VALUE)
					{
						do
						{
							if(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
								continue;
							if(g_preset_count >= 32)
								break;
							strncpy_s(g_presets[g_preset_count], found.cFileName, 63);
							g_preset_count++;
						} while(FindNextFileA(search, &found));
						FindClose(search);
					}
					sprintf_s(pattern, "%s\\*.json", folder);
					search = FindFirstFileA(pattern, &found);
					if(search != INVALID_HANDLE_VALUE)
					{
						do
						{
							if(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
								continue;
							if(g_preset_count >= 32)
								break;
							strncpy_s(g_presets[g_preset_count], found.cFileName, 63);
							g_preset_count++;
						} while(FindNextFileA(search, &found));
						FindClose(search);
					}
					if(g_preset_index >= g_preset_count)
						g_preset_index = 0;
				}

				static void ForgeTick()
				{
					if(KeyDownEdge(VK_F6) || KeyDownEdge(VK_ESCAPE))
					{
						g_forge_open = false;
						g_menu_signature = 0;
						if(g_menu_hwnd) ShowWindow(g_menu_hwnd, SW_HIDE);
						return;
					}
					/* §158J: the submenu can change further down (Tab, or Enter on
					   its own row), so the count is not const: it is recomputed
					   after the input handling, before clamping and before the
					   signature/Draw use it */
					int count = (g_forge_submenu == 0) ? 16 :
					            (g_forge_submenu == 1) ? 12 : 10;
					if(g_forge_selected < 0) g_forge_selected = 0;
					if(g_forge_selected >= count) g_forge_selected = count - 1;
					if(KeyDownEdge(VK_TAB))
					{
						g_forge_submenu = (g_forge_submenu + 1) % 3;
						g_forge_selected = 0;
						g_menu_signature = 0;
					}
					if(KeyDownEdge(VK_UP)) g_forge_selected = (g_forge_selected + count - 1) % count;
					if(KeyDownEdge(VK_DOWN)) g_forge_selected = (g_forge_selected + 1) % count;

					const bool left = KeyDownEdge(VK_LEFT);
					const bool right = KeyDownEdge(VK_RIGHT);
					const int direction = right ? 1 : -1;
					const bool change = left || right;
					const char* categories[5] = {
						"Scenery", "Vehicles", "Weapons", "Equipment", "Bipeds"
					};
					const char* grid_names[5] = { "Off", "0.10 u", "0.25 u", "0.50 u", "1.00 u" };
					const char* angle_names[5] = { "Off", "5°", "15°", "45°", "90°" };
					const char* speed_names[3] = { "Fine", "Normal", "Fast" };
					const char* submenu_names[3] = {
						"1 Palette/Spawn", "2 Transform/Precision", "3 .fmap/Presets"
					};
					const int item_count = MenuHost::ForgeItemCount(g_forge_category);

					if(g_forge_selected == 0 && change)
					{
						g_forge_submenu = (g_forge_submenu + (right ? 1 : 2)) % 3;
						g_forge_selected = 0;
					}

					/* §158J: the submenu may have changed above (Tab or this row):
					   recompute the row count so the line table, the clamp and the
					   signature never walk past the entries the new submenu fills */
					count = (g_forge_submenu == 0) ? 16 :
					        (g_forge_submenu == 1) ? 12 : 10;
					if(g_forge_selected >= count) g_forge_selected = count - 1;
					if(g_forge_selected < 0) g_forge_selected = 0;
					if(g_forge_submenu == 0)
					{
						if(g_forge_selected == 2 && change)
						{
							g_forge_category = (g_forge_category + direction + 5) % 5;
							g_forge_item = 0;
						}
						if(g_forge_selected == 3 && change && item_count > 0)
							g_forge_item = (g_forge_item + direction + item_count) % item_count;
						if(g_forge_selected == 10 && change)
						{
							const int n = MenuHost::ForgeNativeBipedCount();
							if(n > 0) g_forge_biped = (g_forge_biped + direction + n) % n;
						}
						if(g_forge_selected == 11 && change)
							g_forge_ally = !g_forge_ally;
						if(g_forge_selected == 13 && change)
							MenuHost::ForgeSetCampaignBots(MenuHost::ForgeCampaignBots() + direction);
					}
					else if(g_forge_submenu == 1)
					{
						if(g_forge_selected == 1 && change)
							g_grid_index = (g_grid_index + direction + 5) % 5;
						if(g_forge_selected == 2 && change)
							g_angle_index = (g_angle_index + direction + 5) % 5;
						if(g_forge_selected == 3 && change)
							g_speed_index = (g_speed_index + direction + 3) % 3;
					}
					else
					{
						if(g_preset_count <= 0) ScanPresets();
						if(g_forge_selected == 5 && change && g_preset_count > 0)
							g_preset_index = (g_preset_index + direction + g_preset_count) % g_preset_count;
					}

					if(KeyDownEdge(VK_RETURN))
					{
						if(g_forge_submenu == 0)
						{
							switch(g_forge_selected)
							{
							case 1: MenuHost::SetForgeActive(!MenuHost::ForgeActive()); break;
							case 4:
								if(MenuHost::ForgeSpawn(g_forge_category, g_forge_item))
									Lua::ForgeStoreCall("forge_dispatch", "SYNC", 0);
								break;
							case 5: Lua::ForgeStoreCall("forge_dispatch", "CLONE", 0); break;
							case 6:
								if(MenuHost::ForgeGrabAimed())
									Lua::ForgeStoreCall("forge_dispatch", "SYNC", 0);
								break;
							case 7:
								if(MenuHost::ForgeDeleteAimed())
									Lua::ForgeStoreCall("forge_dispatch", "SYNC", 0);
								break;
							case 8: MenuHost::ForgeDuplicateAI(); break;
							case 9: MenuHost::ForgeClearAI(); break;
							case 12: MenuHost::ForgeSpawnBiped(g_forge_biped, g_forge_ally); break;
							case 14: MenuHost::ForgeRestoreAI(); break;
							default: break;
							}
						}
						else if(g_forge_submenu == 1)
						{
							switch(g_forge_selected)
							{
							case 4:
								if(MenuHost::ForgeGrabAimed())
									Lua::ForgeStoreCall("forge_dispatch", "SYNC", 0);
								break;
							case 5: Lua::ForgeStoreCall("forge_dispatch", "RESET_ROT", 0); break;
							case 6: Lua::ForgeStoreCall("forge_dispatch", "UNDO", 0); break;
							case 7: Lua::ForgeStoreCall("forge_dispatch", "REDO", 0); break;
							case 8: Lua::ForgeStoreCall("forge_dispatch", "SELECT_GRABBED", 0); break;
							case 10: Lua::ForgeStoreCall("forge_dispatch", "CLONE", 0); break;
							case 11:
								if(MenuHost::ForgeDeleteAimed())
									Lua::ForgeStoreCall("forge_dispatch", "SYNC", 0);
								break;
							default: break;
							}
						}
						else
						{
							switch(g_forge_selected)
							{
							case 1: Lua::ForgeStoreCall("forge_dispatch", "SAVE", 0); break;
							case 2: Lua::ForgeStoreCall("forge_dispatch", "LOAD", 0); break;
							case 3: Lua::ForgeStoreCall("forge_dispatch", "CLEAR", 0); break;
							case 6:
								if(g_preset_count > 0)
								{
									const char* core = LuaBridge::ForgeCorePath();
									char folder[MAX_PATH] = {};
									char path[MAX_PATH] = {};
									if(core && core[0])
									{
										strncpy_s(folder, core, MAX_PATH - 1);
										char* slash = strrchr(folder, '\\');
										if(slash) slash[1] = 0;
										strcat_s(folder, "..\\forge_presets");
									}
									else
										strcpy_s(folder, "bots\\forge_presets");
									sprintf_s(path, "%s\\%s", folder, g_presets[g_preset_index]);
									Lua::ForgeStoreCall("forge_load_preset", path, 0);
								}
								break;
							case 7: Lua::ForgeStoreCall("forge_dispatch", "SYNC", 0); break;
							case 8: Lua::ForgeStoreCall("forge_dispatch", "TOUCH", 0); break;
							default: break;
							}
						}
					}

					char forge_value[16][64];
					const char* forge_lines[16];
					const char* forge_values[16];
					/* §158J: every slot gets a valid string up front: the
					   signature/render never dereference an uninitialised pointer,
					   whatever the row count ends up being */
					for(int fi = 0; fi < 16; fi++)
					{
						forge_value[fi][0] = 0;
						forge_lines[fi] = "";
						forge_values[fi] = "";
					}
					forge_lines[0] = "Submenu"; forge_values[0] = submenu_names[g_forge_submenu];
					if(g_forge_submenu == 0)
					{
						sprintf_s(forge_value[1], "%s", MenuHost::ForgeActive() ? "[ON]" : "[OFF]");
						forge_lines[1] = "Forge Mode (freeze AI)"; forge_values[1] = forge_value[1];
						forge_lines[2] = "Category"; forge_values[2] = categories[g_forge_category];
						forge_lines[3] = "Item"; forge_values[3] = item_count > 0 ?
							MenuHost::ForgeItemName(g_forge_category, g_forge_item) : "(none)";
						forge_lines[4] = "Spawn Item"; forge_values[4] = "<Enter>";
						forge_lines[5] = "Clone Selected"; forge_values[5] = "<Enter>";
						forge_lines[6] = "Grab / Move Aimed"; forge_values[6] = "<Enter>";
						forge_lines[7] = "Delete Aimed"; forge_values[7] = "<Enter>";
						forge_lines[8] = "Duplicate Local AI x2"; forge_values[8] = "<Enter>";
						forge_lines[9] = "Clear Local AI"; forge_values[9] = "<Enter>";
						forge_lines[10] = "Native Biped"; forge_values[10] = MenuHost::ForgeNativeBipedCount() > 0 ?
							MenuHost::ForgeNativeBipedName(g_forge_biped) : "(none)";
						forge_lines[11] = "Faction"; forge_values[11] = g_forge_ally ? "Ally" : "Enemy";
						forge_lines[12] = "Spawn Native Biped"; forge_values[12] = "<Enter>";
						sprintf_s(forge_value[13], "%d", MenuHost::ForgeCampaignBots());
						forge_lines[13] = "Campaign Bots"; forge_values[13] = forge_value[13];
						forge_lines[14] = "Restore Local AI"; forge_values[14] = "<Enter>";
						sprintf_s(forge_value[15], "%d/1024", LuaBridge::ForgeCount());
						forge_lines[15] = "Budget"; forge_values[15] = forge_value[15];
					}
					else if(g_forge_submenu == 1)
					{
						forge_lines[1] = "Grid Snap"; forge_values[1] = grid_names[g_grid_index];
						forge_lines[2] = "Angle Snap"; forge_values[2] = angle_names[g_angle_index];
						forge_lines[3] = "Move Speed"; forge_values[3] = speed_names[g_speed_index];
						forge_lines[4] = "Grab / Move Aimed"; forge_values[4] = "<Enter>";
						forge_lines[5] = "Reset Rotation (0,0,0)"; forge_values[5] = "<Enter>";
						forge_lines[6] = "Undo"; forge_values[6] = "<Enter>";
						forge_lines[7] = "Redo"; forge_values[7] = "<Enter>";
						forge_lines[8] = "Select Grabbed"; forge_values[8] = "<Enter>";
						sprintf_s(forge_value[9], "%d", Lua::ForgeStoreCall("forge_selected", "", 0));
						forge_lines[9] = "Selected Handle"; forge_values[9] = forge_value[9];
						forge_lines[10] = "Clone Selected"; forge_values[10] = "<Enter>";
						forge_lines[11] = "Delete Aimed"; forge_values[11] = "<Enter>";
						Lua::ForgeStoreCall("forge_set_options", "", g_grid_index * 100 + g_angle_index * 10 + g_speed_index);
					}
					else
					{
						forge_lines[1] = "Save .fmap"; forge_values[1] = "<Enter>";
						forge_lines[2] = "Load .fmap"; forge_values[2] = "<Enter>";
						forge_lines[3] = "Clear Forge Objects"; forge_values[3] = "<Enter>";
						sprintf_s(forge_value[4], "%d/1024", LuaBridge::ForgeCount());
						forge_lines[4] = "Budget"; forge_values[4] = forge_value[4];
						forge_lines[5] = "Preset"; forge_values[5] = g_preset_count > 0 ?
							g_presets[g_preset_index] : "(none)";
						forge_lines[6] = "Load Preset"; forge_values[6] = "<Enter>";
						forge_lines[7] = "Sync Store"; forge_values[7] = "<Enter>";
						sprintf_s(forge_value[8], "%d", LuaBridge::NavVersion());
						forge_lines[8] = "Nav Version"; forge_values[8] = forge_value[8];
						forge_lines[9] = "Touch Nav Graph"; forge_values[9] = "<Enter>";
					}

					/* reuse the double-buffered panel: select by forge index */
					const int saved = g_selected;
					g_selected = g_forge_selected;
					const unsigned long signature = MenuSignature(forge_lines, forge_values, count);
					if(signature != g_menu_signature)
					{
						g_forge_menu_active = true;
						Draw(forge_lines, forge_values, count);
						g_forge_menu_active = false;
						g_menu_signature = signature;
					}
					g_selected = saved;
				}

				void Tick()
				{
					/* F6: OpenCE Forge & AI Director (replaces the old
					   F6 bot spawn shortcut, now handled by F8) */
					if(KeyDownEdge(VK_F6))
					{
						g_open = false;
						g_forge_open = !g_forge_open;
						g_menu_signature = 0;
						if(!g_forge_open && g_menu_hwnd) ShowWindow(g_menu_hwnd, SW_HIDE);
					}
					if(g_forge_open)
					{
						/* §158D: the Forge store (forge_core.lua) is created on
						   demand, the first time this menu is opened */
						Yelo::OpenCE::Bots::Lua::EnsureForgeCoreLoaded();
						ForgeTick();
						return;
					}
					const int count = LineCount();

					if(g_selected >= count)
						g_selected = count > 0 ? count - 1 : 0;

					if(KeyDownEdge(VK_F8))
					{
						g_open = !g_open;
						g_menu_signature = 0;
						/* §118: a checkpoint/revert can destroy the popup:
						   recreate it and force it top-most and visible */
						if(g_open)
						{
							if(g_menu_hwnd && !IsWindow(g_menu_hwnd))
								g_menu_hwnd = NULL;
							if(!g_menu_hwnd)
							{
								WNDCLASSA wc = {};
								wc.lpfnWndProc = OverlayWndProc;
								wc.hInstance = GetModuleHandleA(NULL);
								wc.lpszClassName = "OpenceBotsMenu";
								RegisterClassA(&wc);
								g_menu_hwnd = CreateWindowExA(
									WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
									"OpenceBotsMenu", "", WS_POPUP,
									0, 0, 460, 300, GameWindow(), NULL, wc.hInstance, NULL);
							}
							if(g_menu_hwnd)
								SetWindowPos(g_menu_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
									SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
						}
					}

					/* §158I: the overlay, the aim probe and the aimbot only make
					   sense inside a running game; before the local player has
					   a unit they touch world state for nothing */
					if(Yelo::blam::game_in_progress())
					{
						/* the nametags do not need the panel open. They are drawn
						   at most 20 times a second: repainting the layered
						   overlay on every frame was the lag felt with the menu
						   open */
						static DWORD last_overlay_draw = 0;
						const DWORD now = GetTickCount();

						if(now - last_overlay_draw >= 100)
						{
							last_overlay_draw = now;
							DrawNametags();
						}
						/* the read-only aim probe (aimbot work) */
						ProbeLocalAim();
						/* the aimbot writes the aim of this frame */
						ApplyAimbot();
					}

					if(!g_open)
					{
						if(g_menu_hwnd && IsWindow(g_menu_hwnd))
							ShowWindow(g_menu_hwnd, SW_HIDE);
						return;
					}

					if(KeyDownEdge(VK_UP))
						g_selected = g_selected > 0 ? g_selected - 1 : count - 1;
					if(KeyDownEdge(VK_DOWN))
						g_selected = g_selected + 1 < count ? g_selected + 1 : 0;

					if(KeyDownEdge(VK_LEFT))
						Activate(g_selected, -1);
					if(KeyDownEdge(VK_RIGHT))
						Activate(g_selected, +1);
					if(KeyDownEdge(VK_RETURN))
						Activate(g_selected, +1);
					if(KeyDownEdge(VK_BACK))
					{
						g_scripts_submenu = false;
						g_selected = k_entry_scripts;
					}
					if(g_scripts_submenu && KeyDownEdge(VK_SPACE))
						Activate(g_selected, +1);

					{
						static const char* lines[k_maximum_lines];
						static const char* values[k_maximum_lines];
						static char value_storage[k_maximum_lines][32];
						static char script_names[k_maximum_lines][64];
						int index;

						if(g_scripts_submenu)
						{
							for(index = 0; index < Lua::ScriptCount() && index < 64; index++)
							{
								bool enabled = true;
								Lua::GetScriptEntry(index, script_names[index], sizeof(script_names[index]), &enabled);
								lines[index] = script_names[index];
								values[index] = enabled ? "[ON]" : "[OFF]";
							}
							lines[index] = "< Volver ]";
							values[index] = "";
							{
								const unsigned long signature = MenuSignature(lines, values, LineCount());
								if(signature != g_menu_signature)
								{
									Draw(lines, values, LineCount());
									g_menu_signature = signature;
								}
							}
							return;
						}

						const bool campaign = MenuHost::IsCampaign();

						lines[0] = "Multiplayer Bots";
						if(campaign)
							strcpy_s(value_storage[0], "N/A (Campaign)");
						else
							sprintf(value_storage[0], "%d", MenuHost::BotCount());
						values[0] = value_storage[0];

						lines[1] = "Campaign Bots";
						if(campaign)
							sprintf(value_storage[1], "%d", MenuHost::BotCount());
						else
							strcpy_s(value_storage[1], "N/A (Multiplayer)");
						values[1] = value_storage[1];

						lines[2] = "Skill";
						values[2] = MenuHost::SkillName();

						lines[3] = "Team mode";
						values[3] = MenuHost::TeamsName();

						lines[4] = "Reload *.lua";
						values[4] = "<Enter>";

						lines[5] = "Bot Nametags";
						values[5] = g_nametags ? "[ON]" : "[OFF]";

						lines[6] = "ESP Boxes + Dist";
						values[6] = g_esp ? "[ON]" : "[OFF]";

						lines[k_entry_ai] = "Campaign AI Mode";
						values[k_entry_ai] = MenuHost::CampaignAiModeName();

						lines[k_entry_scripts] = "Lua Scripts";
						{
							int active = 0;
							for(index = 0; index < Lua::ScriptCount(); index++)
							{
								bool enabled = true;
								Lua::GetScriptEntry(index, script_names[index], sizeof(script_names[index]), &enabled);
								if(enabled) active++;
							}
							sprintf(value_storage[k_entry_scripts], "%d activos >", active);
							values[k_entry_scripts] = value_storage[k_entry_scripts];
						}

						lines[k_entry_save_nav] = "Save Nav (BSP graph)";
						values[k_entry_save_nav] = "<Enter>";

						lines[k_entry_export_fmap] = "Export Forge .fmap";
						values[k_entry_export_fmap] = "<Enter>";

						lines[k_entry_import_fmap] = "Import Forge .fmap";
						values[k_entry_import_fmap] = "<Enter>";

						lines[k_entry_respawn] = "Bot Respawn Time";
						values[k_entry_respawn] = MenuHost::RespawnTimeName();

						lines[k_entry_loadout] = "Bot Class / Loadout";
						values[k_entry_loadout] = MenuHost::LoadoutName();

						lines[k_entry_apply] = "Apply Loadout Now";
						values[k_entry_apply] = "<Enter>";

						{
							const unsigned long signature = MenuSignature(lines, values, count);
							if(signature != g_menu_signature)
							{
								Draw(lines, values, count);
								g_menu_signature = signature;
							}
						}
					}
				}
			};
		};
	};
};
