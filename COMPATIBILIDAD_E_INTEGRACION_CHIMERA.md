# COMPATIBILIDAD_E_INTEGRACION_CHIMERA.md â€” AuditorÃ­a comparativa OpenSauce-master â†” chimera-master

> Alcance: solo documentaciÃ³n. No se editÃ³ ningÃºn `.cpp/.hpp/.h/.c/.lua`. Ãšnico archivo creado: este `.md`.
> Fuentes: `chimera-master/` (720 archivos, 222 `.cpp`), `AGENTS.md` Â§1â€“Â§159G, `INVESTIGACION_MASTER.md`,
> `PLAN_MAESTRO_IA_NAV_COMBATE.md`, `AUDITORIA_LUA_MASTER.md`, `OpenSauce/Halo1/Halo1_CE/...`,
> desensamblado real de `C:\HALOCE\haloce.exe` 1.0.10.621
> (`C:\Users\CrMar\AppData\Local\Temp\opencode\haloce_disasm.txt`, `/disasm:nobytes`) y escaneo de los
> bytes de `.text` del propio ejecutable para resolver las signatures de Chimera a direcciones VA.

---

## 0. Resumen ejecutivo

1. Chimera **no usa direcciones fijas**: resolviÃ³ **606 patrones** (`FIND`/`FIND_NUM` en
   `src/chimera/signature/signature.cpp`) mediante Boyer-Moore sobre la secciÃ³n `.text` y guarda 621
   sitios de uso (`get_signature(...)`) repartidos en 17 subsistemas. De los 606 patrones, **542 se
   resolvieron** contra el `haloce.exe` de destino; el resto son variantes `demo`/`server_retail`/
   `client_demo` ausentes en esta build.
2. Existe **un conflicto crÃ­tico confirmado byte a byte**: Chimera `console_call_sig` = **`0x004C9A63`**,
   la misma instrucciÃ³n `call 004C9DC0` que parchea nuestro `Game/Console.cpp` (`CONSOLE_UPDATE_HOOK`,
   lÃ­neas 33-40 y 213-229). Dos `write_jmp_call` sobre el mismo `E8` con prÃ³logos distintos â†’ el
   Ãºltimo gana y el otro deja la pila desalineada.
3. Existe **un segundo conflicto crÃ­tico de memoria**: Chimera reescribe la asignaciÃ³n de tag data en
   **`0x00445257`** (`push 1B40000h` â†’ 64 MiB) mientras OpenSauce usa su *Tag Memory Upgrade*
   (`k_tag_allocation_size_upgrade = 0x22800000`, Â§100/Â§102), ademÃ¡s de parchear el resolve de tags en
   **`0x004423EF`**. Tercer punto caliente: `0x004E1930`/`0x4F94E0`/`0x566EB0` son nuestros, pero
   Chimera no los toca (compatible).
4. El **loader no choca directamente**: Chimera se instala sustituyendo `Strings.dll` por `strings.dll`
   (README Â§Installation), mientras OpenSauce es `dinput8.dll`. El conflicto real es de *parches
   sobre el mismo cÃ³digo del motor* y de **dos VMs Lua** en el mismo proceso (Chimera Lua 5.5.1 vs
   nuestro 5.4.6 embebido).
5. ConclusiÃ³n operativa: **VÃ­a A (convivencia)** es viable solo si se desactivan en Chimera los mÃ³dulos
   `console`, `map_loading` (memoria/resolve) y `event/tick`, o se sincroniza el orden de instalaciÃ³n.
   **VÃ­a B (portar a `dinput8.dll`)** es preferible para las mejoras de render/interpolaciÃ³n y FOV; hay
   que reimplementarlas contra nuestros propios `RenderGlobals`/GBuffer, no copiar los hooks.

---

## 1. Mapa de colisiones: hooks, signatures y direcciones

### 1.1 MetodologÃ­a y verificaciÃ³n

- `Signature::Signature()` (`signature/signature.cpp:30`) llama a `FindCode(GetModuleHandle(nullptr), sig, len, match_num)`;
  `CodeFinder` (HAC2) busca solo en la secciÃ³n de cÃ³digo con comodines `-1`.
- Las VA de esta secciÃ³n se obtuvieron escaneando los bytes crudos de `.text` de `C:\HALOCE\haloce.exe`
  con la misma semÃ¡ntica de comodines; el apÃ©ndice A lista **nombre, feature y VA resuelta** de las 606
  signatures. El apÃ©ndice B lista los **621 sitios de uso** (archivo, lÃ­nea, signature, operaciÃ³n).
- Cada direcciÃ³n crÃ­tica se contrastÃ³ con el `.asm`: `0x004C9A63: call 004C9DC0`,
  `0x00473814: call 0045C0F0`, `0x0051B960: call dword ptr [edx+000000A8h]` (EndScene),
  `0x00519751: call dword ptr [edx+40h]` (Reset), `0x00445257: push 1B40000h`,
  `0x004423EF: mov dword ptr ds:[00643844h],edi`, `0x0049C076: mov word ptr [edx+40h],cx`,
  `0x00546631: push 0`, `0x00544618: call 00546180`.

### 1.2 ClasificaciÃ³n punto por punto

| Punto | Chimera (archivo : lÃ­nea / signature / VA) | OpenSauce (archivo / direcciÃ³n) | ClasificaciÃ³n |
|---|---|---|---|
| **Consola** | `console/console.cpp:202`, `console_call_sig` **0x4C9A63**, `write_jmp_call(..., read_command)` + `console_text = *(sig-4)` | `Halo1_CE/Game/Console.cpp:33-40` `CONSOLE_UPDATE_HOOK` = **0x4C9A63**, rutina naked en 213-229 con `call blam::console_process_command` | **[CONFLICTO CRÃTICO / CRASH]** Misma instrucciÃ³n `E8`, dos detours con contratos de pila distintos. El que se instale despuÃ©s sobrescribe el 5-byte `E8`; el otro sigue creyendo que su hook estÃ¡ vivo. |
| **Memoria de tags** | `map_loading/map_loading.cpp:1555`, `memory_allocation_amount_sig` **0x445257**: `old-(23MiB)+64MiB`, `overwrite(uint32*)` | `GameState.MemoryUpgrades.inl` (punticos de lÃ­mites, `k_tag_allocation_size_upgrade=0x22800000`; Â§99: se omiten si HAC2 cargado) | **[CONFLICTO CRÃTICO / CRASH]** Ambos escriben el inmediato de asignaciÃ³n; ademÃ¡s Â§99 solo detecta `halonet_addons.dll`, **no Chimera**. |
| **Resolve de tags al cargar mapa** | `map_loading/map_loading.cpp:1533`, `map_load_resolve_indexed_tags_sig` **0x4423EF**, `write_jmp_call(preload_and_resolve)` | Hooks de `tag_data_load`/`tag_iterator`/`tag_groups_initialize` y parches de carga en `TagGroups.cpp`, `BuildCacheFile*`, `Donor::` (Â§101-141) | **[CONFLICTO CRÃTICO]** Misma fase de carga; el orden de instalaciÃ³n decide quiÃ©n resuelve los Ã­ndices y puede dejar `base_address` invÃ¡lido (famÃ­lia de crashes Â§158E-G). |
| **Tick / callbacks** | `event/tick.cpp:82`, `on_tick_sig` **0x00473814** (`call 0045C0F0`), `write_jmp_call(on_pretick,on_tick)`; `tick_progress_sig` **0x45BE61** | `0x45C0F0` es el tick del motor; nuestros hooks viven en `players_update_before_game` (**0x477127/0x47755B**) y en el `Update()` del componente | **[SOLAPAMIENTO FUNCIONAL]** No parchean la misma instrucciÃ³n, pero el `pre/post tick` de Chimera corre justo alrededor de nuestro ciclo de bots; hay que fijar orden y no duplicar `game_time_get()`. |
| **D3D9 EndScene / Reset** | `event/d3d9_end_scene.cpp:51` **0x51B960** (`call [edx+0xA8]`); `event/d3d9_reset.cpp:51` **0x519751** (`call [edx+0x40]`); `tab_out_video.cpp:23` reacquire device **0x51ADF3** | `Rasterizer/GBuffer.cpp`, `PostProcessing/*` (device hooks propios), overlay GDI (sin D3D9) | **[SOLAPAMIENTO FUNCIONAL / CRÃTICO CONDICIONAL]** Nuestro overlay es GDI, pero el pipeline de render de OpenSauce engancha el device; si ambos interceptan EndScene/Reset con trampolines propios, el segundo ve un device ya reemplazado. Requiere verificar la direcciÃ³n exacta de nuestro hook de device antes de cargar Chimera. |
| **Caja de error / MessageBox** | `command/client/server/spam_to_join.cpp:121`, `on_error_box_sig` **0x49C076**; `annoyance/exception_dialog.cpp:13`, `gathering_exception_sig` **0x546631** | `MainYelo.cpp`: IAT `MessageBoxA/W` + trampolines de 5 bytes (Â§96-Â§98) y `ExitProcess` (Â§99) | **[SOLAPAMIENTO FUNCIONAL]** Mecanismos distintos (IAT vs inline call), mismo efecto: ambos interceptan el diÃ¡logo. El filtro `Large Map patch`/HAC2 de OpenSauce puede quedar detrÃ¡s del diÃ¡logo de Chimera. |
| **Multi-instancia / mutex** | `annoyance/multi_instance.cpp:16-19`: `multiple_instance_1_fv_sig` **0x544618** â†’ 5Ã—`0x90`; `multiple_instance_2_sig` **0x53B9E0** â†’ `0xEB 0x4A` | `InstallMultiInstanceHooks()` en `MainYelo.cpp`: IAT `CreateMutexA/W`/`OpenMutexA/W`, `"Halo"` â†’ `Halo_<PID>` (Â§100) | **[SOLAPAMIENTO FUNCIONAL]** Dos soluciones al mismo problema. Chimera puede ademÃ¡s `std::exit(1)` si `feature_present("client_multiple_instances")` es falso; nuestro rename de mutex no evita ese `exit`. |
| **Lua** | `src/lua/*` (Lua **5.5.1**, `LUA_VERSION_MINOR_N=5`) con scripts globales/map folder; comandos `lua_reload` | Lua **5.4.6** embebido (`opence_bots_lua.cpp`), scripts en `<exe>\bots\scripts` + `forge_scripts` | **[SOLAPAMIENTO FUNCIONAL]** Dos VMs y dos conjuntos de callbacks en el mismo proceso; no comparten tablas. Riesgo de colisiÃ³n de nombres de comandos y de `d3d9_end_scene` events; no hay colisiÃ³n de bytes. |
| **Loader** | `strings.dll` reemplaza `Strings.dll`; carpeta opcional `mods/` para DLLs binarias | `dinput8.dll` (OpenSauce) + proxies propios `version.dll`/`dsound.dll` del plan standalone | **[COMPATIBLE / LIMPIO]** No hay colisiÃ³n de archivo, pero `mods/` puede cargar otra DLL con hooks propios; verificar antes de habilitar. |
| **Red / msg 23 / colas de acciÃ³n** | `networking` de Chimera no parchea `0x4E4FC0`, `0x475900`, `0x4798E0`, `0x47CB30` (ausentes en su tabla) | Nuestros hooks en `opence_bots_module.cpp` Â§18-Â§41 | **[COMPATIBLE / LIMPIO]** Zona virgen para Chimera. |
| **AnimaciÃ³n / biped update** | Sin signature sobre `0x4FBC20`/`0x568B62`/`0x4D7E80` | Guardas de animaciÃ³n y reparaciÃ³n Â§158E-G | **[COMPATIBLE / LIMPIO]** |
| **`object_new`/`object_delete`/`unit_control`** | Sin signature sobre `0x4F8D70`/`0x4F94E0`/`0x566EB0` | Nuestros punteros y AOB (Â§38.2) | **[COMPATIBLE / LIMPIO]** |
| **FOV / widescreen / FP model / interpolaciÃ³n** | `fix/fov_fix.cpp`, `fix/widescreen_fix.cpp`, `fix/fp_model.cpp`, `fix/interpolate/{camera,fp,antenna,flag,light}.cpp`, `command/client/visual/fov.cpp` | `RenderGlobals()->camera` y `vertical_field_of_view` (Â§54-Â§56), GBuffer | **[SOLAPAMIENTO FUNCIONAL]** Mismo dominio (cÃ¡mara/render) con puntos distintos; portable como lÃ³gica, no como hook. |
| **LÃ­mites de mapa / descargas / CRC** | `get_crc_sig` **0x4DC9E9**, `map_check_sig`, `create_file_mov_sig`, `map_downloader/` | Donor `.yelo` Â§101-141, `PrepareToDropError` filtrado (Â§93-Â§99) | **[SOLAPAMIENTO FUNCIONAL]** Chimera relaja chequeos de mapa y descarga; OpenSauce filtra popups y gestiona `.yelo`. Orden y mensajes pueden solaparse. |

### 1.3 Inventario de subsistemas de Chimera (para contextualizar los 621 sitios)

