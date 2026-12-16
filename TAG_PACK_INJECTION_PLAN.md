# TAG_PACK_INJECTION_PLAN.md — Extracción e inyección runtime de tags desde `.map`/`.yelo` donantes

> Auditoría de solo lectura (dic 2026). Ningún `.cpp/.hpp/.c/.h/.props` modificado.
> Fuentes: `halo-content-evolved-main\docs\tag_injector.md`, `port\linux\TAG_INJECTION.md`,
> `docs\custom_edition_caches.md` ("Tag bundles", "Loading and conversion"),
> `tag_tests\Test\*.tagref/tags.index/tags.pack`, `AGENTS.md` §100 (OpenSauce Tag Memory Upgrade activo).
>
> **⚠ Política upstream:** el `AGENTS.md` de `halo-content-evolved-main` declara la inyección de tags
> como "*absolute no-go*" salvo aprobación explícita del equipo de desarrollo de OpenCE; por eso este
> plano es **exclusivamente para nuestro `dinput8.dll` local**, no un cambio a proponer aguas arriba.
> Antes de invertir tokens en T2–T4, plantéese si `%LOCALAPPDATA%`/tags externos resuelven el caso sin
> tocar la tabla de tags del mapa (inyectar cambia índices y puede romper netcode y mapas protegidos).

---

## 1. Auditoría: cómo OpenCE extrae e inyecta tags (y qué copiar)

### 1.1 Piezas y flujo (nombre real de los archivos)

| Pieza | Archivo | Rol |
|---|---|---|
| Tag Injector (menú + extracción) | `port\linux\game\tag_injector.c`, `port\linux\src\port_tag_profiles.c`, `menu_functions.c` | elige mapas donantes, extrae haces de tags a perfiles |
| Bundle de CE | `port\linux\game\tag_bundle.c/.h`, `tools\ce_tags.c` | `bipd`/`weap` raíz + **todas sus dependencias transitivas** (`mod2`, `antr`, `coll`, `bitm`, `snd!`, `effe`, HUD, proyectiles, actores…); punteros → offsets dentro del bundle; datos crudos (píxeles, muestras, vértices) aparte |
| Pack | `port\linux\game\tag_pack.c/.h`, `port\linux\TAG_INJECTION.md` | formato `rpak` v2: cabecera + `manifest hash` + 1 registro por mapa (nombre 32 B, longitud, tag offset/size, posición en pack, tabla de rangos de 12 B ordenada por offset; rangos idénticos se guardan una vez) |
| Perfil | `port\linux\src\port_tag_store.c`, `tag_injector\<Perfil>\profile.toml` | tags en `*.tagref` (chunks `OCTR`/`OCTI`), datos en `tags.pack`, índice `tags.index`; zlib cuando reduce a ~1/8; dedup de rangos |
| Importador en carga | `port\linux\game\tag_import.c/.h` | `tag_import_begin` → `tag_import_roots(pack,mapa,roots,n)` → `tag_import_run` → `tag_import_end` → `tag_import_log` |

### 1.2 Reglas de extracción y remapeo ( verificadas en la doc )

1. **Lectura del mapa donante**: CE se lee con `bitmaps.map`, `sounds.map`, `loc.map` al lado (o carpeta padre). `cache_file_formats.c` lee con **bounds-checks** (mapa = input no confiable), header v609, tag data ubicada en el tag cache **`0x40440000`**, `tags` signature, cada tag instance con handle/posición/nombre/address dentro del tag data. El `base_address`/`magic` es la diferencia entre la base virtual del tag cache y el offset del tag data en el archivo: convertir todo puntero guardado con `ptr = file_offset + (dest_base - magic)`, **nunca** copiar el valor del archivo tal cual. En `.yelo`, el header OS en `0x70` indica flags (memory upgrades, mod data files); hay que honorsarlos, no rechazarlos.
2. **Caminar dependencias**: `tagref` = `{group(4CC), path/name}` (CE guarda handle+offset); se sigue **cada referencia y cada bloque/reflexivo** según el esquema del grupo (`tag_schema_*`, `tag_validate.c`). Un grupo sin esquema conocido **no se puede empaquetar**, y por tanto se descarta su root. Protección de mapas: tags sin grupo/path (`<protected>`, FFFFFFFF) → `groupless_tags_regroup` infiere el grupo de quien los referencia; nombres sintéticos deterministas por mapa ( pickup text, carpeta stock, actor+arma… ).
3. **Datos crudos**:
   - `bitm` píxeles y `snd!` muestras **no están en el `.map`**: viven en `bitmaps.map`/`sounds.map` (o en el propio `.yelo` si los incluye). Se localiza el tag homónimo por handle en esos resource maps y se copia el rango de bytes; OpenCE los guarda por rangos dedup en el pack y los lee **perezosamente** al dibujar/reproducir. Un resource map de otro idioma tiene handles distintos → verificar contenido, no solo handle.
   - `mod2` vértices/strips están en el rango de model data del mapa; hay que reconstruir los vertex/index buffers de la build destino (CE: strips precompilados y vértices sin comprimir de 68 B, ≤65535 vértices, ≤22 nodos).
   - `snd!` Ogg Vorbis de CE debe seguir en formato que CE 1.10 sepa reproducir (OpenCE los convierte a ADPCM de Xbox; **nosotros no**).
