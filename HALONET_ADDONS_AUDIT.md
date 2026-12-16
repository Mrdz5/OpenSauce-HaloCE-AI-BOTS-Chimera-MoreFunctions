# HALONET_ADDONS_AUDIT.md — Auditoría de interoperabilidad `halonet_addons.dll` (HAC2) ↔ `dinput8.dll` (OpenSauce 4.0)

> **Informe técnico (dic 2026).** Solo lectura + artefactos en `audit_halonet\`. **No se tocó ningún `.cpp/.hpp` ni se compiló.**
> Herramientas: `dumpbin` (VS2013/vcvars32), Ghidra 12.1.2 headless (`ExportAudit.java`), escaneos de bytes con PowerShell.
> Artefactos generados en `C:\Users\CrMar\Desktop\OpenSauce-master\audit_halonet\`:
> `vs_headers_exports_imports.txt` (26 KB) · `vs_disasm_full.txt` (20.3 MB, `/disasm:bytes` completo) · `strings_and_ini.txt` (195 KB: ASCII + UTF-16 + `controls.ini` íntegro) · `ghidra_functions.txt` (277 KB, 4.256 funciones + decompilados) · `ExportAudit.java` · `dinput8_bak_strings.txt`.

---

## 1. Inventario real de la carpeta (hecho clave)

| Fichero | Tamaño | Fecha | Qué es |
|---|---|---|---|
| `controls\halonet_addons.dll` | 1.526.272 B | **2019-08-01** | Addon de red/anticheat (HAC2, "Halo Anticheat 2" de Devieth). Sin `VersionInfo`. |
| `controls\Controls.dll` | 512.000 B | 2003-10-02 | **Retail de Halo PC 1.0.10** (módulo de UI del lobby), no es de HAC2. |
| `controls\controls.ini` | 2.872 B | 2003-03-13 | **Retail**: skin de la UI de controles (`[a] font=font://Verdana-10-underline …`). No es config de HAC2. |
| `dinput8.dll` (raíz) | — | — | **Nuestro build §99** (`CEC6E699…`). |
| `dinput8.dll.bak*` (5 ficheros) | 1.515.008–1.521.664 B | — | **Todos son builds anteriores NUESTROS** (sus cadenas contienen `OpenCE bots: initialized`, `opence_bots_trace.log`, `aob: %s NOT FOUND - hook disabled`). El `dinput8.dll` de terceros de HAC2 (1.515.008 B con la cadena `Large Map patch`, cf. AGENTS.md §95) **ya no está en la carpeta**: fue sobrescrito por nuestros despliegues de §95–§99. |

**Consecuencia:** el parcheador de motor (loader HAC2 `dinput8.dll`) no está disponible hoy para desensamblar; la auditoría de engine-hooks se apoya en (a) lo que hay en `halonet_addons.dll`, (b) lo ya verificado en §95/§99, y (c) el comportamiento registrado del conflicto.

---

## 2. `halonet_addons.dll` — anatomía estática

### 2.1 Imports y superficie API (de `vs_headers_exports_imports.txt`)

- **Exports: ninguno** (la tabla de exportación está vacía).
- **KERNEL32.dll**: `VirtualProtect` (ordinal 4EF), `LoadLibraryA`, `LoadLibraryExW`, `GetModuleHandleA`, `GetProcAddress`, `CreateFileA`, `VirtualAlloc`, etc.
- **USER32.dll** (mensajes/ventanas), **WS2_32.dll** (sockets), **WINHTTP.dll** (`WinHttpConnect`, `WinHttpSendRequest`, `WinHttpQueryDataAvailable`, …).
- Cadena criptográfica **completa embebida** (OpenSSL estático): `AuthRSA`, `auth-ecdsa`, `serverAuth`/`clientAuth`, OIDs X.509, `CAPI_*` — es decir, **TLS propio dentro del DLL**.

### 2.2 Hallazgo central: **cero direcciones estáticas de `haloce.exe`**

Dos pruebas independientes:
1. **Ghidra** (`ghidra_functions.txt`): 4.256 funciones; el escáner de referencias a `0x00400000–0x006FFFFF` en llamadas/datos devolvió **0 funciones ENGINE** (`patchers=0`).
2. **Escaneo de bytes** de toda la imagen (cada DWORD en cualquier offset): **ningún valor en `0x400000–0x6FFFFF`**.

⇒ `halonet_addons.dll` **no lleva tabla de hooks de haloce.exe incrustada**. Parchea por **punteros recibidos en tiempo de ejecución** (del loader HAC2 `dinput8.dll`) y por resolución dinámica.