`annoyance` (watson, update, drm, multi_instance, exception_dialog, registry, keystone, novideo,
tab_out_video, auto_get_list), `bookmark`, `command` (~60 comandos cliente/servidor), `config`,
`console`, `custom_chat`, `event` (camera, command, connect, d3d9_end_scene, d3d9_reset, damage,
frame, game_loop, map_load, rcon_message, revert, tick), `fix` (52 archivos: af, aim_assist,
auto_center, camera_shake, checkpoint, contrail, countdown, descope, extend_limits, fov_fix,
fp_model, hud_meters, interpolate/*, motion_sensor, widescreen, z_fighting, â€¦), `halo_data` (38
archivos de acceso a datos), `localization`, `lua` (7 archivos), `map_loading` (fast_load, laa,
compression), `master_server`, `math_trig`, `miscellaneous`, `output` (draw_text, error_box, output),
`rasterizer` (6 archivos), `signature` (motor de firmas + HAC2 CodeFinder).

---

## 2. Las dos vÃ­as de soluciÃ³n

### VÃ­a A â€” Convivencia pacÃ­fica `dinput8.dll` + Chimera (`strings.dll`)

Viabilidad: **condicionada**. Chimera y OpenSauce pueden coexistir como carga (distinto DLL de entrada),
pero **no** con la configuraciÃ³n por defecto de Chimera. Cambios exactos requeridos:

1. **Desactivar `initialize_console_hook()`** de Chimera o, en su defecto, impedir queOpenSauce instale
   `CONSOLE_UPDATE_HOOK`: son el mismo `E8` en `0x4C9A63`. Si se quiere mantener el parser de
   comandos de Chimera, OpenSauce debe reenviar su comando `bot_*` desde el parser de Chimera en vez
   de parchear el call site.
2. **Desactivar `set_up_map_loading()` de Chimera en lo referente a** `memory_allocation_amount_sig`
   (`0x445257`) y `map_load_resolve_indexed_tags_sig` (`0x4423EF`), o extender la detecciÃ³n de Â§99
   (`Main::IsHac2Loaded()` â†’ tambiÃ©n `GetModuleHandleA("strings.dll")`) para queOpenSauce **no** toque
   los lÃ­mites cuando Chimera estÃ© cargado. La segunda opciÃ³n es menos invasiva.
3. **Orden de carga**: OpenSauce debe instalar sus hooks antes de Chimera o viceversa, pero nunca
   concurrentemente; verificar con `opence_boot.log` y `chimera.ini` (`enable_*`).
4. **Lua**: desactivar `scripts` globales de Chimera o usar prefijos distintos; our `bots`/`opence`
   tables must not be overwritten. Verificar `lua_reload` de Chimera no dispare nuestro `Lua::Reload()`.
5. **UI/D3D9**: si Chimera intercepta `EndScene`/`Reset`, desactivar `interpolate` y `widescreen_fix`
   mientras nuestro overlay GDI y GBuffer estÃ©n activos; o alinear el orden de device hooks.
6. **Multi-instancia**: elegir un solo mecanismo (nuestro rename de mutex **o** el `enable_multiple_instance()`
   de Chimera). Si Chimera no detecta la feature, hace `std::exit(1)` â€” hay que evitarlo.

Resultado: convivencia **estable pero con funcionalidad reducida** (se pierden consola y mejoras de
carga de Chimera). Recomendado solo como puente temporal.

### VÃ­a B â€” Portar mejoras clave dentro de `dinput8.dll`

Ventaja: un solo dueÃ±o de cada hook, cero riesgo de dos VMs y de orders de parcheo. Tabla de candidatos
(archivo origen en Chimera â†’ destino en OpenSauce â†’ dificultad):

| Mejora | Origen exacto | Sig/offset (VA Retail CE) | Destino en OpenSauce | Dificultad / plan |
|---|---|---|---|---|
| InterpolaciÃ³n de cÃ¡mara a alto FPS | `src/chimera/fix/interpolate/camera.cpp`, `event/camera.cpp` | seÃ±ales del motor vÃ­a `halo_data/camera.cpp` (å…¨çƒ `camera` globals) | `Rasterizer/RenderGlobals` + `Game/Console.cpp` (orden de update) | **Media**: reutilizar nuestra cÃ¡mara tipada (Â§54-Â§56), sin `write_jmp_call`. |
| InterpolaciÃ³n de armas en primera persona / viewmodel | `fix/interpolate/fp.cpp`, `fix/fp_model.cpp` | hooks de `fp_model` (resueltos en apÃ©ndice A) | `Halo1_CE/Rasterizer/GBuffer.cpp` + `ObjectsYelo.cpp` | **Media-Alta**: nuestro GBuffer ya posee el device; integrar en el pipeline de render, no parchear. |
| FOV / widescreen | `fix/fov_fix.cpp`, `fix/widescreen_fix.cpp`, `command/client/visual/fov.cpp` | globals de `resolution`/`camera` (`halo_data/resolution.cpp`) | `RenderGlobals()->camera.vertical_field_of_view` (Â§51) | **Baja**: valores directos en la cÃ¡mara, sin hooks. |
| Correcciones de render (contrails, decals, glass, water, z-fighting, shader environment) | `fix/contrail_fix.cpp`, `decal_fix.cpp`, `glass_fix.cpp`, `water_fix.cpp`, `z_fighting.cpp`, `shader_environment_fix.cpp` | `contrail_update_sig` (apÃ©ndice A), `index_buffer_fix` | `Rasterizer/*` existentes | **Media**: una por una, con test visual del usuario. |
| Audio/reverb FP | `fix/fp_reverb.cpp`, `command/client/enhancement/fp_reverb.cpp` | globals de sonido | Sin destino directo; mÃ³dulo nuevo | **Media** |
| Carga rÃ¡pida / mapas en RAM / CRC | `map_loading/fast_load.cpp`, `laa.cpp`, `map_downloader/` | `get_crc_sig` **0x4DC9E9**, `map_check_sig`, `create_file_mov_sig` | Nuestro `Donor::` + `PrepareToDropError` (Â§93-Â§103) | **Alta**: colisiona con el manejo de `.yelo` y con Â§99 (HAC2). **No recomendado** sin aislar. |
| Consola / comandos / autocompletar | `console/console.cpp` (`on_tab_completion_sig`) | **0x4C9A63** | `Game/Console.cpp` | **CrÃ­tico**: ya tenemos hook propio; portar solo el parser, no el parche. |
| Lua de Chimera | `src/lua/*` (Lua 5.5.1) | â€” | Nuestro Lua 5.4.6 (`opence_bots_lua.cpp`) | **Alta**: dos versiones de Lua; portar bindings selectivos, nunca mezclar VMs. |
| FIX de multi-instancia | `annoyance/multi_instance.cpp` | **0x544618**, **0x53B9E0** | `MainYelo.cpp` IAT mutex (Â§100) | **Baja**: ya tenemos equivalente; no portar. |

**Regla de oro para VÃ­a B**: todo lo que en Chimera es `write_jmp_call` debe traducirse a un *hook
aditivo* sobre los puntos de OpenSauce (componentes de `GameSystems`, `RenderGlobals`, `opence.*`),
nunca copiar la direcciÃ³n absoluta de Chimera. AsÃ­ se conservan los candados Â§149-Â§159G.

---

## 3. GuÃ­a de implementaciÃ³n para DeepSeek (hitos atÃ³micos)

Orden obligado; cada hito termina con `Release|Win32` 0 errores + prueba del usuario (el agente no ejecuta el juego).

1. **H1 â€” DetecciÃ³n de entorno.** En `MainYelo.cpp`, ampliar `Main::IsHac2Loaded()` â†’ `IsEngineModLoaded()`
   que detecte tambiÃ©n `GetModuleHandleA("strings.dll")`/`chimera.ini`; reutilizar en
   `GameState.MemoryUpgrades.inl` para no tocar lÃ­mites si Chimera estÃ¡ presente. PrecauciÃ³n: no alterar
   el filtro `Large Map patch` (Â§96-Â§99).
2. **H2 â€” Consola.** Decidir un Ãºnico dueÃ±o de `0x4C9A63`. Si gana OpenSauce, documentar en `chimera.ini`
   la desactivaciÃ³n del hook de consola de Chimera; si gana Chimera, mover el reenvÃ­o de `bot_*` a su
   parser. Verificar con `add esp,4` y `_ReturnAddress()` que la pila queda limpia (Â§38.2).
3. **H3 â€” Carga de mapas/tags.** Aislar `memory_allocation_amount_sig` (0x445257) y
   `map_load_resolve_indexed_tags_sig` (0x4423EF) mediante H1; registrar `[DONOR]`/`[MAP]` y comparar
   con los crashes Â§158E-G antes de habilitar cualquier `fast_load` de Chimera.
4. **H4 â€” Render.** Portar primero FOV/widescreen como escritura directa en `RenderGlobals()->camera`;
   despuÃ©s interpolaciÃ³n de cÃ¡mara;æœ€åŽ FP/viewmodel. Un hito por archivo, sin tocar GBuffer salvo
   el punto de inyecciÃ³n del frame.
5. **H5 â€” Eventos D3D9.** Si se conserva Chimera, sincronizar `d3d9_end_scene` (0x51B960) y
   `d3d9_reset` (0x519751) con el device de OpenSauce; verificar que el overlay GDI sigue dibujando y
   que no hay doble `Present`.
6. **H6 â€” Lua.** Si ambos VMs deben coexistir, prefijar los comandos de Chimera y prohibir que
   `lua_reload` alcance `Lua::Reload()`; portar a nuestro VM solo los bindings Ãºtiles (p. ej. `get_var`),
   nunca la VM 5.5.1.
7. **H7 â€” VerificaciÃ³n final.** Matriz de pruebas: (a) solo OpenSauce, (b) OpenSauce+Chimera con H1-H3,
   (c) VÃ­a B sin Chimera. Comprobar `opence_boot.log`, `opence_crash_hunt.log`, consola `bot_count`,
   F6/F8 y carga de `bloodgulch`/`b40` desde Continue.

---

## ApÃ©ndice A â€” Todas las signatures de Chimera (nombre, feature, VA resuelta en CE 1.10.0.621)

Generado escaneando los bytes de `.text` de `C:\HALOCE\haloce.exe` con la semÃ¡ntica de comodines de
`CodeFinder`. `0` = patrÃ³n no presente en esta build (variante demo/retail/server). Las firmas
reales completas estÃ¡n en `chimera-master/src/chimera/signature/signature.cpp`.

(tabla completa en el Apéndice A.1 / B.1, al final de este documento)

## ApÃ©ndice B â€” Todos los sitios de uso de signatures en Chimera (archivo : lÃ­nea, signature, operaciÃ³n)

(tabla completa en el Apéndice A.1 / B.1, al final de este documento)



### A.1 Tabla completa de signatures

| Signature | Feature | VA |
|---|---|---|
| tick_progress_sig | client | 0x0045BE61 |
| game_engine_sig | core | 0x00544D49 |
| path_sig | core | 0x00443EE6 |
| write_path_sig | core | 0x00449D6B |
| on_tick_sig | core | 0x00473814 |
| revert_sig | core | 0x00546EA0 |
| get_crc_sig | core_custom_edition | 0x004DC9E9 |
| loading_map_sig | core | 0x0045CD00 |
| console_call_sig | core | 0x004C9A63 |
| on_map_load_client_sig | client | 0x00443600 |
| on_map_load_server_custom_sig | server_custom | 0 |
| on_map_load_server_retail_sig | server_retail | 0 |
| exec_init_sig | core | 0x004C9790 |
| rcon_out_sig | core_full | 0x004E86B0 |
| console_block_error_sig | core | 0x004C9EE7 |
| devmode_sig | core_devmode | 0x0048624D |
| devmode_retail_sig | core_devmode_retail | 0 |
| server_type_sig | core | 0x004CAD64 |
| current_gametype_sig | core | 0x00469AE1 |
| player_table_sig | core | 0x00405885 |
| console_out_sig | core | 0x00499AB0 |
| console_out_copy_sig | client_full | 0x00499DF0 |
| console_out_copy_demo_sig | client_demo | 0 |
| console_cls_sig | client | 0x004D3980 |
| console_buffer_sig | client | 0x004C9956 |
| map_index_sig | core | 0x00464802 |
| map_index_demo_sig | core_demo | 0 |
| load_multiplayer_maps_sig | core_custom_edition | 0x004980E0 |
| load_multiplayer_maps_retail_sig | core_retail | 0x00497E90 |
| load_multiplayer_maps_demo_sig | core_demo | 0x00497DC0 |
| free_map_index_sig | core | 0x00498160 |
| free_map_index_demo_sig | core_demo | 0 |
| map_check_sig | core | 0x004434A0 |
| execute_script_sig | core | 0x00487030 |
| object_table_sig | core | 0x00401192 |
| tick_rate_sig | core | 0x00473716 |
| game_speed_sig | core | 0x00473835 |
| effect_table_sig | core | 0x004523A3 |
| player_id_sig | core | 0x0040EC7D |
| map_header_sig | core | 0x0044233F |
| server_port_sig | core | 0x0044132E |
| set_port_sig | core | 0x00498957 |
| tick_counter_sig | core | 0x00473819 |
| on_tab_completion_sig | core | 0x004C9FBE |
| command_list_demo_sig | core_demo | 0 |
| command_list_retail_sig | core_retail | 0 |
| command_list_custom_edition_sig | core_custom_edition | 0x004864F4 |
| contrail_update_sig | client | 0x0044D4C0 |
| contrail_update_func_sig | client | 0x0045BEBA |
| contrail_skip_sig | client | 0x0044D5E5 |
| contrail_interpolation_fix_sig | client | 0x0044D52B |
| motion_sensor_update_sig | client | 0x004B6D10 |
| tab_out_video_1_sig | client | 0x004CAE7D |
| tab_out_video_2_sig | client | 0x004CB323 |
| tab_out_video_3_sig | client | 0x004CB5A3 |
| renderer_begin_scene_reacquire_device_subroutine_sig | client | 0x0051ADF3 |
| main_menu_prompt_text_sig | client | 0x004AC5F6 |
| main_menu_text_input_sig | client | 0x004AC6AA |
| hosting_server_text_call_sig | client | 0x0049A641 |
| hosting_loading_map_text_call_sig | client | 0x0049A71E |
| connection_established_text_call_sig | client | 0x0049A6DA |
| server_name_text_call_retail_sig | client_retail | 0 |
| server_name_text_call_custom_edition_sig | client_custom_edition | 0x00468B71 |
| server_name_text_call_demo_sig | client_demo | 0 |
| server_ip_text_call_sig | client | 0x00468DF8 |
| hs_globals_sig | core | 0x0048BCD9 |
| gathering_exception_sig | core | 0x00546631 |
| on_error_box_sig | client | 0x0049C076 |
| line_spacing_draw_text_1_sig | client | 0x004B227C |
| line_spacing_draw_text_2_sig | client | 0x004B210C |
| picked_up_ammo_draw_text_call_sig | client | 0x004B23CF |
| hold_to_pick_up_text_call_sig | client | 0x004B2025 |
| hold_button_text_call_sig | client | 0x004B0D3F |
| picked_up_a_weapon_text_call_sig | client | 0x004B23ED |
| multiplayer_spawn_timer_hold_f1_for_score_text_call_sig | client | 0x0049DD06 |
| connecting_text_call_sig | client | 0x0049A6AE |
| esrb_text_call_sig | client | 0x0049A7C3 |
| hold_to_cancel_connect_text_call_sig | client | 0x0049A798 |
| connecting_to_server_text_call_sig | client | 0x0049A754 |
| map_load_resolve_indexed_tags_sig | client_custom | 0x004423EF |
| hide_campaign_button_sig | client_custom | 0x004A04D0 |
| d3d9_call_end_scene_sig | client | 0x0051B960 |
| d3d9_call_reset_sig | client | 0x00519751 |
| auto_query_master_list_sig | client | 0x004BBC27 |
| auto_query_master_list_add_sig | client | 0x004BBC3D |
| fallback_resolution_sig | client_resolution | 0x0051A89A |
| get_global_indices_map_load_sig | core | 0x004891B6 |
| get_global_index_sig | core | 0x004860D0 |
| retail_check_version_1_sig | client_retail | 0 |
| retail_check_version_2_sig | client_retail | 0 |
| weapon_rotation_spawn_sig | core_null_rotation | 0x004606BC |
| equipment_timer_offset_sig | core | 0x00460609 |
| multiple_instance_1_fv_sig | client_multiple_instances_full | 0x00544618 |
| multiple_instance_1_demo_sig | client_multiple_instances_demo | 0 |
| multiple_instance_2_sig | client_multiple_instances | 0x0053B9E0 |
| cd_key_hash_sig | client_edit_cd_hash | 0x005BCA57 |
| master_server_1_sig | client | 0x005C3751 |
| master_server_2_sig | client | 0x005BB246 |
| master_server_3_sig | client | 0x005B9BFA |
| master_server_4_sig | client | 0x005B9C2B |
| global_list_custom_edition_sig | core_custom_edition | 0x004865A4 |
| map_load_bitmaps_client_path_sig | client | 0x00443031 |
| map_load_sounds_client_path_sig | client | 0x0044312A |
| map_load_bitmaps_server_path_sig | server_custom_edition | 0x00443031 |
| map_load_sounds_server_path_sig | server_custom_edition | 0x0044312A |
| map_load_loc_path_sig | core_custom_edition | 0x0044321C |
| map_load_path_sig | core | 0x00443CFB |
| create_file_mov_sig | core | 0x00443D3D |
| preload_map_sig | client | 0x00442E7C |
| default_settings_sig | client | 0x0053D7C1 |
| first_person_reverb_1_sig | client_fp_reverb | 0x0054D140 |
| first_person_reverb_2_sig | client_fp_reverb | 0x00547D96 |
| read_query_value_sig | client | 0x005BC1D9 |
| check_for_update_fn_call_sig | client | 0x004A7870 |
| update_already_checked_sig | client | 0x004A78F6 |
| client_switch_weapon_sig | client_block_extra_weapon | 0x0047484D |
| drop_empty_weapons_sig | core | 0x005716A3 |
| delete_object_sig | core | 0x004F94EA |
| create_object_sig | core | 0x004F8DD8 |
| create_object_query_sig | core | 0x004F8CB6 |
| server_drm_1_sig | core_full | 0x005BF820 |
| server_drm_2_sig | core_full | 0x005BFF43 |
| leak_file_descriptors_1_sig | core_file_descriptors | 0x00444129 |
| leak_file_descriptors_2_sig | core_file_descriptors | 0x00444157 |
| leak_file_descriptors_3_sig | core_file_descriptors | 0x00444179 |
| max_map_size_demo_1_sig | core_file_size_demo | 0 |
| max_map_size_demo_2_sig | core_file_size_demo | 0 |
| max_map_size_retail_1_sig | core_file_size_retail | 0 |
| max_map_size_retail_2_sig | core_file_size_retail | 0 |
| max_map_size_custom_1_sig | core_file_size_custom | 0x00442372 |
| max_map_size_custom_2_sig | core_file_size_custom | 0x00443FAB |
| keyboard_keys_sig | client | 0x00493563 |
| shader_model_detail_after_reflection_sig | client | 0x0052A89E |
| atmosphere_fog_flags_sig | client | 0x005588DE |
| map_server_path_1_sig | server | 0 |
| map_server_path_2_sig | server | 0 |
| map_client_path_1_sig | client | 0x004434A9 |
| map_client_path_2_sig | client | 0x00443CCA |
| ting_sound_call_sig | client_retail | 0x004F1CAC |
| game_event_volume_sig | client_retail | 0x00547242 |
| custom_map_retail_sig | client_retail_custom_map_lobby | 0x004BA71D |
| load_ui_map_sig | client | 0x004CBC90 |
| decal_table_sig | client | 0x0044EC20 |
| on_frame_sig | client | 0x004CB4CA |
| on_camera_sig | client | 0x004CC711 |
| camera_coord_sig | client | 0x004461FD |
| camera_type_sig | client | 0x00446429 |
| camera_rotation_sig | client | 0x004CB16F |
| camera_interpolation_sig | client | 0x004482BD |
| checkpoint_func_sig | client | 0x004CCE00 |
| checkpoint_sig | client | 0x004CB39A |
| hud_message_sig | client | 0x004B1570 |
| alpha_blend_camo_sig | client | 0x0051DBA8 |
| nvidia_camo_1_sig | client | 0x0051D6EF |
| nvidia_camo_2_sig | client | 0x004BE42B |
| nvidia_camo_3_sig | client | 0x0051D256 |
| dart_1_sig | client | 0x0051A70F |
| dart_2_sig | client | 0x0051A2EC |
| keyboard_keys_sig | client | 0x00493563 |
| server_info_host_sig | client | 0x004E20F5 |
| server_info_client_sig | client | 0x004DBED7 |
| server_info_player_list_offset_sig | client | 0x004E3D0D |
| console_enabled_sig | client | 0x004C993E |
| draw_8_bit_text_sig | client | 0x00518150 |
| draw_16_bit_text_sig | client | 0x00518350 |
| text_hook_sig | client | 0x0051B440 |
| text_font_data_sig | client | 0x00462AB3 |
| on_key_press_sig | client | 0x00493BA4 |
| key_press_mov_sig | client | 0x00493638 |
| rcon_message_sig | client_rcon | 0x004E878D |
| player_name_sig | client | 0x004DCA0C |
| player_color_sig | client_full | 0x004DCA49 |
| player_color_trial_sig | client_demo | 0 |
| load_keystone_sig | client | 0x00545F8B |
| load_eula_sig | client | 0 |
| registry_check_1_sig | client | 0 |
| registry_check_2_sig | client | 0 |
| registry_check_3_sig | client | 0 |
| registry_check_4_sig | client | 0 |
| gamma_sig | client | 0 |
| setup_master_server_connection_sig | client | 0x004B9370 |
| console_fade_call_sig | client | 0x004CB129 |
| console_fade_fn_sig | client | 0x00499640 |
| death_timer_reset_sig | client | 0x004CAB6B |
| bsp_poly_count_sig | client | 0x00556E62 |
| current_ip_string_sig | client | 0x004405A3 |
| on_connect_sig | client | 0x004DC2D0 |
| windowed_sig | client | 0x00544805 |
| main_menu_music_sig | client | 0x00494F60 |
| apply_damage_sig | core | 0x004F1EF0 |
| weather_update_sig | client | 0x005429C0 |
| scope_blur_update_sig | client | 0x00497824 |
| button_text_sig | client | 0x00494030 |
| axis_text_sig | client | 0x00494100 |
| pov_text_sig | client | 0x00494280 |
| quote_left_sig | client_quote_prompt | 0x004B1E5C |
| quote_right_sig | client_quote_prompt | 0x004B1E85 |
| flashlight_radius_sig | client | 0x004F4A8F |
| vehicle_team_desync_1_sig | client_mtv_desync | 0x00569E48 |
| vehicle_team_desync_2_sig | client_mtv_desync | 0x0047C037 |
| vehicle_team_final_boss_sig | core_mtv | 0x00569DA3 |
| bsp_poly_1_sig | client | 0x0050FAAD |
| bsp_poly_2_sig | client | 0x0050FC0B |
| bsp_poly_3_sig | client | 0x0050FC4D |
| bsp_poly_4_sig | client | 0x0050FC86 |
| bsp_poly_5_sig | client | 0x0050FCB8 |
| bsp_poly_6_sig | client | 0x0050FCE2 |
| bsp_poly_7_sig | client | 0x0050FD1D |
| bsp_poly_8_sig | client | 0x0050FE2E |
| bsp_poly_9_sig | client | 0x0050FE4F |
| bsp_poly_10_sig | client | 0x00555C3F |
| bsp_poly_11_sig | client | 0x00555D7B |
| bsp_poly_12_sig | client | 0x00555E65 |
| bsp_poly_13_sig | client | 0x00555F45 |
| bsp_poly_limit_1_sig | client | 0x00556D80 |
| bsp_poly_limit_2_sig | client | 0x00556DF0 |
| bsp_poly_limit_3_sig | client | 0x00556E53 |
| visible_object_list_1_sig | client | 0x005122B3 |
| visible_object_list_2_sig | client | 0x005123F5 |
| visible_object_list_3_sig | client | 0x0051243E |
| visible_object_limit_1_sig | client | 0x0051245F |
| visible_object_limit_2_sig | client | 0x00512429 |
| draw_distance_sig | client | 0x004CC544 |
| visible_object_ptr_sig | client | 0x00512493 |
| default_resolution_pc_sig | client_resolution_pc | 0x0051A271 |
| default_resolution_demo_sig | client_resolution_demo | 0 |
| default_resolution_override_demo_sig | client_resolution_demo | 0 |
| load_profile_resolution_sig | client | 0x0049861E |
| default_resolution_set_sig | client | 0x0051A991 |
| resolution_sig | client | 0x004CC26B |
| resolution_limit_sig | client | 0x004BE04C |
| resolution_width_limit_sig | client | 0x004985D9 |
| resolution_height_limit_sig | client | 0x004985DF |
| presentation_interval_1_sig | client | 0x0051992E |
| presentation_interval_2_sig | client | 0x00519953 |
| fix_fov_sig | client | 0x004CC44A |
| fix_fov_zoom_blur_1_sig | client | 0x004975D7 |
| fix_fov_zoom_blur_2_sig | client | 0x0049766C |
| flag_table_sig | client | 0x004FF38E |
| antenna_table_sig | client | 0x004FE3BA |
| light_table_sig | client | 0x004F62D0 |
| particle_table_sig | client | 0x0051363E |
| contrail_table_sig | client | 0x00511832 |
| visible_object_count_sig | client | 0x00512484 |
| followed_object_sig | client | 0x004454FF |
| descope_fix_sig | client | 0x0056B0F1 |
| controls_sig | client | 0x00490E3C |
| aim_assist_sig | client | 0x00473F52 |
| should_use_aim_assist_sig | client | 0x0048F926 |
| aim_assist_enabled_sig | client | 0x0047410F |
| bsp_poly_movsx_sig | client | 0x00556223 |
| bsp_poly_movsx_2_sig | client | 0x005561A0 |
| bsp_poly_another_limit_sig | client | 0x0051F467 |
| bsp_poly_bsp_render_calls_sig | client | 0x0050F9B6 |
| bsp_poly_demo_sig | client_bsp_poly_demo | 0x00555D7B |
| camera_shake_sig | client | 0x004CC4BF |
| memory_allocation_amount_sig | client | 0x00445257 |
| fix_counters_sig | client | 0x004B2F69 |
| fix_counters_timer_begin_sig | client | 0x004B1100 |
| fix_counters_timer_end_sig | client | 0x004B1385 |
| fix_counters_w_sig | client | 0x004B0055 |
| fix_counters_h_sig | client | 0x004B0079 |
| hud_static_element_highres_sig | client | 0x004AFBE2 |
| hud_meter_element_highres_sig | client | 0x004AF266 |
| hud_number_element_highres_sig | client | 0x004AF5AD |
| hud_mask_bitmap_scale_sig | client | 0x0053002C |
| hud_multi_marker_bitmap_scale_sig | client | 0x00497B97 |
| hud_nav_marker_number_offset_w_sig | client | 0x004B2E56 |
| hud_nav_marker_number_offset_h_sig | client | 0x004B2EBB |
| hud_weapon_draw_static_element_sig | client | 0x004B5C69 |
| hud_weapon_draw_meter_element_sig | client | 0x004B5CD8 |
| hud_weapon_draw_number_element_sig | client | 0x004B5E03 |
| hud_weapon_draw_overlay_element_sig | client | 0x004B5E87 |
| hud_canvas_scale_1_sig | client | 0x004AEAAF |
| hud_canvas_scale_2_sig | client | 0x004AEB7E |
| hud_numbers_offset_sig | client | 0x004B2F04 |
| hud_numbers_canvas_size_sig | client | 0x004B2B5D |
| hud_damage_indicator_top_sig | client | 0x004B4948 |
| hud_damage_indicator_left_sig | client | 0x004B496B |
| hud_damage_indicator_bottom_sig | client | 0x004B4988 |
| hud_damage_indicator_right_sig | client | 0x004B49AF |
| hud_gametype_indicator_draw_1_sig | client | 0x004B482D |
| hud_gametype_indicator_draw_2_sig | client | 0x004B4876 |
| decal_draw_vertices_sig | client | 0x0051E776 |
| decal_vertex_buffer_sig | client | 0x0051DE34 |
| decal_fog_hack_sig | client | 0x0051E0FC |
| game_state_before_save_sig | client | 0x004CABEA |
| weapon_swap_ticks_sig | client_swap_non_custom | 0 |
| weapon_swap_ticks_custom_sig | client_swap_custom | 0x00474521 |
| lens_scale_sig | client_sun | 0x005298AB |
| model_lod_sig | client_lod | 0x004DA4D5 |
| model_lod_skip_sig | client_lod | 0x004DA4F7 |
| diagonals_sig | client_diagonals | 0x00473C3A |
| auto_center_sig | client | 0x0047512A |
| fp_cam_tick_rate_sig | client_interpolate | 0x00560397 |
| fp_interp_sig | client_interpolate | 0x00496A04 |
| version_join_sig | client_retail | 0x004DC370 |
| prepare_challenge_packet_sig | client_retail | 0x004E1F7D |
| prepare_challenge_packet_size_sig | client_retail | 0x004DCAA0 |
| packet_data_sig | client_retail | 0x004DE619 |
| widescreen_scope_sig | client_widescreen | 0x0052FF03 |
| widescreen_element_scaling_sig | client_widescreen | 0x00520235 |
| widescreen_element_position_hud_sig | client_widescreen | 0x004B02C8 |
| widescreen_element_position_multitexture_overlay_sig | client_widescreen | 0x004B0C6D |
| widescreen_element_position_motion_sensor_sig | client_widescreen | 0x004B41A3 |
| widescreen_element_position_menu_sig | client_widescreen | 0x0049BD7E |
| widescreen_element_position_letterbox_sig | client_widescreen | 0x0044A2B3 |
| widescreen_text_scaling_sig | client_widescreen | 0x00534A10 |
| widescreen_console_input_sig | client_widescreen | 0x004997A4 |
| widescreen_menu_text_sig | client | 0x0049E4CA |
| widescreen_menu_text_2_sig | client | 0x0049EA09 |
| widescreen_menu_text_icon_sig | client | 0x0049E3E4 |
| widescreen_menu_text_icon_draw_text_sig | client | 0x0049DE21 |
| widescreen_text_max_x_sig | client_widescreen | 0x00518479 |
| widescreen_text_f1_sig | client_full | 0x00466464 |
| widescreen_text_f1_demo_sig | client_demo | 0 |
| widescreen_text_pgcr_sig | client | 0x0045E07E |
| widescreen_text_cutscene_sig | client | 0x0044A79D |
| widescreen_text_tab_sig | client_widescreen | 0x0045E329 |
| widescreen_element_motion_sensor_scaling_sig | client_widescreen | 0x0052F350 |
| widescreen_text_stare_name_sig | client_widescreen | 0x00462B2E |
| widescreen_text_f3_name_sig | client_widescreen_custom_edition | 0x004AD811 |
| widescreen_nav_marker_sig | client_widescreen | 0x00463A64 |
| widescreen_nav_marker_sp_sig | client_widescreen | 0x004B30DD |
| widescreen_text_f2_text_position_heading_sig | client_widescreen_custom_edition | 0x00467FA3 |
| widescreen_text_f2_text_position_motd_sig | client_widescreen_custom_edition | 0x0046677A |
| widescreen_text_f2_text_position_motd_body_sig | client_widescreen_custom_edition | 0x004667CC |
| widescreen_text_f2_text_position_rules_1_sig | client_widescreen_custom_edition | 0x004669EA |
| widescreen_text_f2_text_position_rules_2_sig | client_widescreen_custom_edition | 0x00467804 |
| widescreen_text_f2_text_position_rules_3_sig | client_widescreen_custom_edition | 0x00467C8B |
| widescreen_text_f2_text_position_rules_4_sig | client_widescreen_custom_edition | 0x00467FE3 |
| widescreen_text_f2_text_position_rules_4_left_x_sig | client_widescreen_custom_edition | 0x00467F8C |
| widescreen_teammate_indicator_sig | client_widescreen | 0x00497CE8 |
| widescreen_hud_pickup_icon_sig | client_widescreen | 0x004B0E68 |
| widescreen_text_loading_screen_sig | client_widescreen | 0x0049A57A |
| widescreen_screen_effect_sig | client_widescreen | 0x00530970 |
| widescreen_text_f1_server_name_position_sig | client_widescreen_f1 | 0x00468B13 |
| widescreen_text_f1_server_ip_position_sig | client_widescreen_f1 | 0x00468D8C |
| widescreen_console_tabs_sig | client_widescreen | 0x004998E7 |
| widescreen_cinematic_text_sig | client_widescreen | 0x0044A7A5 |
| widescreen_input_text_sig | client_widescreen | 0x004AC40E |
| widescreen_mouse_sig | client_widescreen | 0x0049A1D5 |
| widescreen_scanline_sig | client_widescreen | 0x005301E3 |
| widescreen_hud_number_draw | client_widescreen | 0x004B2F69 |
| letterbox_sig | client_letterbox | 0x0044A330 |
| client_drm_sig | client_full | 0x00544C2B |
| cinematic_screen_effect_sig | client | 0x0051AD10 |
| cinematic_globals_sig | client | 0x0044A50E |
| uncap_cinematic_sig | client_interpolate | 0x004CD3B3 |
| game_paused_sig | client | 0x004ACA79 |
| create_watson_process_sig | core | 0x00546C84 |
| kill_feed_sig | client_custom_chat | 0x00461590 |
| chat_open_sig | client_custom_chat | 0x004AD940 |
| multiplayer_message_sig | client_custom_chat | 0x004AE8A0 |
| on_multiplayer_chat_sig | client_custom_chat | 0x004AE365 |
| chat_out_sig | client_custom_chat | 0x004ADD40 |
| af_is_enabled_sig | client_af | 0x005216A9 |
| block_camera_shake_sig | client_camera_shake | 0x004CC46D |
| team_icon_background_name_sig | client_gametype_indicator | 0x004B4770 |
| team_icon_ctf_sig | client_gametype_indicator | 0x004B467A |
| team_icon_slayer_sig | client_gametype_indicator | 0x004B4735 |
| team_icon_oddball_sig | client_gametype_indicator | 0x004B46D7 |
| team_icon_king_sig | client_gametype_indicator | 0x004B46AC |
| team_icon_race_sig | client_gametype_indicator | 0x004B4706 |
| gametype_skip_draw_sig | client_gametype_indicator | 0x004B487E |
| gametype_draw_sig | client_gametype_indicator | 0x004B4592 |
| gametype_rules_sig | client_gametype_rules | 0x0045CDBD |
| hold_f1_sig | client_hold_f1 | 0x004640F5 |
| hud_kill_feed_sig | client_hud_kill_feed | 0x0046167C |
| hud_kill_feed_host_kill_sig | client_hud_kill_feed | 0x004612A0 |
| hud_kill_feed_host_betray_sig | client_hud_kill_feed | 0x004612A0 |
| novideo_sig | client | 0x00544858 |
| loading_screen_singleplayer_sig | client_loading_screen | 0x004CCBCF |
| loading_screen_host_sig | client_loading_screen | 0x004DC94F |
| loading_screen_join_sig | client_loading_screen | 0x004DCCCC |
| do_show_loading_screen_sig | client | 0x0049A370 |
| mouse_accel_1_sig | client_mouse_acceleration | 0x0048F7E2 |
| mouse_accel_2_sig | client_mouse_acceleration | 0x0048F818 |
| mouse_horiz_1_sig | client_mouse_sensitivity | 0x004906F0 |
| mouse_horiz_2_sig | client_mouse_sensitivity | 0x004906CB |
| mouse_vert_1_sig | client_mouse_sensitivity | 0x00490677 |
| mouse_vert_2_sig | client_mouse_sensitivity | 0x004906A1 |
| zoom_blur_1_sig | client_zoom_blur | 0x004975E1 |
| zoom_blur_2_sig | client_zoom_blur | 0x00497661 |
| zoom_blur_3_sig | client_zoom_blur | 0x00530B07 |
| ammo_counter_ss_sig | client_split_screen_hud | 0x004B5BC9 |
| hud_text_ss_sig | client_split_screen_hud | 0x004B198F |
| split_screen_hud_ss_sig | client_split_screen_hud | 0x004B37C6 |
| split_screen_motion_sensor_sweeper_scale_sig | client_split_screen_hud | 0x0052F435 |
| split_screen_reticle_position_scaling_sig | client_split_screen_hud | 0x004B6141 |
| split_screen_reticle_scaling_sig | client_split_screen_hud | 0x004B6325 |
| split_screen_split_screen_scope_mask_null_sig | client_split_screen_hud | 0x00497930 |
| split_screen_split_screen_scope_mask_load_sig | client_split_screen_hud | 0x00497582 |
| console_prompt_color_sig | client_console_prompt_color_full | 0x004C96E1 |
| console_prompt_color_demo_sig | client_console_prompt_color_demo | 0 |
| ss_elements_sig_a | client_score_screen | 0x004662C2 |
| ss_elements_sig_b | client_score_screen | 0x004662F0 |
| ss_score_position_sig | client_score_screen | 0x00466405 |
| ss_score_background_sig | client_score_screen | 0x00468317 |
| ss_elements_font_demo_sig | client_score_screen_font_demo | 0 |
| name_font_sig | client_name_font | 0x00462A9C |
| name_look_timing_dec_sig | client | 0x0045EF7E |
| name_look_timing_inc_sig | client | 0x0045EF9F |
| server_list_query_info_sig | client_retail | 0x004B9270 |
| scoreboard_non_ce_timing_sig | client_scoreboard_non_ce | 0 |
| scoreboard_ce_timing_sig | client_scoreboard_ce | 0x0045FD6C |
| f2_ce_timing_sig | client_scoreboard_ce | 0x0045FE5A |
| join_server_ip_text_sig | client_server_ip | 0x004DFCF3 |
| f1_ip_text_render_call_sig | client_server_ip | 0x00468E02 |
| create_server_ip_text_sig | client_server_ip | 0x004A5E09 |
| analog_input_sig | client_deadzones | 0x00494E54 |
| control_bitmask_sig | client_auto_uncrouch | 0x0047444B |
| blue_32bit_color_sig | client | 0 |
| force_crash_demo_sig | client_demo | 0x00544B71 |
| first_person_node_base_address_sig | client | 0x00496C10 |
| build_string_sig | core | 0x0053B336 |
| auto_save_mode_sig | client | 0 |
| read_map_file_data_sig | core | 0x00443595 |
| map_load_multiplayer_sig | core | 0x004DF0E3 |
| close_server_connection_sig | client | 0x0049A5FD |
| server_join_progress_text_sig | client | 0x0049A69B |
| server_join_established_text_sig | client | 0x0049A6D0 |
| esrb_text_sig | client | 0x0049A7B0 |
| do_not_lowercase_script_sig | core | 0x0048C871 |
| uncompressed_sound_fix_sig | client | 0x0054F92D |
| spectate_armor_color_full_sig | client_spectate_full | 0x004952AE |
| spectate_armor_color_demo_sig | client_spectate_demo | 0 |
| spectate_motion_sensor_sig | client_spectate | 0x004B7244 |
| spectate_fp_animation_1_sig | client_spectate | 0x00496E7F |
| spectate_fp_animation_2_sig | client_spectate | 0x00496DFF |
| spectate_fp_weapon_full_sig | client_spectate_full | 0x00495195 |
| spectate_fp_weapon_demo_sig | client_spectate_demo | 0 |
| spectate_fp_camera_position_sig | client_spectate | 0x00474C00 |
| spectate_fp_hide_player_sig | client_spectate | 0x0051237B |
| spectate_reticle_team_full_sig | client_spectate_full | 0x0045A2A8 |
| spectate_reticle_team_demo_sig | client_spectate_demo | 0 |
| spectate_hud_sig | client_spectate | 0x004B5210 |
| spectate_grenade_hud_sig | client_spectate | 0x004B53AA |
| spectate_health_hud_sig | client_spectate | 0x004B374E |
| spectate_turning_sig | client_spectate | 0x00474A74 |
| spectate_death_cam_full_sig | client_spectate_full | 0x00446766 |
| spectate_death_cam_demo_sig | client_spectate_demo | 0 |
| spectate_cull_effects_sig | client_spectate | 0x004525AA |
| extended_description_index_sig | client | 0x004A930C |
| load_ui_widget_sig | client | 0x0049AA00 |
| load_main_menu_sig | client_full | 0x0049B980 |
| load_main_menu_demo_sig | client_demo | 0 |
| fix_biped_spawning_on_ui_sig | client_custom_edition | 0x005619B0 |
| chicago_multiply_sig | client | 0x00535674 |
| chicago_extended_multiply_sig | client | 0x00536250 |
| chicago_multiply2x_sig | client | 0x00535711 |
| chicago_extended_multiply2x_sig | client | 0x005362E8 |
| chicago_group_draw_function_sig | client | 0x00535922 |
| chicago_extended_group_draw_function_sig | client | 0x005364FC |
| transparent_decal_zbias_sig | client | 0x0051CC30 |
| transparent_geometry_draw_zbias | client | 0x00536DE7 |
| transparent_geometry_draw_reset_frus | client | 0x00538104 |
| rasterizer_set_frustum_z_func | client | 0x0051C640 |
| render_window_mirror_pass | client | 0x0050F680 |
| multitexture_overlay_sig | client_multitexture_overlays | 0x004AFC15 |
| multitexture_shader_index_sig | client | 0x00520BBA |
| multitexture_shader_ps_const_custom_sig | client_multitex_custom | 0x00520CA2 |
| multitexture_shader_ps_const_retail_sig | client_multitex_retail_demo | 0 |
| multitexture_set_texture_filtering_sig | client | 0x004B0657 |
| model_af_set_sampler_states_sig | client | 0x0052A46C |
| decal_af_set_sampler_states_sig | client | 0x0051E0A3 |
| glass_af_set_sampler_states_sig | client | 0x00537958 |
| chicago_af_set_sampler_states_sig | client | 0x0053528E |
| extended_af_set_sampler_states_sig | client | 0x00535E66 |
| plasma_af_set_sampler_states_sig | client | 0x0052F9B1 |
| structure_af_set_sampler_states_sig | client_demo | 0 |
| d3d9_device_caps_sig | client | 0x0051A406 |
| af_level_sig | client_af | 0x005216D7 |
| render_targets_initialize_sig | client | 0x0052FB9C |
| render_targets_create_texture_sig | client | 0x0052FC23 |
| supported_bitmap_formats | client | 0x005272DB |
| on_game_loop_sig | client | 0x00544D59 |
| water_opacity_set_psh_consts_custom_sig | client_custom_edition | 0x00539959 |
| water_reflection_set_psh_consts_custom_sig | client_custom_edition | 0x00539E3E |
| water_reflection_draw_verticies_custom_sig | client_custom_edition | 0x00539E48 |
| water_opacity_set_psh_consts_retail_sig | client_retail_demo | 0 |
| water_reflection_set_psh_consts_retail_sig | client_retail_demo | 0 |
| water_reflection_draw_verticies_retail_sig | client_retail_demo | 0 |
| water_bumpmap_draw_sig | client_retail_demo | 0 |
| water_bumpmap_draw_2_sig | client | 0x00538C66 |
| water_bumpmap_vertices_sig | client_retail_demo | 0 |
| water_bumpmap_draw_ce_sig | client_custom_edition | 0x00538BD8 |
| water_bumpmap_vertices_ce_sig | client_custom_edition | 0x00538C42 |
| water_bumpmap_samplers_sig | client | 0x00539CD5 |
| water_bumpmap_update_sig | client | 0x0053951C |
| d3dx_effect_load_sig | client_retail_demo | 0 |
| vsh_collection_load_sig | client | 0x00533712 |
| effect_collection_load_sig | client_custom_edition | 0x00532CA7 |
| use_xbox_channel_order_sig | client | 0x0052D548 |
| set_alternate_bump_const_custom | client_custom_edition | 0x00522F2F |
| set_alternate_bump_const_retail | client_retail_demo | 0 |
| env_specular_light_spotlight_retail | client_retail_demo | 0 |
| env_specular_light_spotlight_custom | client_custom_edition | 0x00524E43 |
| env_specular_light_set_tex1 | client | 0x00524E63 |
| env_specular_light_set_tex3 | client | 0x00524E82 |
| env_specular_light_set_const_retail | client_retail_demo | 0 |
| env_specular_light_set_const_custom | client_custom_edition | 0x00524FBA |
| env_specular_lightmap_set_const_retail | client_retail_demo | 0 |
| env_specular_lightmap_set_const_custom | client_custom_edition | 0x005255F2 |
| env_specular_retail_const_table | client_retail_demo | 0 |
| glass_diffuse_set_psh | client_custom_edition | 0x00526B56 |
| glass_reflection_set_psh | client_custom_edition | 0x005268AB |
| glass_tint_draw_vertices | client | 0x00525F7A |
| glass_reflection_flat_set_psh | client_retail_demo | 0 |
| glass_reflection_set_psh_retail | client_retail_demo | 0 |
| cluster_sound_distance_func_sig | client | 0x00555650 |
| dynamic_vertices_sig | client | 0x0051AE8E |
| vertex_shaders_sig | client | 0x00524D84 |
| vertex_shader_permutations_sig | client | 0x00535A09 |
| vertex_shader_declaration_sig | client | 0x00525CE1 |
| global_frame_parameters_sig | client | 0x0053779D |
| rasterizer_globals_sig | client | 0x0051B440 |
| global_window_parameters_sig | client | 0x0052A4D5 |
| fog_enabled_sig | client | 0x0051B312 |
| global_rasterizer_data_sig | client | 0x00518FF5 |
| d3d_present_params_sig | client | 0x0051A8CF |
| local_random_seed_sig | client | 0x0044D1EA |
| rasterizer_debug_globals_sig | client | 0x00516843 |
| water_visible_for_window_flag_sig | client | 0x0051AED8 |
| model_sky_flag_sig | client | 0x0051225B |
| game_state_globals_sig | client | 0x0053B277 |
| current_bsp_tag_sig | client | 0x004F87DD |
| wind_globals_sig | client | 0x0045BA63 |
| lightmap_has_no_data_sig | client | 0x005229C5 |
| transparent_geometry_group_draw_sig | client | 0x00536740 |
| shader_get_vertex_shader_permutation_sig | client | 0x00543160 |
| rasterizer_set_framebuffer_blend_function_sig | client | 0x0051BE80 |
| rasterizer_set_texture_sig | client | 0x0051C060 |
| shader_texture_animation_evaluate_sig | client | 0x00543250 |
| rasterizer_transparent_geometry_group_draw_vertices_sig | client | 0x00536550 |
| periodic_function_evaluate_sig | client | 0x004CFDB0 |
| rasterizer_draw_dynamic_triangles_static_vertices_sig | client | 0x0051F8C0 |
| rasterizer_draw_dynamic_triangles_static_vertices2_sig | client | 0x0051FA10 |
| render_camera_build_frustum_sig | client | 0x00510550 |
| rasterizer_set_texture_direct_sig | client_custom_edition | 0x0051BF70 |
| rasterizer_set_texture_direct_d3dx_sig | client_retail_demo | 0x0051BF70 |
| rasterizer_set_texture_direct_d3d9_sig | client_retail_demo | 0 |
| rasterizer_set_model_skinning_sig | client | 0x0051C240 |
| rasterizer_memory_alloc_sig | client | 0x00517E00 |
| matrix4x3_multiply_sig | client | 0x004CF4D0 |
| matrix4x3_inverse_sig | client | 0x004CEBA0 |
| matrix4x3_transform_normal_sig | client | 0x004CF2C0 |
| matrix4x3_transform_point_sig | client | 0x004CF1E0 |
| rasterizer_set_up_node_parts_sig | client | 0x0052A080 |
| numeric_countdown_timer_get_sig | client | 0x005434C0 |
| transparent_shader_draw_switch_sig | client | 0x00536EAD |
| d3d9_present_frame_sig | client | 0x0051BCA7 |
| hud_meter_draw_start_sig | client | 0x00520596 |
| hud_meter_draw_end_sig | client | 0x005207CA |
| hud_meter_tint_mode_2_sig | client | 0x004AF482 |
| screen_effect_draw_masked_custom_sig | client_custom_edition | 0x0053120B |
| screen_effect_draw_nomask_custom_sig | client_custom_edition | 0x005313E0 |
| screen_effect_draw_masked_retail_sig | client_retail_demo | 0 |
| screen_effect_draw_nomask_retail_sig | client_retail_demo | 0 |
| screen_effect_set_render_targets | client_retail_demo | 0 |
| motion_sensor_draw_sweep_sig | client | 0x0052EF73 |
| motion_sensor_draw_sensor_sig | client | 0x0052F33C |
| motion_sensor_draw_mask_sig | client | 0x0052F208 |
| rasterizer_window_begin_sig | client | 0x0050F989 |
| rasterizer_model_begin_fp_sig | client | 0x0052A4AB |
| rasterizer_model_end_fp_sig | client | 0x0052E61D |
| rasterizer_transparent_geo_fp_begin_sig | client | 0x00518DF6 |
| rasterizer_transparent_geo_fp_end_sig | client | 0x00518E34 |
| lens_flares_draw_fp_begin_sig | client | 0x00517626 |
| lens_flares_draw_fp_end_sig | client | 0x00517D20 |
| lens_flare_occlusion_fp_begin_sig | client | 0x005174B8 |
| lens_flare_occlusion_fp_end_sig | client | 0x00517560 |
| effect_shader_set_technique_sig | client | 0x00536F2E |
| transparent_geometry_aux_buffer_unlock_sig | client | 0x00538357 |
| effect_shader_draw_vertices_sig | client_custom_edition | 0x00537829 |
| effect_shader_set_effect_sig | client_retail_demo | 0 |
| effect_shader_end_sig | client_retail_demo | 0 |
| pc_texture_table_sig | client | 0x00444E50 |
| d3d_create_texture_sig | client | 0x00444F7E |
| rasterizer_environmnet_texture_draw_sig | client_custom_edition | 0x00521BF1 |
| rasterizer_environmnet_texture_draw_retail_sig | client_retail_demo | 0 |
| reflection_mirror_const_retail_sig | client_retail_demo | 0 |
| reflection_mirror_const_custom_sig | client_custom_edition | 0x0052467A |
| reflection_const_retail_sig | client_retail_demo | 0 |
| reflection_const_custom_sig | client_custom_edition | 0x00523B79 |
| config_txt_function_ptr_sig | client | 0x00580B94 |
| d3d_lock_index_buffer_sig | client_invalid_lock | 0x0052FC89 |
| environment_fog_screen_pass_0_custom_sig | client_custom_edition | 0x0050FE22 |
| environment_fog_screen_pass_0_retail_sig | client_retail_demo | 0x0050FE22 |
| environment_fog_screen_pass_1_sig | client | 0x0050FE48 |
| environment_fog_screen_initialize_sig | client | 0x0051ABB0 |
| rasterizer_dispose_free_memory_sig | client | 0x00518CD0 |
| rasterizer_window_begin_lights_sig | client | 0x0051AED8 |
| rasterizer_model_begin_fog_sig | client | 0x0052A59A |
| rasterizer_model_draw_fog_sig | client | 0x0052E220 |
| rasterizer_model_end_fog_sig | client | 0x0052E600 |
| rasterizer_frame_begin_update_dt_sig | client | 0x0051AD72 |
| rasterizer_environment_lightmap_no_lightmap_sig | client | 0x005228AF |
| hud_timer_draw_init_numbers_sig | client | 0x004B1169 |
| shadow_convolve_border_draw_sig | client | 0x00533F85 |
| shadow_environment_model_draw_sig | client | 0x005344F3 |
| widget_occlusion_test_begin_sig | client_retail_demo | 0 |
| widget_occlusion_test_begin_ce_sig | client_custom_edition | 0x0053A58F |
| widget_sprite_begin_sig | client | 0x0053A7D5 |
| detail_object_begin_sig | client | 0x0051EDDC |
| model_draw_set_cc0_error_sig | client_custom_edition | 0x0052D844 |


### B.1 Tabla completa de sitios de uso

| Archivo | Línea | Signature | Operación |
|---|---:|---|---|
| chimera\chimera.cpp | 144 | write_path_sig | overwrite |
| chimera\chimera.cpp | 534 | map_server_path_1_sig | other |
| chimera\chimera.cpp | 838 | exec_init_sig | overwrite |
| chimera\annoyance\auto_get_list.cpp | 22 | auto_query_master_list_sig | other |
| chimera\annoyance\auto_get_list.cpp | 23 | auto_query_master_list_add_sig | other |
| chimera\annoyance\drm.cpp | 22 | client_drm_sig | other |
| chimera\annoyance\drm.cpp | 28 | server_drm_1_sig | other |
| chimera\annoyance\drm.cpp | 33 | server_drm_2_sig | other |
| chimera\annoyance\drm.cpp | 49 | cd_key_hash_sig | jmp_call |
| chimera\annoyance\exception_dialog.cpp | 13 | gathering_exception_sig | jmp_call |
| chimera\annoyance\keystone.cpp | 9 | load_keystone_sig | overwrite |
| chimera\annoyance\multi_instance.cpp | 19 | multiple_instance_2_sig | code |
| chimera\annoyance\novideo.cpp | 16 | novideo_sig | other |
| chimera\annoyance\registry.cpp | 10 | load_eula_sig | code |
| chimera\annoyance\registry.cpp | 11 | registry_check_1_sig | overwrite |
| chimera\annoyance\registry.cpp | 14 | registry_check_2_sig | code |
| chimera\annoyance\registry.cpp | 15 | registry_check_3_sig | code |
| chimera\annoyance\registry.cpp | 16 | registry_check_4_sig | code |
| chimera\annoyance\registry.cpp | 17 | gamma_sig | code |
| chimera\annoyance\tab_out_video.cpp | 16 | tab_out_video_1_sig | overwrite |
| chimera\annoyance\tab_out_video.cpp | 17 | tab_out_video_2_sig | overwrite |
| chimera\annoyance\tab_out_video.cpp | 18 | tab_out_video_3_sig | overwrite |
| chimera\annoyance\tab_out_video.cpp | 20 | tab_out_video_1_sig | other |
| chimera\annoyance\tab_out_video.cpp | 23 | renderer_begin_scene_reacquire_device_subroutine_sig | override |
| chimera\annoyance\update.cpp | 17 | check_for_update_fn_call_sig | other |
| chimera\annoyance\update.cpp | 22 | update_already_checked_sig | other |
| chimera\annoyance\watson.cpp | 9 | create_watson_process_sig | other |
| chimera\command\client\controller\aim_assist.cpp | 10 | aim_assist_enabled_sig | other |
| chimera\command\client\controller\auto_uncrouch.cpp | 53 | control_bitmask_sig | other |
| chimera\command\client\controller\block_button_quotes.cpp | 16 | quote_left_sig | other |
| chimera\command\client\controller\block_button_quotes.cpp | 17 | quote_right_sig | other |
| chimera\command\client\controller\deadzones.cpp | 49 | analog_input_sig | other |
| chimera\command\client\controller\diagonals.cpp | 22 | diagonals_sig | other |
| chimera\command\client\debug\budget.cpp | 79 | visible_object_count_sig | other |
| chimera\command\client\debug\budget.cpp | 81 | visible_object_limit_1_sig | other |
| chimera\command\client\debug\budget.cpp | 87 | bsp_poly_count_sig | other |
| chimera\command\client\debug\show_coordinates.cpp | 40 | camera_rotation_sig | other |
| chimera\command\client\debug\show_coordinates.cpp | 41 | camera_rotation_sig | other |
| chimera\command\client\enhancement\block_extra_weapon.cpp | 26 | spectate_fp_camera_position_sig | other |
| chimera\command\client\enhancement\block_extra_weapon.cpp | 120 | client_switch_weapon_sig | other |
| chimera\command\client\enhancement\block_extra_weapon.cpp | 130 | client_switch_weapon_sig | other |
| chimera\command\client\enhancement\set_name.cpp | 23 | player_name_sig | other |
| chimera\command\client\enhancement\throttle_fps.cpp | 74 | d3d9_present_frame_sig | jmp_call |
| chimera\command\client\mouse\block_mouse_acceleration.cpp | 18 | mouse_accel_1_sig | other |
| chimera\command\client\mouse\block_mouse_acceleration.cpp | 19 | mouse_accel_2_sig | other |
| chimera\command\client\mouse\mouse_sensitivity.cpp | 21 | mouse_horiz_1_sig | other |
| chimera\command\client\mouse\mouse_sensitivity.cpp | 22 | mouse_horiz_2_sig | other |
| chimera\command\client\mouse\mouse_sensitivity.cpp | 23 | mouse_vert_1_sig | other |
| chimera\command\client\mouse\mouse_sensitivity.cpp | 24 | mouse_vert_2_sig | other |
| chimera\command\client\server\spam_to_join.cpp | 29 | do_show_loading_screen_sig | other |
| chimera\command\client\server\spam_to_join.cpp | 121 | on_error_box_sig | other |
| chimera\command\client\server\spectate.cpp | 50 | spectate_fp_camera_position_sig | other |
| chimera\command\client\server\spectate.cpp | 233 | spectate_motion_sensor_sig | other |
| chimera\command\client\server\spectate.cpp | 234 | spectate_fp_animation_1_sig | other |
| chimera\command\client\server\spectate.cpp | 235 | spectate_fp_animation_2_sig | other |
| chimera\command\client\server\spectate.cpp | 237 | spectate_fp_hide_player_sig | other |
| chimera\command\client\server\spectate.cpp | 239 | spectate_hud_sig | other |
| chimera\command\client\server\spectate.cpp | 240 | spectate_grenade_hud_sig | other |
| chimera\command\client\server\spectate.cpp | 241 | spectate_health_hud_sig | other |
| chimera\command\client\server\spectate.cpp | 242 | spectate_turning_sig | other |
| chimera\command\client\server\spectate.cpp | 244 | spectate_cull_effects_sig | other |
| chimera\command\client\visual\af.cpp | 19 | af_is_enabled_sig | other |
| chimera\command\client\visual\block_camera_shake.cpp | 18 | block_camera_shake_sig | other |
| chimera\command\client\visual\block_gametype_rules.cpp | 18 | gametype_rules_sig | other |
| chimera\command\client\visual\block_hold_f1.cpp | 18 | hold_f1_sig | other |
| chimera\command\client\visual\block_letterbox.cpp | 19 | letterbox_sig | other |
| chimera\command\client\visual\block_loading_screen.cpp | 18 | loading_screen_singleplayer_sig | other |
| chimera\command\client\visual\block_loading_screen.cpp | 19 | loading_screen_host_sig | other |
| chimera\command\client\visual\block_loading_screen.cpp | 20 | loading_screen_join_sig | other |
| chimera\command\client\visual\block_multitexture_overlays.cpp | 18 | multitexture_overlay_sig | other |
| chimera\command\client\visual\block_server_ip.cpp | 18 | join_server_ip_text_sig | other |
| chimera\command\client\visual\block_server_ip.cpp | 19 | f1_ip_text_render_call_sig | other |
| chimera\command\client\visual\block_server_ip.cpp | 20 | create_server_ip_text_sig | other |
| chimera\command\client\visual\block_zoom_blur.cpp | 20 | zoom_blur_1_sig | other |
| chimera\command\client\visual\block_zoom_blur.cpp | 21 | zoom_blur_2_sig | other |
| chimera\command\client\visual\camo_fix.cpp | 21 | alpha_blend_camo_sig | other |
| chimera\command\client\visual\camo_fix.cpp | 22 | dart_1_sig | other |
| chimera\command\client\visual\camo_fix.cpp | 23 | dart_2_sig | other |
| chimera\command\client\visual\camo_fix.cpp | 24 | nvidia_camo_1_sig | other |
| chimera\command\client\visual\camo_fix.cpp | 25 | nvidia_camo_2_sig | other |
| chimera\command\client\visual\camo_fix.cpp | 26 | nvidia_camo_3_sig | other |
| chimera\command\client\visual\console_prompt_color.cpp | 16 | console_prompt_color_demo_sig | other |
| chimera\command\client\visual\console_prompt_color.cpp | 19 | console_prompt_color_sig | other |
| chimera\command\client\visual\meme_zone.cpp | 23 | widescreen_text_scaling_sig | overwrite |
| chimera\command\client\visual\meme_zone.cpp | 24 | widescreen_element_motion_sensor_scaling_sig | overwrite |
| chimera\command\client\visual\meme_zone.cpp | 25 | widescreen_element_scaling_sig | overwrite |
| chimera\command\client\visual\simple_score_screen.cpp | 19 | ss_elements_sig_a | other |
| chimera\command\client\visual\simple_score_screen.cpp | 20 | ss_elements_sig_b | other |
| chimera\command\client\visual\simple_score_screen.cpp | 21 | ss_score_background_sig | other |
| chimera\command\client\visual\simple_score_screen.cpp | 22 | ss_score_position_sig | other |
| chimera\command\client\visual\split_screen_hud.cpp | 18 | ammo_counter_ss_sig | other |
| chimera\command\client\visual\split_screen_hud.cpp | 19 | hud_text_ss_sig | other |
| chimera\command\client\visual\split_screen_hud.cpp | 20 | split_screen_hud_ss_sig | other |
| chimera\command\client\visual\split_screen_hud.cpp | 21 | split_screen_motion_sensor_sweeper_scale_sig | other |
| chimera\command\client\visual\split_screen_hud.cpp | 22 | split_screen_reticle_position_scaling_sig | other |
| chimera\command\client\visual\split_screen_hud.cpp | 23 | split_screen_reticle_scaling_sig | other |
| chimera\command\client\visual\split_screen_hud.cpp | 24 | split_screen_split_screen_scope_mask_null_sig | other |
| chimera\command\client\visual\split_screen_hud.cpp | 25 | split_screen_split_screen_scope_mask_load_sig | other |
| chimera\command\client\visual\uncap_cinematic.cpp | 16 | uncap_cinematic_sig | other |
| chimera\command\core\debug\devmode.cpp | 18 | devmode_sig | other |
| chimera\command\core\debug\devmode.cpp | 43 | devmode_retail_sig | other |
| chimera\command\core\debug\tps.cpp | 17 | tick_rate_sig | other |
| chimera\command\core\server\allow_all_passengers.cpp | 12 | vehicle_team_final_boss_sig | rollback |
| chimera\command\core\server\allow_all_passengers.cpp | 16 | vehicle_team_final_boss_sig | overwrite |
| chimera\command\core\server\block_equipment_rotation.cpp | 17 | weapon_rotation_spawn_sig | other |
| chimera\console\console.cpp | 202 | console_call_sig | other |
| chimera\console\console.cpp | 207 | on_tab_completion_sig | other |
| chimera\console\console.cpp | 215 | global_list_custom_edition_sig | other |
| chimera\console\console.cpp | 236 | console_block_error_sig | other |
| chimera\console\console.cpp | 243 | console_block_error_sig | rollback |
| chimera\console\console.cpp | 306 | suspend_if_paused_sig | overwrite |
| chimera\console\console.cpp | 312 | console_enabled_sig | other |
| chimera\console\console.cpp | 328 | console_enabled_sig | other |
| chimera\console\console.cpp | 336 | console_buffer_sig | other |
| chimera\console\console.cpp | 344 | console_enabled_sig | other |
| chimera\console\console.cpp | 365 | console_fade_call_sig | overwrite |
| chimera\console\console.cpp | 425 | console_prompt_color_demo_sig | other |
| chimera\console\console.cpp | 428 | console_prompt_color_sig | other |
| chimera\console\console.cpp | 565 | console_out_copy_demo_sig | override |
| chimera\console\console.cpp | 568 | console_out_copy_sig | override |
| chimera\console\console.cpp | 572 | console_cls_sig | jmp_call |
| chimera\custom_chat\custom_chat.cpp | 82 | multiplayer_message_sig | code |
| chimera\custom_chat\custom_chat.cpp | 86 | on_multiplayer_chat_sig | jmp_call |
| chimera\custom_chat\custom_chat.cpp | 91 | chat_open_sig | override |
| chimera\custom_chat\custom_chat.cpp | 95 | on_key_press_sig | jmp_call |
| chimera\custom_chat\custom_chat.cpp | 102 | kill_feed_sig | override |
| chimera\custom_chat\custom_chat.cpp | 105 | hud_kill_feed_sig | other |
| chimera\custom_chat\custom_chat.cpp | 106 | hud_kill_feed_host_kill_sig | other |
| chimera\custom_chat\custom_chat.cpp | 107 | hud_kill_feed_host_betray_sig | other |
| chimera\custom_chat\custom_chat.cpp | 688 | on_key_press_sig | other |
| chimera\custom_chat\custom_chat.cpp | 835 | key_press_mov_sig | other |
| chimera\event\camera.cpp | 76 | on_camera_sig | jmp_call |
| chimera\event\connect.cpp | 59 | on_connect_sig | override |
| chimera\event\d3d9_end_scene.cpp | 51 | d3d9_call_end_scene_sig | jmp_call |
| chimera\event\d3d9_reset.cpp | 51 | d3d9_call_reset_sig | jmp_call |
| chimera\event\damage.cpp | 67 | apply_damage_sig | override |
| chimera\event\frame.cpp | 77 | on_frame_sig | jmp_call |
| chimera\event\game_loop.cpp | 76 | on_game_loop_sig | jmp_call |
| chimera\event\map_load.cpp | 57 | on_map_load_client_sig | jmp_call |
| chimera\event\revert.cpp | 52 | revert_sig | jmp_call |
| chimera\event\tick.cpp | 82 | on_tick_sig | jmp_call |
| chimera\event\tick.cpp | 88 | tick_rate_sig | other |
| chimera\event\tick.cpp | 94 | tick_rate_sig | other |
| chimera\event\tick.cpp | 104 | game_speed_sig | other |
| chimera\event\tick.cpp | 112 | tick_counter_sig | other |
| chimera\event\tick.cpp | 126 | tick_progress_sig | other |
| chimera\fix\abolish_safe_mode.cpp | 17 | auto_save_mode_sig | other |
| chimera\fix\abolish_safe_mode.cpp | 23 | config_txt_function_ptr_sig | other |
| chimera\fix\af.cpp | 117 | model_af_set_sampler_states_sig | other |
| chimera\fix\af.cpp | 118 | d3d9_device_caps_sig | other |
| chimera\fix\af.cpp | 122 | af_is_enabled_sig | other |
| chimera\fix\af.cpp | 135 | model_af_set_sampler_states_sig | jmp_call |
| chimera\fix\af.cpp | 136 | decal_af_set_sampler_states_sig | jmp_call |
| chimera\fix\af.cpp | 137 | glass_af_set_sampler_states_sig | jmp_call |
| chimera\fix\af.cpp | 138 | chicago_af_set_sampler_states_sig | jmp_call |
| chimera\fix\af.cpp | 139 | extended_af_set_sampler_states_sig | jmp_call |
| chimera\fix\af.cpp | 140 | plasma_af_set_sampler_states_sig | jmp_call |
| chimera\fix\af.cpp | 143 | structure_af_set_sampler_states_sig | jmp_call |
| chimera\fix\af.cpp | 153 | af_level_sig | overwrite |
| chimera\fix\aim_assist.cpp | 18 | should_use_aim_assist_sig | other |
| chimera\fix\aim_assist.cpp | 23 | aim_assist_sig | other |
| chimera\fix\auto_center.cpp | 12 | auto_center_sig | overwrite |
| chimera\fix\auto_center.cpp | 28 | auto_center_sig | rollback |
| chimera\fix\biped_ui_spawn.cpp | 12 | fix_biped_spawning_on_ui_sig | other |
| chimera\fix\bitmap_formats.cpp | 61 | supported_bitmap_formats | other |
| chimera\fix\bitmap_formats.cpp | 62 | supported_bitmap_formats | other |
| chimera\fix\bitmap_formats.cpp | 69 | d3d_create_texture_sig | jmp_call |
| chimera\fix\blue_32bit_color_fix.cpp | 10 | blue_32bit_color_sig | other |
| chimera\fix\bullshit_server_data.cpp | 12 | read_query_value_sig | other |
| chimera\fix\camera_shake_fix.cpp | 63 | camera_shake_sig | jmp_call |
| chimera\fix\checkpoint_fix.cpp | 35 | checkpoint_func_sig | other |
| chimera\fix\checkpoint_fix.cpp | 36 | checkpoint_sig | other |
| chimera\fix\checkpoint_fix.cpp | 37 | checkpoint_sig | other |
| chimera\fix\checkpoint_fix.cpp | 38 | checkpoint_sig | other |
| chimera\fix\checkpoint_fix.cpp | 41 | checkpoint_sig | override |
| chimera\fix\chicago_fix.cpp | 169 | transparent_shader_draw_switch_sig | other |
| chimera\fix\chicago_fix.cpp | 170 | transparent_shader_draw_switch_sig | other |
| chimera\fix\chicago_fix.cpp | 180 | chicago_multiply_sig | jmp_call |
| chimera\fix\chicago_fix.cpp | 181 | chicago_multiply2x_sig | jmp_call |
| chimera\fix\chicago_fix.cpp | 182 | chicago_extended_multiply_sig | jmp_call |
| chimera\fix\chicago_fix.cpp | 183 | chicago_extended_multiply2x_sig | jmp_call |
| chimera\fix\chicago_fix.cpp | 187 | chicago_group_draw_function_sig | jmp_call |
| chimera\fix\chicago_fix.cpp | 188 | chicago_extended_group_draw_function_sig | jmp_call |
| chimera\fix\contrail_fix.cpp | 223 | contrail_update_sig | other |
| chimera\fix\contrail_fix.cpp | 224 | contrail_update_func_sig | other |
| chimera\fix\contrail_fix.cpp | 225 | contrail_interpolation_fix_sig | other |
| chimera\fix\contrail_fix.cpp | 226 | contrail_skip_sig | other |
| chimera\fix\countdown_timer_fix.cpp | 13 | hud_timer_draw_init_numbers_sig | jmp_call |
| chimera\fix\custom_map_lobby_fix.cpp | 10 | custom_map_retail_sig | other |
| chimera\fix\death_reset_time.cpp | 22 | death_timer_reset_sig | other |
| chimera\fix\decal_fix.cpp | 147 | decal_draw_vertices_sig | jmp_call |
| chimera\fix\decal_fix.cpp | 148 | decal_fog_hack_sig | other |
| chimera\fix\decal_fix.cpp | 156 | decal_vertex_buffer_sig | other |
| chimera\fix\decal_fix.cpp | 159 | game_state_before_save_sig | other |
| chimera\fix\descope_fix.cpp | 26 | descope_fix_sig | other |
| chimera\fix\descope_fix.cpp | 72 | descope_fix_sig | other |
| chimera\fix\effect_shader_fix.cpp | 158 | effect_shader_set_technique_sig | override |
| chimera\fix\effect_shader_fix.cpp | 160 | transparent_geometry_aux_buffer_unlock_sig | other |
| chimera\fix\effect_shader_fix.cpp | 163 | effect_shader_draw_vertices_sig | jmp_call |
| chimera\fix\effect_shader_fix.cpp | 166 | effect_shader_set_effect_sig | override |
| chimera\fix\effect_shader_fix.cpp | 167 | effect_shader_end_sig | other |
| chimera\fix\effect_shader_fix.cpp | 171 | transparent_geometry_aux_buffer_unlock_sig | jmp_call |
| chimera\fix\extended_description_fix.cpp | 10 | extended_description_index_sig | other |
| chimera\fix\extend_limits.cpp | 33 | bsp_poly_1_sig | other |
| chimera\fix\extend_limits.cpp | 34 | bsp_poly_2_sig | other |
| chimera\fix\extend_limits.cpp | 35 | bsp_poly_3_sig | other |
| chimera\fix\extend_limits.cpp | 36 | bsp_poly_4_sig | other |
| chimera\fix\extend_limits.cpp | 37 | bsp_poly_5_sig | other |
| chimera\fix\extend_limits.cpp | 38 | bsp_poly_6_sig | other |
| chimera\fix\extend_limits.cpp | 39 | bsp_poly_7_sig | other |
| chimera\fix\extend_limits.cpp | 40 | bsp_poly_8_sig | other |
| chimera\fix\extend_limits.cpp | 41 | bsp_poly_9_sig | other |
| chimera\fix\extend_limits.cpp | 42 | bsp_poly_10_sig | other |
| chimera\fix\extend_limits.cpp | 43 | bsp_poly_11_sig | other |
| chimera\fix\extend_limits.cpp | 44 | bsp_poly_12_sig | other |
| chimera\fix\extend_limits.cpp | 45 | bsp_poly_13_sig | other |
| chimera\fix\extend_limits.cpp | 47 | bsp_poly_count_sig | other |
| chimera\fix\extend_limits.cpp | 48 | bsp_poly_limit_1_sig | other |
| chimera\fix\extend_limits.cpp | 49 | bsp_poly_limit_2_sig | other |
| chimera\fix\extend_limits.cpp | 50 | bsp_poly_limit_3_sig | other |
| chimera\fix\extend_limits.cpp | 51 | bsp_poly_movsx_sig | other |
| chimera\fix\extend_limits.cpp | 52 | bsp_poly_movsx_2_sig | other |
| chimera\fix\extend_limits.cpp | 54 | visible_object_list_1_sig | other |
| chimera\fix\extend_limits.cpp | 55 | visible_object_list_2_sig | other |
| chimera\fix\extend_limits.cpp | 56 | visible_object_list_3_sig | other |
| chimera\fix\extend_limits.cpp | 57 | visible_object_ptr_sig | other |
| chimera\fix\extend_limits.cpp | 59 | visible_object_limit_1_sig | other |
| chimera\fix\extend_limits.cpp | 60 | visible_object_limit_2_sig | other |
| chimera\fix\extend_limits.cpp | 62 | draw_distance_sig | other |
| chimera\fix\extend_limits.cpp | 87 | bsp_poly_demo_sig | other |
| chimera\fix\fixed_function.cpp | 92 | shadow_convolve_border_draw_sig | other |
| chimera\fix\fixed_function.cpp | 93 | shadow_environment_model_draw_sig | other |
| chimera\fix\fixed_function.cpp | 101 | widget_occlusion_test_begin_ce_sig | other |
| chimera\fix\fixed_function.cpp | 104 | widget_occlusion_test_begin_sig | other |
| chimera\fix\fixed_function.cpp | 107 | widget_sprite_begin_sig | other |
| chimera\fix\fixed_function.cpp | 112 | detail_object_begin_sig | other |
| chimera\fix\force_crash.cpp | 12 | force_crash_demo_sig | other |
| chimera\fix\fov_fix.cpp | 19 | fix_fov_sig | other |
| chimera\fix\fov_fix.cpp | 20 | fix_fov_zoom_blur_1_sig | other |
| chimera\fix\fov_fix.cpp | 21 | fix_fov_zoom_blur_2_sig | other |
| chimera\fix\fp_model.cpp | 39 | first_person_node_base_address_sig | other |
| chimera\fix\fp_model.cpp | 115 | rasterizer_window_begin_sig | jmp_call |
| chimera\fix\fp_model.cpp | 119 | rasterizer_model_begin_fp_sig | jmp_call |
| chimera\fix\fp_model.cpp | 120 | rasterizer_model_end_fp_sig | jmp_call |
| chimera\fix\fp_model.cpp | 124 | rasterizer_transparent_geo_fp_begin_sig | jmp_call |
| chimera\fix\fp_model.cpp | 125 | rasterizer_transparent_geo_fp_end_sig | jmp_call |
| chimera\fix\fp_model.cpp | 129 | lens_flares_draw_fp_begin_sig | jmp_call |
| chimera\fix\fp_model.cpp | 130 | lens_flares_draw_fp_end_sig | jmp_call |
| chimera\fix\fp_model.cpp | 134 | lens_flare_occlusion_fp_begin_sig | jmp_call |
| chimera\fix\fp_model.cpp | 135 | lens_flare_occlusion_fp_end_sig | jmp_call |
| chimera\fix\fp_reverb.cpp | 60 | first_person_reverb_1_sig | other |
| chimera\fix\fp_reverb.cpp | 61 | first_person_reverb_2_sig | other |
| chimera\fix\fp_reverb.cpp | 74 | first_person_reverb_1_sig | rollback |
| chimera\fix\fp_reverb.cpp | 75 | first_person_reverb_2_sig | rollback |
| chimera\fix\gametype_indicator_memes.cpp | 76 | gametype_skip_draw_sig | other |
| chimera\fix\gametype_indicator_memes.cpp | 77 | gametype_draw_sig | override |
| chimera\fix\gametype_indicator_memes.cpp | 82 | team_icon_background_name_sig | other |
| chimera\fix\gametype_indicator_memes.cpp | 86 | team_icon_ctf_sig | other |
| chimera\fix\gametype_indicator_memes.cpp | 90 | team_icon_slayer_sig | other |
| chimera\fix\gametype_indicator_memes.cpp | 94 | team_icon_oddball_sig | other |
| chimera\fix\gametype_indicator_memes.cpp | 98 | team_icon_king_sig | other |
| chimera\fix\gametype_indicator_memes.cpp | 102 | team_icon_race_sig | other |
| chimera\fix\glass_fix.cpp | 57 | glass_diffuse_set_psh | other |
| chimera\fix\glass_fix.cpp | 62 | glass_reflection_set_psh | other |
| chimera\fix\glass_fix.cpp | 68 | glass_reflection_set_psh_retail | other |
| chimera\fix\glass_fix.cpp | 74 | glass_tint_draw_vertices | other |
| chimera\fix\hud_bitmap_scale.cpp | 222 | fix_counters_w_sig | override |
| chimera\fix\hud_bitmap_scale.cpp | 223 | fix_counters_h_sig | override |
| chimera\fix\hud_bitmap_scale.cpp | 226 | hud_static_element_highres_sig | jmp_call |
| chimera\fix\hud_bitmap_scale.cpp | 227 | hud_meter_element_highres_sig | jmp_call |
| chimera\fix\hud_bitmap_scale.cpp | 230 | hud_mask_bitmap_scale_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 237 | hud_multi_marker_bitmap_scale_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 244 | hud_nav_marker_number_offset_w_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 245 | hud_nav_marker_number_offset_h_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 255 | hud_weapon_draw_static_element_sig | jmp_call |
| chimera\fix\hud_bitmap_scale.cpp | 256 | hud_weapon_draw_meter_element_sig | jmp_call |
| chimera\fix\hud_bitmap_scale.cpp | 257 | hud_weapon_draw_number_element_sig | jmp_call |
| chimera\fix\hud_bitmap_scale.cpp | 258 | hud_weapon_draw_overlay_element_sig | jmp_call |
| chimera\fix\hud_bitmap_scale.cpp | 261 | hud_canvas_scale_1_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 262 | hud_canvas_scale_2_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 272 | hud_numbers_offset_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 273 | hud_numbers_canvas_size_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 281 | hud_damage_indicator_top_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 282 | hud_damage_indicator_left_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 283 | hud_damage_indicator_bottom_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 284 | hud_damage_indicator_right_sig | other |
| chimera\fix\hud_bitmap_scale.cpp | 302 | hud_gametype_indicator_draw_1_sig | jmp_call |
| chimera\fix\hud_bitmap_scale.cpp | 303 | hud_gametype_indicator_draw_2_sig | jmp_call |
| chimera\fix\hud_meters.cpp | 103 | hud_meter_draw_end_sig | other |
| chimera\fix\hud_meters.cpp | 107 | hud_meter_draw_start_sig | override |
| chimera\fix\hud_meters.cpp | 108 | hud_meter_tint_mode_2_sig | jmp_call |
| chimera\fix\index_buffer_fix.cpp | 12 | d3d_lock_index_buffer_sig | code |
| chimera\fix\internal_shaders.cpp | 37 | d3d9_device_caps_sig | other |
| chimera\fix\internal_shaders.cpp | 43 | d3dx_effect_load_sig | other |
| chimera\fix\internal_shaders.cpp | 50 | effect_collection_load_sig | other |
| chimera\fix\internal_shaders.cpp | 60 | vsh_collection_load_sig | other |
| chimera\fix\invalid_command_crash.cpp | 99 | get_global_index_sig | other |
| chimera\fix\invalid_command_crash.cpp | 100 | get_global_indices_map_load_sig | jmp_call |
| chimera\fix\jason_jones_hacks.cpp | 152 | hud_number_element_highres_sig | overwrite |
| chimera\fix\leak_descriptors.cpp | 14 | leak_file_descriptors_1_sig | other |
| chimera\fix\leak_descriptors.cpp | 17 | leak_file_descriptors_2_sig | other |
| chimera\fix\leak_descriptors.cpp | 20 | leak_file_descriptors_3_sig | other |
| chimera\fix\leak_descriptors.cpp | 25 | max_map_size_demo_1_sig | other |
| chimera\fix\leak_descriptors.cpp | 28 | max_map_size_demo_2_sig | other |
| chimera\fix\leak_descriptors.cpp | 33 | max_map_size_retail_1_sig | other |
| chimera\fix\leak_descriptors.cpp | 36 | max_map_size_retail_2_sig | other |
| chimera\fix\leak_descriptors.cpp | 41 | max_map_size_custom_1_sig | other |
| chimera\fix\leak_descriptors.cpp | 44 | max_map_size_custom_2_sig | other |
| chimera\fix\model_detail.cpp | 30 | model_lod_skip_sig | other |
| chimera\fix\model_detail.cpp | 31 | model_lod_sig | other |
| chimera\fix\motion_sensor_fix.cpp | 55 | motion_sensor_update_sig | other |
| chimera\fix\motion_sensor_fix.cpp | 61 | motion_sensor_draw_sweep_sig | other |
| chimera\fix\motion_sensor_fix.cpp | 62 | motion_sensor_draw_mask_sig | other |
| chimera\fix\motion_sensor_fix.cpp | 63 | motion_sensor_draw_sensor_sig | other |
| chimera\fix\multitexture_overlay_fix.cpp | 117 | multitexture_shader_index_sig | other |
| chimera\fix\multitexture_overlay_fix.cpp | 118 | multitexture_set_texture_filtering_sig | other |
| chimera\fix\multitexture_overlay_fix.cpp | 124 | multitexture_shader_ps_const_custom_sig | other |
| chimera\fix\multitexture_overlay_fix.cpp | 130 | multitexture_shader_ps_const_retail_sig | other |
| chimera\fix\name_fade.cpp | 26 | name_look_timing_dec_sig | other |
| chimera\fix\name_fade.cpp | 27 | name_look_timing_inc_sig | other |
| chimera\fix\pas_crash_fix.cpp | 15 | cluster_sound_distance_func_sig | other |
| chimera\fix\sane_defaults.cpp | 17 | default_settings_sig | other |
| chimera\fix\scoreboard_fade_fix.cpp | 92 | scoreboard_non_ce_timing_sig | other |
| chimera\fix\scoreboard_fade_fix.cpp | 95 | scoreboard_ce_timing_sig | other |
| chimera\fix\scoreboard_fade_fix.cpp | 98 | f2_ce_timing_sig | other |
| chimera\fix\screen_effect_fix.cpp | 103 | scope_blur_update_sig | jmp_call |
| chimera\fix\screen_effect_fix.cpp | 110 | screen_effect_draw_masked_custom_sig | other |
| chimera\fix\screen_effect_fix.cpp | 112 | screen_effect_draw_masked_custom_sig | other |
| chimera\fix\screen_effect_fix.cpp | 113 | screen_effect_draw_nomask_custom_sig | other |
| chimera\fix\screen_effect_fix.cpp | 119 | screen_effect_draw_masked_retail_sig | other |
| chimera\fix\screen_effect_fix.cpp | 121 | screen_effect_draw_masked_retail_sig | other |
| chimera\fix\screen_effect_fix.cpp | 122 | screen_effect_draw_nomask_retail_sig | other |
| chimera\fix\screen_effect_fix.cpp | 132 | screen_effect_set_render_targets | code |
| chimera\fix\screen_effect_fix.cpp | 139 | render_targets_initialize_sig | overwrite |
| chimera\fix\screen_effect_fix.cpp | 140 | render_targets_initialize_sig | overwrite |
| chimera\fix\shader_environment_fix.cpp | 47 | env_specular_light_set_tex3 | other |
| chimera\fix\shader_environment_fix.cpp | 48 | env_specular_light_set_tex1 | other |
| chimera\fix\shader_environment_fix.cpp | 61 | env_specular_light_spotlight_custom | other |
| chimera\fix\shader_environment_fix.cpp | 62 | env_specular_light_set_const_custom | other |
| chimera\fix\shader_environment_fix.cpp | 66 | env_specular_light_spotlight_retail | other |
| chimera\fix\shader_environment_fix.cpp | 67 | env_specular_light_set_const_retail | other |
| chimera\fix\shader_environment_fix.cpp | 117 | env_specular_lightmap_set_const_custom | other |
| chimera\fix\shader_environment_fix.cpp | 122 | env_specular_lightmap_set_const_retail | other |
| chimera\fix\shader_environment_fix.cpp | 124 | env_specular_retail_const_table | other |
| chimera\fix\shader_environment_fix.cpp | 133 | set_alternate_bump_const_retail | other |
| chimera\fix\shader_environment_fix.cpp | 137 | set_alternate_bump_const_custom | other |
| chimera\fix\shader_environment_fix.cpp | 145 | rasterizer_environmnet_texture_draw_sig | other |
| chimera\fix\shader_environment_fix.cpp | 150 | rasterizer_environmnet_texture_draw_retail_sig | other |
| chimera\fix\shader_environment_fix.cpp | 157 | reflection_mirror_const_custom_sig | jmp_call |
| chimera\fix\shader_environment_fix.cpp | 158 | reflection_const_custom_sig | jmp_call |
| chimera\fix\shader_environment_fix.cpp | 161 | reflection_mirror_const_retail_sig | jmp_call |
| chimera\fix\shader_environment_fix.cpp | 162 | reflection_const_retail_sig | jmp_call |
| chimera\fix\shader_environment_fix.cpp | 166 | rasterizer_environment_lightmap_no_lightmap_sig | jmp_call |
| chimera\fix\shader_environment_fix.cpp | 167 | lightmap_has_no_data_sig | other |
| chimera\fix\sun_fix.cpp | 20 | lens_scale_sig | other |
| chimera\fix\timer_offset.cpp | 11 | equipment_timer_offset_sig | other |
| chimera\fix\uncompressed_sound_fix.cpp | 11 | uncompressed_sound_fix_sig | code |
| chimera\fix\vehicle_team_desync.cpp | 21 | vehicle_team_desync_1_sig | other |
| chimera\fix\vehicle_team_desync.cpp | 22 | vehicle_team_desync_2_sig | other |
| chimera\fix\video_mode.cpp | 84 | resolution_limit_sig | code |
| chimera\fix\video_mode.cpp | 85 | resolution_width_limit_sig | code |
| chimera\fix\video_mode.cpp | 86 | resolution_height_limit_sig | code |
| chimera\fix\video_mode.cpp | 123 | fallback_resolution_sig | other |
| chimera\fix\video_mode.cpp | 128 | default_resolution_pc_sig | other |
| chimera\fix\video_mode.cpp | 134 | default_resolution_demo_sig | other |
| chimera\fix\video_mode.cpp | 140 | default_resolution_override_demo_sig | other |
| chimera\fix\video_mode.cpp | 145 | load_profile_resolution_sig | overwrite |
| chimera\fix\video_mode.cpp | 149 | windowed_sig | other |
| chimera\fix\video_mode.cpp | 150 | presentation_interval_1_sig | other |
| chimera\fix\video_mode.cpp | 151 | presentation_interval_2_sig | other |
| chimera\fix\water_fix.cpp | 89 | model_af_set_sampler_states_sig | other |
| chimera\fix\water_fix.cpp | 90 | d3d9_device_caps_sig | other |
| chimera\fix\water_fix.cpp | 96 | water_opacity_set_psh_consts_custom_sig | other |
| chimera\fix\water_fix.cpp | 97 | water_reflection_set_psh_consts_custom_sig | other |
| chimera\fix\water_fix.cpp | 102 | water_opacity_set_psh_consts_retail_sig | other |
| chimera\fix\water_fix.cpp | 103 | water_reflection_set_psh_consts_retail_sig | other |
| chimera\fix\water_fix.cpp | 109 | render_targets_initialize_sig | other |
| chimera\fix\water_fix.cpp | 111 | water_bumpmap_draw_2_sig | other |
| chimera\fix\water_fix.cpp | 116 | render_targets_create_texture_sig | jmp_call |
| chimera\fix\water_fix.cpp | 120 | water_bumpmap_update_sig | code |
| chimera\fix\water_fix.cpp | 123 | water_bumpmap_draw_sig | other |
| chimera\fix\water_fix.cpp | 124 | water_reflection_draw_verticies_retail_sig | other |
| chimera\fix\water_fix.cpp | 125 | water_bumpmap_vertices_sig | other |
| chimera\fix\water_fix.cpp | 128 | water_bumpmap_draw_ce_sig | other |
| chimera\fix\water_fix.cpp | 129 | water_reflection_draw_verticies_custom_sig | other |
| chimera\fix\water_fix.cpp | 130 | water_bumpmap_vertices_ce_sig | other |
| chimera\fix\weapon_swap_ticks.cpp | 24 | weapon_swap_ticks_sig | jmp_call |
| chimera\fix\weapon_swap_ticks.cpp | 27 | weapon_swap_ticks_custom_sig | jmp_call |
| chimera\fix\weather_fix.cpp | 35 | weather_update_sig | override |
| chimera\fix\widescreen_fix.cpp | 354 | widescreen_text_tab_sig | other |
| chimera\fix\widescreen_fix.cpp | 359 | widescreen_scope_sig | other |
| chimera\fix\widescreen_fix.cpp | 362 | widescreen_element_scaling_sig | other |
| chimera\fix\widescreen_fix.cpp | 366 | widescreen_element_position_hud_sig | other |
| chimera\fix\widescreen_fix.cpp | 370 | widescreen_element_position_multitexture_overlay_sig | other |
| chimera\fix\widescreen_fix.cpp | 374 | widescreen_element_position_menu_sig | other |
| chimera\fix\widescreen_fix.cpp | 378 | widescreen_element_position_letterbox_sig | other |
| chimera\fix\widescreen_fix.cpp | 381 | widescreen_text_scaling_sig | other |
| chimera\fix\widescreen_fix.cpp | 384 | widescreen_console_input_sig | other |
| chimera\fix\widescreen_fix.cpp | 387 | widescreen_menu_text_sig | other |
| chimera\fix\widescreen_fix.cpp | 388 | widescreen_menu_text_2_sig | other |
| chimera\fix\widescreen_fix.cpp | 389 | widescreen_menu_text_icon_sig | other |
| chimera\fix\widescreen_fix.cpp | 402 | widescreen_text_max_x_sig | other |
| chimera\fix\widescreen_fix.cpp | 407 | widescreen_text_f1_server_ip_position_sig | other |
| chimera\fix\widescreen_fix.cpp | 408 | widescreen_text_f1_server_name_position_sig | other |
| chimera\fix\widescreen_fix.cpp | 420 | widescreen_text_pgcr_sig | other |
| chimera\fix\widescreen_fix.cpp | 425 | widescreen_element_motion_sensor_scaling_sig | other |
| chimera\fix\widescreen_fix.cpp | 430 | widescreen_text_stare_name_sig | other |
| chimera\fix\widescreen_fix.cpp | 437 | widescreen_text_f3_name_sig | other |
| chimera\fix\widescreen_fix.cpp | 442 | widescreen_nav_marker_sig | other |
| chimera\fix\widescreen_fix.cpp | 446 | widescreen_nav_marker_sp_sig | other |
| chimera\fix\widescreen_fix.cpp | 450 | widescreen_hud_number_draw | other |
| chimera\fix\widescreen_fix.cpp | 454 | widescreen_text_cutscene_sig | other |
| chimera\fix\widescreen_fix.cpp | 460 | widescreen_text_f2_text_position_motd_sig | other |
| chimera\fix\widescreen_fix.cpp | 463 | widescreen_text_f2_text_position_heading_sig | other |
| chimera\fix\widescreen_fix.cpp | 466 | widescreen_text_f2_text_position_motd_body_sig | other |
| chimera\fix\widescreen_fix.cpp | 470 | widescreen_text_f2_text_position_rules_1_sig | other |
| chimera\fix\widescreen_fix.cpp | 474 | widescreen_text_f2_text_position_rules_2_sig | other |
| chimera\fix\widescreen_fix.cpp | 478 | widescreen_text_f2_text_position_rules_3_sig | other |
| chimera\fix\widescreen_fix.cpp | 482 | widescreen_text_f2_text_position_rules_4_sig | other |
| chimera\fix\widescreen_fix.cpp | 486 | widescreen_text_f2_text_position_rules_4_left_x_sig | other |
| chimera\fix\widescreen_fix.cpp | 491 | widescreen_teammate_indicator_sig | other |
| chimera\fix\widescreen_fix.cpp | 495 | widescreen_hud_pickup_icon_sig | other |
| chimera\fix\widescreen_fix.cpp | 498 | widescreen_text_loading_screen_sig | other |
| chimera\fix\widescreen_fix.cpp | 502 | widescreen_screen_effect_sig | other |
| chimera\fix\widescreen_fix.cpp | 506 | widescreen_scanline_sig | other |
| chimera\fix\widescreen_fix.cpp | 509 | widescreen_console_tabs_sig | other |
| chimera\fix\widescreen_fix.cpp | 515 | widescreen_input_text_sig | other |
| chimera\fix\widescreen_fix.cpp | 522 | widescreen_mouse_sig | other |
| chimera\fix\widescreen_fix.cpp | 562 | widescreen_text_f3_name_sig | other |
| chimera\fix\widescreen_fix.cpp | 569 | widescreen_text_f2_text_position_motd_sig | other |
| chimera\fix\widescreen_fix.cpp | 570 | widescreen_text_f2_text_position_heading_sig | other |
| chimera\fix\widescreen_fix.cpp | 571 | widescreen_text_f2_text_position_motd_body_sig | other |
| chimera\fix\widescreen_fix.cpp | 572 | widescreen_text_f2_text_position_rules_1_sig | other |
| chimera\fix\widescreen_fix.cpp | 573 | widescreen_text_f2_text_position_rules_2_sig | other |
| chimera\fix\widescreen_fix.cpp | 574 | widescreen_text_f2_text_position_rules_3_sig | other |
| chimera\fix\widescreen_fix.cpp | 575 | widescreen_text_f2_text_position_rules_4_sig | other |
| chimera\fix\widescreen_fix.cpp | 576 | widescreen_text_f2_text_position_rules_4_left_x_sig | other |
| chimera\fix\xbox_channel_order.cpp | 30 | use_xbox_channel_order_sig | other |
| chimera\fix\xbox_channel_order.cpp | 41 | model_draw_set_cc0_error_sig | other |
| chimera\fix\z_fighting.cpp | 192 | transparent_geometry_draw_zbias | other |
| chimera\fix\z_fighting.cpp | 193 | transparent_geometry_draw_reset_frus | other |
| chimera\fix\z_fighting.cpp | 194 | render_window_mirror_pass | other |
| chimera\fix\z_fighting.cpp | 195 | cinematic_screen_effect_sig | other |
| chimera\fix\z_fighting.cpp | 196 | draw_distance_sig | other |
| chimera\fix\z_fighting.cpp | 211 | transparent_decal_zbias_sig | other |
| chimera\fix\z_fighting.cpp | 212 | transparent_decal_zbias_sig | other |
| chimera\fix\interpolate\camera.cpp | 60 | followed_object_sig | other |
| chimera\fix\interpolate\fp.cpp | 27 | first_person_node_base_address_sig | other |
| chimera\fix\interpolate\interpolate.cpp | 92 | fp_interp_sig | other |
| chimera\fix\interpolate\interpolate.cpp | 94 | fp_cam_tick_rate_sig | other |
| chimera\fix\interpolate\interpolate.cpp | 104 | camera_interpolation_sig | overwrite |
| chimera\fix\interpolate\interpolate.cpp | 112 | fp_interp_sig | rollback |
| chimera\fix\interpolate\interpolate.cpp | 113 | camera_interpolation_sig | rollback |
| chimera\fix\interpolate\object.cpp | 75 | visible_object_count_sig | other |
| chimera\fix\interpolate\object.cpp | 76 | visible_object_ptr_sig | other |
| chimera\halo_data\antenna.cpp | 9 | antenna_table_sig | other |
| chimera\halo_data\bitmaps.cpp | 23 | pc_texture_table_sig | other |
| chimera\halo_data\camera.cpp | 10 | camera_type_sig | other |
| chimera\halo_data\camera.cpp | 17 | camera_coord_sig | other |
| chimera\halo_data\contrail.cpp | 10 | contrail_table_sig | other |
| chimera\halo_data\controls.cpp | 13 | controls_sig | other |
| chimera\halo_data\controls.cpp | 21 | controls_sig | other |
| chimera\halo_data\cutscene.cpp | 10 | cinematic_globals_sig | other |
| chimera\halo_data\decal.cpp | 10 | decal_table_sig | other |
| chimera\halo_data\effect.cpp | 10 | effect_table_sig | other |
| chimera\halo_data\flag.cpp | 10 | flag_table_sig | other |
| chimera\halo_data\game_engine.cpp | 11 | game_engine_sig | other |
| chimera\halo_data\game_functions.cpp | 39 | transparent_geometry_group_draw_sig | other |
| chimera\halo_data\game_functions.cpp | 40 | shader_get_vertex_shader_permutation_sig | other |
| chimera\halo_data\game_functions.cpp | 41 | rasterizer_set_framebuffer_blend_function_sig | other |
| chimera\halo_data\game_functions.cpp | 42 | rasterizer_set_texture_sig | other |
| chimera\halo_data\game_functions.cpp | 43 | shader_texture_animation_evaluate_sig | other |
| chimera\halo_data\game_functions.cpp | 44 | rasterizer_transparent_geometry_group_draw_vertices_sig | other |
| chimera\halo_data\game_functions.cpp | 45 | periodic_function_evaluate_sig | other |
| chimera\halo_data\game_functions.cpp | 46 | rasterizer_set_frustum_z_func | other |
| chimera\halo_data\game_functions.cpp | 47 | rasterizer_draw_dynamic_triangles_static_vertices_sig | other |
| chimera\halo_data\game_functions.cpp | 48 | rasterizer_draw_dynamic_triangles_static_vertices2_sig | other |
| chimera\halo_data\game_functions.cpp | 49 | render_camera_build_frustum_sig | other |
| chimera\halo_data\game_functions.cpp | 51 | rasterizer_set_texture_direct_sig | other |
| chimera\halo_data\game_functions.cpp | 55 | rasterizer_set_texture_direct_d3d9_sig | other |
| chimera\halo_data\game_functions.cpp | 56 | rasterizer_set_texture_direct_d3dx_sig | other |
| chimera\halo_data\game_functions.cpp | 58 | rasterizer_set_model_skinning_sig | other |
| chimera\halo_data\game_functions.cpp | 59 | rasterizer_set_up_node_parts_sig | other |
| chimera\halo_data\game_functions.cpp | 60 | rasterizer_memory_alloc_sig | other |
| chimera\halo_data\game_functions.cpp | 61 | matrix4x3_multiply_sig | other |
| chimera\halo_data\game_functions.cpp | 62 | matrix4x3_inverse_sig | other |
| chimera\halo_data\game_functions.cpp | 63 | matrix4x3_transform_normal_sig | other |
| chimera\halo_data\game_functions.cpp | 64 | matrix4x3_transform_point_sig | other |
| chimera\halo_data\game_functions.cpp | 65 | numeric_countdown_timer_get_sig | other |
| chimera\halo_data\game_variables.cpp | 34 | dynamic_vertices_sig | other |
| chimera\halo_data\game_variables.cpp | 35 | vertex_shaders_sig | other |
| chimera\halo_data\game_variables.cpp | 36 | vertex_shader_permutations_sig | other |
| chimera\halo_data\game_variables.cpp | 37 | vertex_shader_declaration_sig | other |
| chimera\halo_data\game_variables.cpp | 38 | global_frame_parameters_sig | other |
| chimera\halo_data\game_variables.cpp | 39 | rasterizer_globals_sig | other |
| chimera\halo_data\game_variables.cpp | 40 | global_window_parameters_sig | other |
| chimera\halo_data\game_variables.cpp | 41 | fog_enabled_sig | other |
| chimera\halo_data\game_variables.cpp | 42 | global_rasterizer_data_sig | other |
| chimera\halo_data\game_variables.cpp | 43 | d3d_present_params_sig | other |
| chimera\halo_data\game_variables.cpp | 44 | local_random_seed_sig | other |
| chimera\halo_data\game_variables.cpp | 45 | rasterizer_debug_globals_sig | other |
| chimera\halo_data\game_variables.cpp | 46 | water_visible_for_window_flag_sig | other |
| chimera\halo_data\game_variables.cpp | 47 | model_sky_flag_sig | other |
| chimera\halo_data\game_variables.cpp | 48 | rasterizer_set_up_node_parts_sig | other |
| chimera\halo_data\game_variables.cpp | 49 | rasterizer_set_up_node_parts_sig | other |
| chimera\halo_data\game_variables.cpp | 50 | game_state_globals_sig | other |
| chimera\halo_data\game_variables.cpp | 51 | current_bsp_tag_sig | other |
| chimera\halo_data\game_variables.cpp | 52 | wind_globals_sig | other |
| chimera\halo_data\globals.cpp | 11 | hs_globals_sig | other |
| chimera\halo_data\globals.cpp | 62 | hs_globals_sig | other |
| chimera\halo_data\hud_fonts.cpp | 55 | ss_elements_sig_b | other |
| chimera\halo_data\hud_fonts.cpp | 61 | ss_elements_font_demo_sig | other |
| chimera\halo_data\hud_fonts.cpp | 80 | name_font_sig | other |
| chimera\halo_data\hud_fonts.cpp | 276 | picked_up_ammo_draw_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 282 | hold_to_pick_up_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 288 | hold_button_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 294 | picked_up_a_weapon_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 301 | widescreen_text_f3_name_sig | other |
| chimera\halo_data\hud_fonts.cpp | 308 | widescreen_text_stare_name_sig | other |
| chimera\halo_data\hud_fonts.cpp | 314 | multiplayer_spawn_timer_hold_f1_for_score_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 315 | multiplayer_spawn_timer_hold_f1_for_score_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 320 | widescreen_menu_text_icon_sig | jmp_call |
| chimera\halo_data\hud_fonts.cpp | 324 | widescreen_menu_text_sig | other |
| chimera\halo_data\hud_fonts.cpp | 330 | connecting_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 335 | esrb_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 340 | hold_to_cancel_connect_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 345 | connecting_to_server_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 350 | hosting_server_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 355 | hosting_loading_map_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 360 | connection_established_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 366 | widescreen_text_pgcr_sig | other |
| chimera\halo_data\hud_fonts.cpp | 381 | server_name_text_call_custom_edition_sig | other |
| chimera\halo_data\hud_fonts.cpp | 384 | server_name_text_call_demo_sig | other |
| chimera\halo_data\hud_fonts.cpp | 387 | server_name_text_call_retail_sig | other |
| chimera\halo_data\hud_fonts.cpp | 393 | server_ip_text_call_sig | other |
| chimera\halo_data\hud_fonts.cpp | 399 | main_menu_prompt_text_sig | other |
| chimera\halo_data\hud_fonts.cpp | 405 | widescreen_text_cutscene_sig | other |
| chimera\halo_data\hud_fonts.cpp | 411 | main_menu_text_input_sig | other |
| chimera\halo_data\hud_fonts.cpp | 417 | widescreen_input_text_sig | other |
| chimera\halo_data\hud_fonts.cpp | 422 | widescreen_menu_text_2_sig | other |
| chimera\halo_data\hud_fonts.cpp | 429 | line_spacing_draw_text_1_sig | other |
| chimera\halo_data\hud_fonts.cpp | 430 | line_spacing_draw_text_2_sig | other |
| chimera\halo_data\keyboard.cpp | 11 | keyboard_keys_sig | other |
| chimera\halo_data\light.cpp | 10 | light_table_sig | other |
| chimera\halo_data\main_menu_music.cpp | 22 | main_menu_music_sig | other |
| chimera\halo_data\map.cpp | 13 | map_header_sig | other |
| chimera\halo_data\map.cpp | 18 | map_header_sig | other |
| chimera\halo_data\map.cpp | 27 | map_index_demo_sig | other |
| chimera\halo_data\map.cpp | 30 | map_index_sig | other |
| chimera\halo_data\multiplayer.cpp | 11 | server_type_sig | other |
| chimera\halo_data\multiplayer.cpp | 16 | current_gametype_sig | other |
| chimera\halo_data\multiplayer.cpp | 21 | current_gametype_sig | other |
| chimera\halo_data\object.cpp | 10 | object_table_sig | other |
| chimera\halo_data\particle.cpp | 10 | particle_table_sig | other |
| chimera\halo_data\path.cpp | 11 | path_sig | other |
| chimera\halo_data\pause.cpp | 11 | game_paused_sig | other |
| chimera\halo_data\player.cpp | 17 | player_id_sig | other |
| chimera\halo_data\player.cpp | 61 | player_table_sig | other |
| chimera\halo_data\port.cpp | 15 | server_port_sig | other |
| chimera\halo_data\port.cpp | 29 | set_port_sig | other |
| chimera\halo_data\resolution.cpp | 9 | resolution_sig | other |
| chimera\halo_data\script.cpp | 15 | execute_script_sig | other |
| chimera\halo_data\script.cpp | 16 | do_not_lowercase_script_sig | other |
| chimera\halo_data\server.cpp | 33 | server_info_player_list_offset_sig | other |
| chimera\map_loading\fast_load.cpp | 115 | loading_map_sig | other |
| chimera\map_loading\fast_load.cpp | 134 | get_crc_sig | other |
| chimera\map_loading\fast_load.cpp | 141 | load_multiplayer_maps_sig | overwrite |
| chimera\map_loading\fast_load.cpp | 147 | free_map_index_sig | overwrite |
| chimera\map_loading\fast_load.cpp | 153 | load_multiplayer_maps_retail_sig | overwrite |
| chimera\map_loading\fast_load.cpp | 159 | free_map_index_sig | overwrite |
| chimera\map_loading\fast_load.cpp | 165 | load_multiplayer_maps_demo_sig | overwrite |
| chimera\map_loading\fast_load.cpp | 171 | free_map_index_demo_sig | overwrite |
| chimera\map_loading\map_loading.cpp | 53 | ting_sound_call_sig | other |
| chimera\map_loading\map_loading.cpp | 54 | game_event_volume_sig | other |
| chimera\map_loading\map_loading.cpp | 846 | server_join_progress_text_sig | rollback |
| chimera\map_loading\map_loading.cpp | 847 | server_join_established_text_sig | rollback |
| chimera\map_loading\map_loading.cpp | 848 | esrb_text_sig | rollback |
| chimera\map_loading\map_loading.cpp | 938 | server_join_progress_text_sig | other |
| chimera\map_loading\map_loading.cpp | 941 | server_join_established_text_sig | other |
| chimera\map_loading\map_loading.cpp | 944 | esrb_text_sig | other |
| chimera\map_loading\map_loading.cpp | 1527 | retail_check_version_1_sig | overwrite |
| chimera\map_loading\map_loading.cpp | 1528 | retail_check_version_2_sig | overwrite |
| chimera\map_loading\map_loading.cpp | 1533 | map_load_resolve_indexed_tags_sig | jmp_call |
| chimera\map_loading\map_loading.cpp | 1555 | memory_allocation_amount_sig | other |
| chimera\map_loading\map_loading.cpp | 1567 | map_load_bitmaps_client_path_sig | jmp_call |
| chimera\map_loading\map_loading.cpp | 1568 | map_load_sounds_client_path_sig | jmp_call |
| chimera\map_loading\map_loading.cpp | 1571 | map_load_bitmaps_server_path_sig | jmp_call |
| chimera\map_loading\map_loading.cpp | 1572 | map_load_sounds_server_path_sig | jmp_call |
| chimera\map_loading\map_loading.cpp | 1575 | map_load_loc_path_sig | jmp_call |
| chimera\map_loading\map_loading.cpp | 1580 | map_load_path_sig | other |
| chimera\map_loading\map_loading.cpp | 1584 | create_file_mov_sig | other |
| chimera\map_loading\map_loading.cpp | 1590 | map_check_sig | other |
| chimera\map_loading\map_loading.cpp | 1621 | read_map_file_data_sig | other |
| chimera\map_loading\map_loading.cpp | 1626 | map_load_multiplayer_sig | other |
| chimera\map_loading\map_loading.cpp | 1633 | preload_map_sig | other |
| chimera\map_loading\map_loading.cpp | 1658 | hide_campaign_button_sig | other |
| chimera\master_server\master_server.cpp | 11 | setup_master_server_connection_sig | overwrite |
| chimera\master_server\master_server.cpp | 52 | master_server_1_sig | overwrite |
| chimera\master_server\master_server.cpp | 53 | master_server_2_sig | overwrite |
| chimera\master_server\master_server.cpp | 54 | master_server_3_sig | overwrite |
| chimera\master_server\master_server.cpp | 55 | master_server_4_sig | overwrite |
| chimera\miscellaneous\controller.cpp | 27 | button_text_sig | other |
| chimera\miscellaneous\controller.cpp | 28 | axis_text_sig | other |
| chimera\miscellaneous\controller.cpp | 29 | pov_text_sig | other |
| chimera\output\draw_text.cpp | 968 | text_hook_sig | other |
| chimera\output\draw_text.cpp | 971 | draw_8_bit_text_sig | other |
| chimera\output\draw_text.cpp | 972 | draw_16_bit_text_sig | other |
| chimera\output\draw_text.cpp | 973 | text_font_data_sig | other |
| chimera\output\output.cpp | 86 | rcon_message_sig | jmp_call |
| chimera\rasterizer\rasterizer.cpp | 104 | model_af_set_sampler_states_sig | other |
| chimera\rasterizer\rasterizer.cpp | 105 | d3d9_device_caps_sig | other |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 697 | environment_fog_screen_pass_0_custom_sig | other |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 698 | environment_fog_screen_pass_1_sig | other |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 699 | rasterizer_model_draw_fog_sig | other |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 700 | rasterizer_frame_begin_update_dt_sig | other |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 715 | environment_fog_screen_initialize_sig | jmp_call |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 716 | rasterizer_dispose_free_memory_sig | jmp_call |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 717 | rasterizer_window_begin_lights_sig | jmp_call |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 721 | rasterizer_model_begin_fog_sig | jmp_call |
| chimera\rasterizer\rasterizer_environment_fog.cpp | 724 | rasterizer_model_end_fog_sig | jmp_call |
| chimera\rasterizer\shader_transparent_generic.cpp | 876 | transparent_shader_draw_switch_sig | other |


