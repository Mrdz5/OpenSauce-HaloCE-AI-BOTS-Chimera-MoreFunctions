# OpenCE Release - Instalacion

## Requisitos
- Halo Custom Edition 1.0.10 (haloce.exe) instalado y funcionando
- Windows 7/10/11 (x86/x64)

## Instalacion (Drag & Drop)

1. Copia **todo el contenido** de esta carpeta (OpenCE_Release_Clean) directamente sobre tu carpeta de instalacion de Halo CE (donde esta haloce.exe).
   - Si te pide sobrescribir dinput8.dll, CheApeDLLG/S/T.dll, etc., acepta.

2. (Opcional) Ejecuta el generador de navegacion para tus mapas:
   - Abre una terminal (cmd o PowerShell) en la carpeta de Halo CE.
   - Ejecuta: python tools\extract_nav_bsp.py
   - Esto genera nav_cache en ots\nav_cache\ para los mapas que tengas instalados.

3. Inicia haloce.exe normalmente.
   - F8 abre el menu de bots (campana/multijugador).
   - F6 abre el Forge & AI Director.
   - F9 recarga scripts Lua.

## Configuracion recomendada
- ots\scripts\auto_nav_forge.lua (activar en F8 -> Lua Scripts) genera navmesh automatico.
- chimera\ ya incluye config basica; edita chimera\lua\global\init.lua si necesitas ajustes.
- initc.txt y OS_Settings.Editor.xml contienen ajustes persistentes.

## Dependencias incluidas
- dinput8.dll (OpenSauce CE + bots IA)
- CheApeDLLG.dll / CheApeDLLS.dll / CheApeDLLT.dll (CheApe para Guerilla/Sapien/Tool)
- OS_Sapien_LAA.exe / OS_Tool_LAA.exe (Sapien/Tool con LAA)
- OpenSauceDedi.dll (dedicated server)
- CrashRpt1401.dll / CrashSender1401.exe / dbghelp.dll (crash reporting)
- dsoal-aldrv.dll / dsound.dll (DSOAL audio)
- chimera/ (mod Chimera base)
- shaders/ (shaders personalizados OpenSauce)
- ots/scripts/ (scripts maestros: 0_forge_guard_master.lua, 1_forge_combat_master.lua, 2_forge_squad_master.lua, 3_forge_tactics_master.lua, 4_native_ai_director.lua, auto_nav_forge.lua, etc.)
- 	ools/extract_nav_bsp.py (genera nav_cache de mapas)

## Notas
- No incluye mapas *.map ni bitmaps.map/sounds.map/loc.map (usa los del juego base).
- ots\nav_cache\ y ots\donor_maps\ empiezan vacios; se poblan al ejecutar extract_nav_bsp.py o al jugar.
- Para servidores dedicados usa OpenSauceDedi.dll junto a haloceded.exe.