### 2.3 Mecánica de parcheo (funciones desensambladas)

| RVA/VA | Tamaño | APIs | Papel (verificado en `vs_disasm_full.txt`) |
|---|---|---|---|
| `0x1000A820` | 101 B | `VirtualProtect` | Wrapper de parche: `VirtualProtect(dst=obj+0x20, size=obj+4, **PAGE_EXECUTE_READWRITE (0x40)**, &old)` → `memcpy(obj+8 → obj+0x20, obj+4)` (call `0x100D6690`) → `VirtualProtect(..., old)` (restaura). Dirección/tamaño/bytes llegan en un objeto C++: **runtime**, no estático. |
| `0x1000DC50` | 389 B | `GetModuleHandleA`, `VirtualProtect` | Variante con `std::string` (descriptor de módulo/función + protección) — preparación de parche parametrizada. |
| `0x1000DDE0` | 68 B | `VirtualProtect` | Restauración de protección puntual. |
| `0x100042F0` | 5.812 B | `LoadLibraryA`, `GetProcAddress` | **Resolvedor dinámico**: obtiene módulos/funciones por nombre → las direcciones del motor se calculan al vuelo (por export o por patrón), nunca se escriben en el binario. |
| `0x1000AE00 / 0x1000AFD0 / 0x1000B190` | 134–374 B | `GetModuleHandleA`, `LoadLibraryA` | Localizadores de módulo. |
| `0x100030F0` | grande (frame `0x1EE4`) | `CreateFileA`, `GetModuleHandleA`, `WinHttpConnect`, `WinHttpSendRequest` | **Cliente de sesión HTTP(S)**: la comunicación con los servidores HAC2/HaloNet. |

### 2.4 Protocolo de sesión con servidores HaloNet (1c)

Evidencia estática (lo recuperable sin RE dinámica):
- **Canal HTTP(S)** vía WinHTTP + **TLS embebido** (OpenSSL) → el handshake de sesión es autenticado, no en claro.
- **Canal de juego/red** vía WS2_32 (el addon participa en la capa de red de la partida).
- **No hay URLs ni hosts en claro** en cadenas ASCII/UTF-16 (se construyen/resuelven en runtime, coherente con el resolvedor de `0x100042F0`).
- Contrato observable (ecosistema HAC2 + §99): los servidores que exigen HAC2 comprueban la **sesión del addon**; un cliente sin addon/sesión válida es **expulsado** ("kick"). Por eso suprimir o romper el addon rompe el acceso, y por eso el guard de `ExitProcess` de §99 existía (el addon aborta el proceso si su propio parche no se aplica).

**Limitación honesta:** el formato exacto de paquetes/firmas del handshake no es recuperable estáticamente (hosts y estructuras ofuscados/resueltos en runtime). Replicarlo en `dinput8.dll` sería frágil y contraproducente (anticheat). La propuesta (§5) es **ceder, no imitar**.

---

## 3. El conflicto "Large Map patch" (1b)

- La cadena `Large Map patch` y el `MessageBox` de fallo **no están** en `halonet_addons.dll` (escaneo de cadenas: 0 apariciones); viven en el **loader `dinput8.dll` de HAC2** (AGENTS.md §95: su binario de 1.515.008 B la contenía; hoy ya no está en la carpeta).
- Mecanismo del conflicto (coherente con todo lo observado):
  1. El loader HAC2 aplica en arranque sus **parches de límites de memoria** (large map: agranda `map cache`/`tag memory`/`tag_index` del motor) y **verifica** cada parche leyendo los bytes de vuelta.
  2. OpenSauce 4.0 (`MemoryUpgradesInitialize`, `GameState.MemoryUpgrades.inl`) parchea **los mismos límites** (tag table/cache upgrades).
  3. Cuando ambos escriben, el segundo en llegar encuentra bytes distintos a los esperados → HAC2 reporta `Large Map patch #1 failed` → `MessageBox` (suprimida por nosotros, §98) → **`ExitProcess`** (interceptado por nosotros, §99).
- Es decir: **no es un choque de direcciones de hooks de red** (halonet_addons no tiene ninguna estática); es un choque de **parches de límites de memoria** + la autocancelación de HAC2.

## 4. Comparación con AGENTS.md de OpenSauce-master

