# OpenCE Bots Standalone

Universal, OpenSauce-independent build of the OpenCE bots (plan: `../STANDALONE_BOTS_DLL_PLAN.md`).

Outputs (Release|Win32):

- `bin\version.dll`      tiny proxy: forwards every standard export of `C:\Windows\SysWOW64\version.dll`
                         and, in `DLL_PROCESS_ATTACH`, loads `opence_bots.dll`.
- `bin\opence_bots.dll`  the bots core (standalone bootstrap). It verifies `haloce.exe` 1.10.0.621,
                         resolves the engine surface (`halo_api`), owns the INI settings, the F8 menu
                         (Multiplayer Bots / Campaign Bots) and the campaign control loop.

It coexists with OpenSauce (`dinput8.dll`), Chimera and HXE; `C:\HALOCE\dinput8.dll` is never touched.

Build: `build_standalone.cmd` (VS2013 v120, Win32). The output is copied next to the game as
`version.dll` + `opence_bots.dll` (or injected with any loader).
