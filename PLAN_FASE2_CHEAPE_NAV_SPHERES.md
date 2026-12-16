# PLAN_FASE2_CHEAPE_NAV_SPHERES.md — Plano técnico Fase 2: CheApe nav_spheres + overlay opence_bots_map.cpp

> Build baseline: `dinput8.dll` §160A `FCD9BDB2...` (1 617 920 B), `haloce.exe` 1.0.10.621, VS2013 v120 Win32.
> Regla de oro: `scenario_definitions.hpp` / `ai_scenario_definitions.hpp` **solo** en `opence_bots_map.cpp` (TU del mapa); `opence_bots_module.cpp` **no** los incluye (rompe `blam::game_time_get`, §64 AGENTS.md).

---

## 1. Overlay C++ en `opence_bots_map.cpp` — Estructura exacta, offsets y static_assert

```cpp
// opence_bots_map.cpp — overlay local del s_scenario para des-padear la sección AI
#pragma pack(push, 1)
struct s_scenario_ai_overlay {
    // Campos previos a la sección AI (copia exacta de TagGroups::scenario hasta actor_palette)
    // ... (ver scenario_definitions.hpp:298-307)
    // Sección AI (reemplaza TAG_PAD(tag_block, 6) = 6 * 0x18 = 0x90 bytes)
    struct s_encounter_definition {         // 0xB0
        char name[32];                      // +0x00
        uint32_t flags;                     // +0x20
        int16_t team_index;                 // +0x24
        PAD16;                              // +0x26
        int16_t search_behavior;            // +0x28
        int16_t respawn_delay;              // +0x2A
        TagBlock squads;                    // +0x2C (0x18 bytes)
        TagBlock platoons;                  // +0x44
        TagBlock firing_positions;          // +0x5C (elem s_firing_position 0x18)
        TagBlock starting_locations;        // +0x74
        // ... resto hasta 0xB0
    };
    TagBlock actor_palette;                 // 0x18
    TagBlock encounters;                    // 0x18 (array de s_encounter_definition)
    TagBlock ai_command_lists;              // 0x18
    TagBlock ai_animation_refs;             // 0x18
    TagBlock ai_script_refs;                // 0x18
    TagBlock ai_conversations;              // 0x18
    // Scenery (ya tipados en BlamLib scenario_definitions.hpp)
    TagBlock scenery_palette;               // 0x18
    TagBlock scenery;                       // 0x18 (placements)
    // ... resto del scenario
};
#pragma pack(pop)

static_assert(sizeof(s_scenario_ai_overlay) == sizeof(TagGroups::scenario), "Overlay size mismatch");

struct s_firing_position {      // 0x18 (ai_scenario_definitions.hpp:64)
    real_point3d position;      // +0x00
    int16_t group_index;        // +0x0C
    int16_t runtime_cluster_index; // +0x0E
    PAD32;                      // +0x10
    int32_t runtime_surface_index; // +0x14
};

struct s_scenery_placement {  // BlamLib scenario_definitions.hpp
    int16_t palette_index;      // +0x00
    int16_t PAD;                // +0x02
    real_point3d position;      // +0x04
    real_euler_angles3d rotation; // +0x10
    float scale;                // +0x1C
    // ... bounds, flags
};
```

**Acceso en runtime:**
```cpp
Yelo::TagGroups::scenario* scenario = Yelo::Scenario::Scenario();
s_scenario_ai_overlay* ai = reinterpret_cast<s_scenario_ai_overlay*>(scenario);
```

**Validación:** `ai->encounters.Count <= 128`, `ai->firing_positions.Count <= 2048`, `ai->scenery.Count <= 1024`.

---

## 2. Firmas C puras expuestas desde `opence_bots_map.cpp` → `opence_lua_bridge.cpp`

```cpp
// opence_bots_map.hpp
extern "C" {
    // Firing positions: hasta max_count posiciones dentro de radio, filtradas por suelo y LOS
    int opence_get_firing_positions(float x, float y, float z, float radius,
                                    float* out_x, float* out_y, float* out_z,
                                    int16_t* out_group, int16_t* out_cluster, int max_count);

    // Scenery exclusions: bounding spheres de scenery sólido (collision_model != NONE)
    int opence_get_scenery_exclusions(float* out_x, float* out_y, float* out_z, float* out_radius, int max_count);
}
```