| Dirección (haloce.exe 1.10) | ¿La toca halonet_addons.dll? | ¿La toca nuestro dinput8? | Nota |
|---|---|---|---|
| `0x477127 / 0x47755B` (hooks players_update_before_game), `0x566EB0` (unit_control), `0x4E4DA0/0x4E4FC0/0x47CB30/0x4798E0`, `0x4F8CB0/0x4F8D70/0x4F94E0/0x4F8AD0/0x4D3880/0x4D37D0/0x4D3910/0x442990/0x45C6C0` (§38.2/§83/§92) | **No estáticamente** (0 referencias) | Sí (AOB con fallback, reversibles) | En §95 se verificó byte a byte que esos mismos puntos eran **idénticos al retail** en el exe de `halo Online` → compatibles con HAC2 salvo que HAC2 patee la misma zona. |
| Límites de memoria / large map (`tag_index`, cache) | Indirectamente (su loader) | Sí (`MemoryUpgradesInitialize`) | **Única colisión real.** Con HAC2 presente ya nos retiramos (§99). |
| `user32!MessageBoxA/W`, `kernel32!ExitProcess` | — | Sí (IAT global + trampoline, §98/§99) | Protege de los abortos de HAC2. |
| `kernel32!CreateMutex/OpenMutex` ("Halo") | — | Sí (§100) | Independiente de HAC2. |

## 5. Propuesta de coexistencia (2) — estado actual + refuerzos

Ya implementado en §99 (`Main::IsHac2Loaded()` + `MemoryUpgradesInitialize` con guard + `HookedExitProcess`). Refuerzos recomendados (sin tocar aún nada):

1. **Detección**: `GetModuleHandleA("halonet_addons.dll")` **o** existencia de `<exedir>\controls\halonet_addons.dll`. Añadir **re-chequeo perezoso por tick** (algunos loaders cargan el addon tarde): si aparece, conmutar el flag de cesión *sin* desinstalar nuestros hooks (los nuestros son reversibles y viven en puntos compatibles); solo **no iniciar** nuevos parches de límites.
2. **Cesión explícita de zonas**: con HAC2 presente, OpenSauce no parchea (a) límites de memoria/large map, (b) la ruta de carga de `.map`/tag heap. Todo lo demás (bots, Lua, menú F8/F6, nametags, consola) sigue — se comprobó byte-compatible en §95.
3. **NO replicar el handshake HaloNet**: hosts ofuscados + TLS propio + anticheat. Imitarlo invalidaría el propósito del addon y es indistinguible de evasión. La política correcta es convivir: si el servidor exige HAC2, el cliente lo lleva cargado y nuestro DLL se limita a no pisarlo.
4. **Guard de `ExitProcess`** (§99) se mantiene reversible y con la ventana de 3.000 ms; ampliar el detector de `from_hac2` a `_ReturnAddress()` dentro del rango de módulos `halonet_addons.dll`/`dinput8.dll` de HAC2 (Toolhelp) si se detectara otro punto de aborto.
5. **Telemetría de arranque** en `opence_boot.log`: `hac2 present (module|file) → memory upgrades deferred`, `hac2 appeared at tick N` — evidencia para depurar cualquier conflicto futuro.

---

## 6. Cómo reproducir la auditoría (comandos)

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio 12.0\VC\bin\vcvars32.bat"
dumpbin /headers /exports /imports "controls\halonet_addons.dll" > vs_headers_exports_imports.txt
dumpbin /disasm:bytes "controls\halonet_addons.dll" > vs_disasm_full.txt
"C:\Users\CrMar\Desktop\ghidra_12.1.2_PUBLIC\support\analyzeHeadless.bat" <tmp> halonet_audit ^
  -import "controls\halonet_addons.dll" -scriptPath audit_halonet ^
  -postScript ExportAudit.java audit_halonet\ghidra_functions.txt -deleteProject
```
`ExportAudit.java` lista cada función (VA, nombre, tamaño, APIs llamadas) y decompila las que referencien `0x400000–0x6FFFFF` (resultado: 0 — ver §2.2).

## 7. Limitaciones

- El loader HAC2 `dinput8.dll` original ya no existe en la instalación (sobrescrito por nuestros despliegues §95–§99); sus engine-hooks exactos no se pueden listar hoy. Si se recupera una copia (p. ej. de la subcarpeta `Loader\` o del paquete original de HAC2), re-ejecutar `ExportAudit.java` contra él completaría la tabla de direcciones.
- Formato interno de paquetes del handshake HaloNet: no recuperable estáticamente (§2.4).
- `Controls.dll`/`controls.ini` son retail (2003) y no participan en el conflicto.