4. **Reglas de copia al destino**: root que el mapa destino ya tiene → se deja el destino; **scenario/structure/vehicle/globals nunca se copian** (referencia → tag del mismo nombre en destino o NONE); un tag pedido desde dos mapas se copia una vez (el primero); todo el root se toma o no se toma (si una dependencia falta o no cabe, se descarta); límite observado 2048 tags / 32 MB / 16 mapas / 8 packs; al final `tag_loaded(group,name)` devuelve el índice destino.
5. **Red**: los tags se **añaden al final de la tabla**, con lo que todos los índices posteriores se desplazan. En multijugador cada máquina debe importar los mismos roots en el mismo orden; OpenCE ordena por mapa+nombre y registra un **fingerprint** de la tabla (`tag_import_tag_table_fingerprint`) que debe coincidir en host y clientes.

### 1.3 Lo que NO existe en `Opence-nuevo\OpenCE`

Auditado por grep: esa raíz no contiene `tag_import.c`, `tag_bundle.c` ni `tag_injector.c` (es un snapshot anterior/reducido). La implementación de referencia está en `halo-content-evolved-main\*`.

---

## 2. Diseño para nuestro `dinput8.dll` (sin compilar `.pack` a mano)

### 2.1 Arquitectura runtime

- **Entrada**: `C:\HALOCE\bots\donor_maps\*.map` y `*.yelo` (más sus `bitmaps.map`/`sounds.map`/`loc.map` hermanos o en `donor_maps\resource\`). Sin herramientas externas: el propio DLL hace en `OnMapLoad` lo que `ce_tags extract` haría离线.
- **Módulos nuevos (en el DLL, no en este plano código)**:
  - `DonorMap` reader: parser bounds-checked del header CE/OS, `base_address/magic`, tag instances, `tags.index`, resource maps; **solo lectura**, nunca `reinterpret_cast` sobre el archivo.
  - `BundleWalker`: BFS desde cada root `bipd`/`weap` por tagrefs+reflexivos (esquemas para los grupos de la whitelist), produce lista de tags + rangos de datos crudos + mapa de `old_handle → root_index`.
  - `HeapInjector`: reserva memoria en el tag heap ya expandido por OpenSauce (§100), amplía `tag_instances`, escribe cada tag con punteros reubicados y reemplaza referencias por índices destino (crea nuevos handles con sal). Modelos: reconstruir buffers; bitmaps/sounds: registrar descriptor de datos con puntero a los bytes del donante cacheados.
  - `InjectedRegistry`: `{group4CC, path, dest_index, handle, donor_file, fingerprint}` global; expone `Find(group,name)` y listas por grupo.
  - `DonorCache`: fichero `bots\donor_cache\<sha256(map+length+tag_offset+tag_size+resource_hashes)>.bin` con los bundles ya resueltos (formato propio tipo `rpak`: offsets 32-bit relativos, rangos dedup, sin zlib o con zlib), se reutiliza si el fingerprint coincide; si no, se regenera. Carga instantánea en los mapas posteriores.
- **Enganche**: `InitializeForNewMap`/`OnMapLoad` de OpenSauce (ya con la memoria de tags ampliada), **antes** de que `ChooseCampaignBiped`/`ChooseCampaignWeapon` y el Lua lean el tag heap. Si la inyección falla, se deja el mapa intacto y se escribe `opence_tag_inject.log` (append + `fflush`) con el motivo; el modo degradado es la prioridad.
- **Caché en memoria**: las copias se liberan al cambiar de mapa; el `DonorCache` en disco sobrevive; los bytes crudos se mantienen mientras el mapa cargado los use.

### 2.2 Registro para Campaña / MP / Lua

- `ChooseCampaignBiped(slot,human)` y `ChooseCampaignWeapon(slot,human)` (§91–§95) consultan **primero** `InjectedRegistry` (grupo `bipd`/`weap`, filtros de nombre existentes: `spartan/cyborg/odst/marine/crewman/elite`, whitelist de armas) y caen a los tags del mapa solo si no hay inyectados. Así un mapa vanilla obtiene Spartans/ODSTs/Elites y armas de SPV3.3 sin editar el mapa.
- Lua: ampliar la tabla `bots` con `bots.get_injected_tags(group)` → `{{path, index, handle}...}` y `bots.inject_root(group4cc, path, donorFile)` para pedir un root concreto; `bots.spawn_object` ya recibe tag handle y funcionará con los inyectados.
- MP/netcode (§18–§41): **solo inyectar en partidas donde todos tengan los mismos donantes y el mismo orden**; registrar el fingerprint en el log y compararlo host/cliente; si algún cliente no los tiene, rechazar el join o no inyectar (nuncamezclar índices). Para campaña local (1 máquina) no hay problema.

### 2.3 Hoja de ruta T0–T4 y validaciones

| Fase | Contenido | Validación |
|---|---|---|
| **T0** | Parser de `donor_maps\*.map/.yelo` + resource maps; lista de tags por grupo y paths; log de base_address/magic. **Cero escritura en el juego.** | `opence_tag_inject.log` enumera los `bipd/weap` de un mapa SPV3.3 y sus dependencias; comparar con `ce_tags find`. |
| **T1** | `BundleWalker` con esquemas de `bipd→unit/actor/weapon→mod2/antr/coll/effe/jpt!/bitm/snd!`; detección de tags sin esquema → root descartado; extracción de rangos de `bitmaps.map`/`sounds.map`/.yelo. | bundle de `weapons\sniper rifle` contiene todos sus tags y sus píxeles/muestras; `ce_tags info` equivalente. |
| **T2** | `HeapInjector` en `OnMapLoad` con OpenSauce Tag Memory Upgrade + `tag_instances` ampliado, solo tags de estructura simple (sin datos crudos): índices y refs correctos. | `bots.get_injected_tags('bipd')` devuelve los paths; `bots.spawn_object` crea el biped inyectado sin crash; tabla de tags crece y el juego sigue cargando. |
| **T3** | Datos crudos (remap de píxeles/muestras/vértices) + `DonorCache` en disco + registro en Campaña/Lua. | En c20 vanilla aparecen Marines/ODST/Elites coloreados y armas de SPV3.3, con modelos/texturas/sonidos visibles; recarga de mapa instantánea desde caché; CRC del cache estable. |
| **T4** | Determinismo MP (fingerprint host/cliente, orden estable), presupuesto (≤2048 tags/32 MB), manejo de mapas protegidos, y-apagado (`bots.inject_root` inverso). | Host+cliente con los mismos donantes → fingerprints idénticos y mismos handles de armas; sin donantes → partida vanilla sin crash; mapa protegido → root descartado con log. |

**Riesgos principales**: (1) **bitmaps.map/sounds.map**: resource maps de distinta lengua/revisión tienen handles distintos; verificar por contenido y permitir `donor_maps\resource\` explícito; un `.yelo` autocontenido es el caso más seguro. (2) **Esquemas desconocidos** → no se puede caminar el root; descartar, nunca adivinar offsets. (3) **Mapas protegidos** (nombres nulos, groupless): nombres deterministas o rechazo. (4) **Desplazamiento de índices**: rompe msg 23/actions en red si no es determinista. (5) **Presupuesto de memoria** de la tag heap despite la upgrade. (6) **Sonido Ogg vs ADPCM** y vértices `mod2`: formatos destino distintos. (7) Caché corrupta: validar fingerprints y reconstruir. (8) Cualquier fallo debe dejar el mapa jugable (modo degradado).

---

## 3. Referencias

- `halo-content-evolved-main\docs\tag_injector.md` §Profiles/In a level, `port\linux\TAG_INJECTION.md` §Copying tags into a level / Network games / The pack file, `docs\custom_edition_caches.md` §Tag bundles / Loading and conversion.
- `halo-content-evolved-main\tag_tests\Test\{capsule.scen.tagref, weapon rack.scen.tagref, tags.index, tags.pack}` (formato real `OCTR/OCTI` + pack).
- `AGENTS.md` §91–§100: `ChooseCampaignBiped`/`ChooseCampaignWeapon`, whitelist, OpenSauce Tag Memory Upgrade y `opence_boot.log`.