**Implementación (resumen):**
- `opence_get_firing_positions`: recorre `ai->encounters[i].firing_positions[j]` (stride 0x18), calcula distancia al punto `(x,y,z)`, acepta si `dist <= radius` y `opence_bots_segment_clear(eye, fp_pos, ignore_human, NONE, NONE)` y suelo válido (`normal.z >= 0.62` vía `raycast_surface`). Devuelve `count`.
- `opence_get_scenery_exclusions`: recorre `ai->scenery` placements, lee `scenery_palette[placement.palette_index]`, si tiene `collision_model` válido usa `bounding_radius` (o aproxima con `scale * model_radius`), llena arrays. Devuelve `count`.

**Bindings en `opence_lua_bridge.cpp`:**
```cpp
static int L_GetFiringPositions(lua_State* L) { ... }  // opence.firing_positions(x,y,z,radio) -> {{x,y,z,group,cluster},...}
static int L_GetSceneryExclusions(lua_State* L) { ... } // opence.scenery_exclusions() -> {{x,y,z,radius},...}
```

**Inyección en `auto_nav_forge.lua` (`on_map_load`):**
```lua
function on_map_load(map_name)
    local fps = opence.firing_positions(0,0,0, 5000) -- radio grande = todo el mapa
    for _, fp in ipairs(fps) do
        local id = add_node(fp.x, fp.y, fp.z)
        nodes[id].priority = 99
        nodes[id].is_firing = true
        nodes[id].group = fp.group
    end
    local exclusions = opence.scenery_exclusions()
    for _, ex in ipairs(exclusions) do
        mark_exclusion_zone(ex.x, ex.y, ex.z, ex.radius)
    end
end
```

---

## 3. Especificación exacta de los 4 archivos de `Halo1_CheApe` para `nav_spheres` (0x1C)

### 3.1 `TagFieldReplacements\Scenario.hpp`
```cpp
// Nuevo bloque en s_scenario (añadir tras scenery/ai_conversations)
struct s_nav_sphere {           // 0x1C (alineado a 4)
    real_point3d position;      // +0x00
    float radius;               // +0x0C
    int16_t group_index;        // +0x10
    int16_t type;               // +0x12 (0=firing, 1=cover, 2=waypoint, 3=exclusion)
    int32_t flags;              // +0x14
};
TagBlock nav_spheres;           // 0x18 (count, address)
```
**Offset en s_scenario:** colocar tras `ai_conversations` (último bloque AI actual) para no romper layouts existentes; `static_assert` en `yelo_definitions.cpp` valida tamaño total.

### 3.2 `yelo_definitions.cpp`
```cpp
// Registro de grupo tag
const tag k_group_tag_nav_sphere = 'nvsp';

// Definición del tag nav_sphere
s_tag_block_definition nav_sphere_definition = {
    k_group_tag_nav_sphere,
    sizeof(s_nav_sphere),
    0,  // flags
    "nav_sphere",
    nullptr  // no sub-blocks
};

// Registro en la tabla de definiciones custom de Yelo
RegisterCustomTagDefinition(&nav_sphere_definition);

// Static assert del tamaño total del scenario con el nuevo bloque
static_assert(sizeof(s_scenario_with_nav_spheres) == expected_size, "Scenario size mismatch");
```

### 3.3 `TagPreprocess_Scenario.inl`
```cpp
void PreprocessScenarioNavSpheres(s_scenario* scenario) {
    if (!scenario || scenario->nav_spheres.Count == 0) return;
    
    // Validar cada nav_sphere
    s_nav_sphere* spheres = TagBlockGetElements(s_nav_sphere, scenario->nav_spheres);
    for (int i = 0; i < scenario->nav_spheres.Count; ++i) {
        s_nav_sphere* s = &spheres[i];
        // Clamp radius > 0
        if (s->radius <= 0.0f) s->radius = 0.5f;
        // Validar group_index dentro de límites de encounters
        // Flags: bit 0 = activo, bit 1 = solo campaña, bit 2 = solo MP
    }
    
    // Reubicar punteros si el tag data se movió (tag_bundle)
    // scenario->nav_spheres.Address = new_address;
}
```

### 3.4 `CheApeCore` (punto de entrada)
```cpp
// En CheApeInitialize() o equivalente
Yelo::TagGroups::RegisterPreprocessCallback(PreprocessScenarioNavSpheres);
```

---

## 4. Compilación CheApe.dll — Release|Win32 (toolset v120)

```cmd
REM Desde raíz del repo
build_win32.cmd "OpenSauce\OpenSauce_HEK.sln" Release Win32
REM O MSBuild directo:
MSBuild.exe OpenSauce\Halo1\Halo1_CheApe\Halo1_CheApe.vcxproj /p:Configuration=Release /p:Platform=Win32 /p:PlatformToolset=v120 /nologo /v:minimal /clp:ErrorsOnly
```

**Artefactos generados (verificados §6 AGENTS.md):**
- `bin\ReleaseGuerilla\Win32\Halo1_CheApe\CheApeDLLG.dll` (Guerilla)
- `bin\ReleaseSapien\Win32\Halo1_CheApe\CheApeDLLS.dll` (Sapien)
- `bin\ReleaseTool\Win32\Halo1_CheApe\CheApeDLLT.dll` (Tool)

**Compatibilidad mapas estándar:**
- `nav_spheres.Count = 0` → `PreprocessScenarioNavSpheres` retorna inmediato → cero overhead, mapas sin el bloque cargan idéntico.
- En Sapien/Tool: el bloque aparece en la UI del scenario como "Nav Spheres" editable; al compilar `.scenario` → `.map`/`.yelo` se serializa el `TagBlock` estándar.

---

## 5. Orden de ejecución mañana (listo para compilar)

1. **Paso 1 (C++ mapa):** Añadir overlay `s_scenario_ai_overlay` + `opence_get_firing_positions` + `opence_get_scenery_exclusions` en `opence_bots_map.cpp/.hpp`; compilar `Release|Win32` → 0 errores; verificar bytes `opence_get_firing_positions` en DLL.
2. **Paso 2 (Lua):** Añadir bindings `L_GetFiringPositions` / `L_GetSceneryExclusions` en `opence_lua_bridge.cpp`; actualizar `auto_nav_forge.lua` con inyección `priority=99` + `mark_exclusion_zone`; sintaxis con `lua_check.exe` → deploy a `C:\HALOCE\bots\scripts\`.
3. **Paso 3 (CheApe):** Editar los 4 archivos listados en §3; compilar `OpenSauce_HEK.sln` `Release|Win32`; copiar `CheApeDLL*.dll` a `C:\HALOCE\` (o carpeta HEK del usuario).
4. **Paso 4 (Validación usuario):** En c20/b40 con `auto_nav_forge` activo → `Save Nav` genera `nav_cache\<map>.lua` con nodos `priority=99` (firing positions) y zonas de exclusión de scenery; en Sapien nuevo bloque "Nav Spheres" editable y persistente en `.map`.

---

## 6. Candados y riesgos (no negociables)

| Ítem | Regla |
|------|-------|
| Includes | `scenario_definitions.hpp` **solo** en `opence_bots_map.cpp`; `opence_bots_module.cpp` **no** lo incluye (§64). |
| Overlay | `static_assert(sizeof(overlay) == sizeof(TagGroups::scenario))` obligatorio; cualquier cambio en BlamLib rompe la aserción → detectado en build. |
| CheApe | El bloque `nav_spheres` es **opcional** (count=0 por defecto); preprocesador salta si vacío; no rompe mapas legacy. |
| Lua | `auto_nav_forge` arranca `[OFF]` (§46); se activa en F8 → Lua Scripts; `on_map_load` gateado por `opence.map_ready()` (§158B/C). |
| Netcode | No tocar `opence_bots_donor.cpp` / `opence_bots_net.cpp` / `opence_bots_ballistics.hpp` (intactos). |
| Build | `Release|Win32` v120; `build_win32.cmd` o MSBuild con `/nologo /v:minimal /clp:ErrorsOnly`. |

---

**Verificación rápida (grep):**
- `grep -n "static_assert.*scenario" opence_bots_map.cpp` → debe existir.
- `grep -n "opence_get_firing_positions\|opence_get_scenery_exclusions" opence_bots_map.cpp` → firmas expuestas.
- `grep -n "k_group_tag_nav_sphere\|nav_spheres" OpenSauce/Halo1/Halo1_CheApe/TagFieldReplacements/Scenario.hpp` → bloque definido.
- `MSBuild .../Halo1_CheApe.vcxproj /p:Configuration=Release /p:Platform=Win32` → 0 errores → 3 DLLs en `bin\Release*/Win32/Halo1_CheApe/`.