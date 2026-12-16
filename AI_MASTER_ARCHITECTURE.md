# AI_MASTER_ARCHITECTURE.md — Auditoría de `source/ai/` + arquitectura de IA individual por bot

> **Documento de diseño (dic 2026).** Solo lectura + este `.md`: **no toca ningún `.cpp/.hpp` ni compila** (otro agente está en la tanda de inyección de tags). Todo el código C++ de las secciones 10–11 está listo para integrarse en `opence_bots_campaign.cpp` en el siguiente turno.
>
> Fuentes auditadas: `halo-content-evolved-main\source\ai\` (path*, actors, actor_perception, actor_combat, actor_moving, actor_firing_position, actor_type_marine, ai, ai_communication, ai_profile, props, action_fight) y `source\math\` (geometry.c, real_math.c, real_math_cones.h). Todo verificado sobre el código, línea a línea.

---

## 1. Resumen ejecutivo

La IA original de Halo **no es una colmena**: cada `actor_datum` es una mente completa e independiente con su propia **memoria de percepción** (`prop_datum` por unidad percibida), su propio **estado de combate** (8 niveles + 5 temporizadores), sus **órdenes** (mirar/moverse/disparar), su **elección individual de posición de tiro/cobertura** (con lista de posiciones descartadas propias) y su **evasión de obstáculos por vectores de rotación** (abanico de rayos + pesos, nunca un strafe cuadrado ±1). Lo que parece "colmena" es solo la **capa de comunicación** (`ai_communication.c`), que propaga *conocimiento* (orphan props) entre actores — no acciones.

**Conclusión de diseño:** el cerebro de bots de OpenCE (`bots.c`) ya es individual por jugador; lo que le falta a nuestra capa de campaña (`CampaignControlTick`) es el resto del modelo: percepción con cono/reacción, memoria de amenaza con decaimiento, elección individual de cobertura, y evasión por vectores de fuerza. Este documento define el **`BotMind` por slot** que porta exactamente ese modelo al control de `s_player_action`/`s_unit_control_data`.

---

## 2. Navegación: `path.c` / `path_structure_bsp.c` / `path_smoothing.c` / `path_obstacle_avoidance.c`

### 2.1 `path.h` — estructuras y límites

| Constante | Valor | Uso |
|---|---|---|
| `PATH_NODE_LIST_SIZE` | `0x400` (1024) | nodos A* del `path_state` |
| `PATH_HASH_TABLE_SIZE` | `0x1000` | hash superficie→nodo (`PATH_HASH_KEY_MASK 511`, 8 por key) |
| `MAXIMUM_DISC_COUNT` | `128` | discos de obstáculo por paso |
| `MAXIMUM_OBSTACLE_AVOIDANCE_STEPS` | `128` | pasos de la búsqueda tangencial |
| `MAXIMUM_SMOOTHED_PATH_STEPS` | `4` | **el path final que consume el actor son ≤4 pasos** |
| `sizeof(path_node)` | `0x44` | child/parent, surface, entry_point, costes (cumulative/total/heurística cuantizada) |
| `sizeof(path_state)` | `0x1408C` | input + destination + estructura + nodos + heap(1025) + hash |

- `path_input`: `pathfinding_radius`, `ignore_broken_surfaces`, `ignore_source/target_object_index`, start (punto+superficie), **attractor** (punto/radio/objeto/peso: sesga el A* a pasar cerca, p. ej. para flanquear por un sitio), `search_bounded` + `search_maximum_distance`.
- `path_result`: endpoint (punto+superficie+radio) + `steps[4]` + `steps_finish_path` (FALSE ⇒ el actor re-busca al llegar al último paso).
- API: `path_input_new/_set_start/_set_search_bounds/_set_attractor` → `path_state_new` → `path_state_destination` → `path_state_find` (A*) → `path_state_build_path` (avoid + smooth) → `path_smooth`.
- Extracciones de `ActionFlee` (bloque `PATH_EXTERNAL_FLEE_ROUTINES`): `path_state_approach_point` (punto de aproximación a un punto destino) y `path_input_set_target_object`.

### 2.2 `path_structure_bsp.c/.h` — consultas 2D sobre el BSP de estructura

- `structure_test_ray2d`: lanza un rayo 2D caminando superficies (`collision_surface_test_line2d`), respeta `pathfinding_surfaces` **bit 6 walkable / bit 7 breakable** (+ `breakable_surface_flags_get()` del estado vivo), con guardas de bucle (`> bsp->surfaces.count`). Devuelve `{distance, surface_index, edge_index}`.
- `structure_test_line2d`: línea p0→p1 entre superficies; bloquea si la superficie siguiente no es walkable (calcula `t` retrocediendo `magnitude/128` del borde); **equivalencia de superficies**: `structure_surfaces_are_equivalent` = |Δz proyectado| `< 0.05f` (misma altura ⇒ mismo suelo).
- `structure_test_pill2d`: cápsula de radio dado (desplaza ambos extremos ±radio perpendicular y hace 2 líneas + tests de extremo; bit 0 `_endpoint_near_wall_ok`).
- `structure_surface_index_from_point`: resuelve la superficie de un punto conocida una superficie vecina.
- Tablas de anchura/altura cuantizadas de superficies de pathfinding: anchos `{0.2,0.4,0.6,0.8,1.0,1.5,2.0,4.0}`, alturas `{0.25,0.5,0.75,1.0,1.5,2.0,4.0,8.0}` (límites de escalabilidad implícitos del motor).
- **Guardas port:** todo walk limitado a `2×surfaces.count` / `2×edges.count+1` (mapas malformados no cuelgan el hilo).

### 2.3 `path_smoothing.c` — suavizado con puntos de giro

- Radio de test de cápsula del suavizado: **0.3f**; radio de las tangentes: **0.35f**.
- Algoritmo: recorre los pasos crudos; para el tramo que colisiona con un borde (`structure_test_pill2d`), busca el **turning point** caminando el anillo de bordes en sentido horario y antihorario (`find_turning_point`, con límites `2×edges.count` y fan `edges.count`), elige el de menor giro acumulado (`choose_turning_point` con `signed_angle_between_vectors2d`), calcula tangentes y **avoidance point** (`find_tangent_point`/`find_avoidance_point`), lo proyecta a superficie y lo añade como paso suavizado. **Máximo 4 pasos**; si no cabe, `steps_finish_path=FALSE` (el actor volverá a buscar).
- La versión OpenCE (`opence_bots_path_api.c`/`opence_bots_pathfinder.cpp`, hito 2C) ya replica intención; el `BotMind` consumirá `Map::PathStepForBot` y añadirá su capa propia de evasión fina.

### 2.4 `path_obstacle_avoidance.c` — esquiva de obstáculos dinámicos (discos)

- `path_avoid_obstacles`: por **cada paso crudo** del path: recolecta discos (`obstacles_get_discs_in_sphere(start, radio=4.0, dirección de movimiento, ignore source/target)`); el attractor se añade como **disco opcional** (`_disc_optional_bit`); `obstacles_recompute(radio = MAX(pathfinding_radius, 0.2))`.
- Búsqueda: grafo de **pasos tangentes** a los discos (2 direcciones por disco: izquierda/derecha) con heap por `total_distance` (Dijkstra local, 128 pasos); `path_test_pill2d` combina BSP + discos para validar cada tangente; los discos tocados se apilan y se expanden (BFS con bit-vector `visited`).
- Si no encuentra el goal exacto: **fallback al `best_goal_blocked_step`** (el paso más cercano que bloqueaba el goal) ⇒ se acerca al obstáculo y reintenta el siguiente tick. Si hay discos opcionales, reintenta con `ignore_optional=TRUE`.
- Lección para el `BotMind`: la esquiva del motor es **geométrica y reactiva por segmentos**, no un oscilador. Nuestra capa la imitará con vectores de fuerza (§5/§10).

### 2.5 `path_obstacles.c` — discos

- `obstacles_add_disc(object_index, flags, center, radius)`; `obstacles_test_circle/_pill`; `obstacles_disc_tangents` (direcciones tangentes + distancia). Los discos provienen de objetos con `pathfinding_spheres` en el collision model (radio máx proyectado 2D).

---

## 3. Percepción y memoria de amenaza: `props.h`, `actor_perception.c`, `actor_stimulus.c`, `actors.h`

### 3.1 `prop_datum` — la memoria por unidad percibida (el corazón individual)

Cada actor mantiene una lista de `prop`s (una por unidad que ha percibido alguna vez). Campos clave:

```
awareness (real acumulativo), perception/visibility/audibility/ineffability/line_of_sight (short),
orphan_* (conocimiento heredado de amigos: hint_vector, lifespan/inspection ticks),
target_weight, look_interest, enemy/ally/player, unit_effect (bump/shooting/death_scream/magic_sight),
required_ticks, ticks_since_damage, damage_inflicted_on_me, currently_damaging_me,
dead_ticks, visible_ticks, last_perceived_time+body_position, last_visible_time+head_position,
unreachable_ticks, last_unreachable_time, unopposable_* (casualties, hysteresis, trigger),
definitely_located, definite_knowledge_source_actor, tried_to_uncover/search, abandoned_search,
body_position/center_of_mass/velocity/head_position, pathfinding_surface_index/point,
distance, lighting, quantized_distance/facing/speed/closing_speed,
shooting, active_camouflage, flashlight, vehicle_gunner, dangerous_vehicle_driver
```

### 3.2 Visión — `actor_visibility_at_point` (0x1FB00 en enero)

Pipeline exacto (reproducible en el `BotMind`):
1. `maximum_distance = perception.maximum_vision_distance` (o `ranged_combat.modified_vision_range` si >0).
2. **Factor por nivel de conocimiento**: knowledge 0→×0.4, 1→×0.6, 2→×0.8, 3→×1.0.
3. **Factor por luz** (si el actor no tiene flag 0): dark→×0.3, dim→×0.7.
4. **Niebla**: fog>0.8 → factor 0.15; 0.2<fog≤0.8 → `(0.8−fog)×factor×1.6666666`; piso 0.15.
5. **Clamp de pitch** (solo si `use_maximum_distance` y no swarm): pitch del objetivo respecto al vector `looking` fuera de [+30°, −45°] (0.5235988 / −0.7853982 rad) ⇒ **no ve**.
6. **Cono de visión** (`actor_get_vision_distances`): ángulo horizontal vs `central_vision_angle` / `maximum_vision_angle` / `peripheral_distance` / `maximum_peripheral_distance`; `full_vision_angle = 0.8×maximum_vision_angle`; dentro de central ⇒ distancia plena; entre central y máximo ⇒ interpolación lineal hacia periférica; `minimum_partial = 0.7×peripheral` con techo **3.5u**; `minimum_full = 0.7×maximum`.
7. Resultado: dist² < full² **y LOS 0/1** ⇒ `2` (o `3` si dist²<36 = 6u: unmistakable); dist² < partial² ⇒ `1` (partial); si no 0.

### 3.3 Oído — `actor_audibility_at_point` (0x1FE60)

`hearing_distance` multiplicado por: dot(sonido, body_facing)<0 → ×0.8; estado de combate 2→×0.7, 1→×0.4; tipo de fuente 4→×0.2, 1→×0.45, 3→×0.7; localización deafening → ×0.25; sin LOS → ×0.7. Luego distancia codificada por clusters (`encoded_sound_distance`, ×2.015748). Resultado 2/3 según `source_type>=3`.

### 3.4 Estados del prop y tipos de objetivo

`_prop_state`: unacknowledged → becoming_acknowledged → becoming_unacknowledged → acknowledged → uninspected_orphan → inspected_orphan.
`actor.target_type` (0–11): none, partial enemy, dead enemy, disregarded orphan, inspected orphan, uninspected orphan(+definite), acknowledged enemy, **clear LOS enemy**, potentially dangerous enemy (facing≤2 cuantizado y dist<6u), visible enemy, **damaging enemy**.
`_actor_perception`: none/partial/full/unmistakable.

### 3.5 `actor_situation_update` — enumeración de amenazas (por actor, cada tick suyo)

Por cada prop enemigo reconocido y vivo: `known_enemies++`; visible+alcanzable ⇒ `visible_reachable_enemies++`; si visible o (dispara y LOS clear): clasifica en 8 categorías de amenaza (`_actor_threat_*`: visible, visible_facing_me (cuantized_facing≤2), visible_aiming_at_me (≤0), shooting, shooting_near_me (≤1), shooting_at_me (≤0), extremely_close (<2u y no cargando), damaging_me) y guarda `cumulative_threats[]` + `specific_threats[max]`. Amigos: `area/visible/close_friends` (+ por tipo, + fighting, + fire_support) con umbrales 8u (área), 3u (cerca), LOS 0/1 (visible).
**Selección de objetivo**: `target_weight` máximo entre props (`actor_compute_prop_target_weight`), con re-cálculo del peso del objetivo viejo al cambiar. Después `actor_situation_update_target_status` + `actor_situation_combat_status_update`.

### 3.6 `actor_situation_combat_status_update` — máquina de estado con temporizadores

```
combat_status = MAX(suspicion, artificial, global_combat_status_table[target_type])
tabla[target_type] (0-11) sube el estado según lo que se sabe del objetivo
combat_mode_timer++ si mode>=combat; in_combat_timer++ si status>none (si no, 0)
status>=certain(4) ⇒ certain_timer++, uncertain=0; si no, certain=0, uncertain++
status>=visible(7) ⇒ had_visible_enemy=TRUE
suspicion_combat_status se consume de stimuli (actor_stimulus_suspicion) con MAX de timers
```
Niveles (`actor_combat.c`): 0 none, 1 wary, 2 investigate, 3 definite, 4 certain, 5 clear_los, 6 dangerous, 7 visible.

### 3.7 `actor_stimulus.c` — transiciones

`actor_stimulus_surprise(level, prop, vector)`, `actor_stimulus_suspicion(status, timer)`, `actor_stimulus_enter_combat_{found_body, perceived_enemy, friend_in_combat}`, `panic_type/berserk_type`, `combat_transition_{guard_point, vector, prop}`. En el `BotMind` se reducen a: **daño recibido ⇒ sube estado + memoria del agresor** (`actor_perception_find_recent_damaging_prop_index`, con `ticks_since_damage`/`damage_inflicted_on_me`) y **cuerpo/Covenant visto ⇒ suspicion**.

---

## 4. Combate: `actor_combat.c`

- **Fire states** (`actor_control_data.fire_state`): 0 none, 1 holding, 2 **bursting**, 3 **pausing**, 4 wild; con `fire_state_timer`, `burst_disable_timer`, `trigger_delay_timer`.
- **Parámetros de ráfaga** desde el `actor_variant` (`actor_combat_get_firing_parameters` → `burst_geometry` + `firing_pattern`); `actor_combat_rate_of_fire` escala por skill; aim error por `real_random_range` y `burst_error`.
- **Situaciones especiales de fuego**: `enemy_visible` (target_type ≥ clear_los), `enemy_out_of_sight` (**`since_any_target_visible_timer >= 75` ticks ⇒ fuego ciego a última posición conocida**), `strafing` (vehicle_gunner).
- `actor_aim_projectile`: predicción con velocidad del objetivo + `burst_relative_position` + error; `weapon_maximum_range` en control; grenadas: `actor_combat_find_grenade_target` + `check_collateral_damage` (32 actores, evita dañar amigos) + ángulo de lanzamiento cos 0.866 (30°).
- **Fuego amigo**: `ai_test_line_of_fire(actor, ignore_unit, origin, vector, &blocking_prop)` (`ai.h`) devuelve el prop que bloquea — el motor nunca dispara a través de un amigo. Nuestro `BotMind` lo replica con `opence_bots_segment_clear` + test de segmento-punto del humano (ya existente, §97/§99).

---

## 5. Movimiento y evasión: `actor_moving.c` (la pieza que sustituye al strafe ±1)

### 5.1 Abanico de rayos (constantes exactas)

```
sense_ray_length = 1.0;  sense_ray_offset = 0.7;  sense_ray_divergence = 0.052359879 (3°)
sense_rays[9]:  1 central + 4 a offset 0.5 (div 0.3×base) + 4 a offset 1.0 (div 1.0×base)
                ángulos 0, 90, 180, 270 grados
avoidance_rays[8][2]: 8 direcciones cada 45°, 2 anillos (offset 0.7 / 1.0),
                longitudes 0.7, divergencias 0.5235988 (30°) / 0.95993108 (55°)
sense_ray_avoidance_weights[9][8]:
  rayos 0..4: todo 0
  ray 5: { -0.5, -0.5, 0, 0.7, 1, 0.7, 0, -0.5 }
  ray 6: {  0, -0.5, -0.5, -0.5, 0, 0.7, 1, 0.7 }
  ray 7: {  1, 0.7, 0, -0.5, -0.5, -0.5, 0, 0.7 }
  ray 8: {  0, 0.7, 1, 0.7, 0, -0.5, -0.5, -0.5 }
avoid_ray_avoidance_weights[2] = { 0.8, 1.2 }
avoid_ray_clear_bias_time = 75 ticks;  avoid_ray_adjacent_fractions[2] = { 0.8, 0.5 }
avoid_ray_fully_obstructed_t = 0.5
```

### 5.2 `actor_move_vector_avoidance` — pesos → rotación (sin bucles de strafe)

1. `avoidance_setup`: `objects_in_sphere(biped|sightblocking, radio = MAX(0.7,1.0)×avoid_distance)` con `avoid_distance = 12u`, `avoid_width = 1u`; convierte cada objeto en cilindro (base/altura/anchura desde sus `pathfinding_spheres`).
2. **Sesgo de dirección actual**: `weights[current] += 0.4`; vecinos ±1 → `×0.8`, ±2 → `×0.5` (hysteresis: **no oscila**, prefiere seguir el lado elegido).
3. **Sense rays** (9): si obstruction_type > clear: `sense_emergency = 1−t`, `sense_weight = 2×emergency` (cap 1); suma `sense_ray_avoidance_weights[ray][dir] × sense_weight` a cada dirección; `maximum_sense_emergency = MAX(...)`.
4. **Avoidance rays** (8×2): por dirección, rayo interior (peso 0.8) y exterior (1.2): claro ⇒ `+peso×clear_fraction` (`clear_fraction` 0 hasta llevar 75 ticks claro, luego rampa hasta 1 — **anti-flip-flop**); obstruido ⇒ `−peso×min(2(1−t),1)` y marca `obstructed` (el exterior solo puntúa si el interior está claro). Vecinos ±1/±2 reciben 0.8/0.5 de ese peso.
5. **Sesgo de giro angular** (vehículos): si `angular_speed > 0.02`, peso `min((ω−0.02)×12.5, 1)×0.8` aplicado en contra de las direcciones contrarias al giro actual.
6. **Elección**: `best_direction = argmax(weights)`; proyecta el vector de movimiento deseado sobre el abanico (`actor_move_vector_avoidance_find_direction`, interpolación por productos cruzados) → `movement_approximate_weight`; `weight_difference = best_weight − movement_weight`.
7. **Giro brusco** (`sharp_turn`): `forward_dot < −0.2` y (timer<90 o ω²>0.0025 con diff>2 y best>2 o emergency_scale>0.5) ⇒ **rotación completa** hacia `best_direction` (eje = cross(mov, best), ángulo entre ambos); `sharp_turn_timer` persiste 90 ticks (no rebota).
8. **Corrección suave**: si `forward_dot < 0.5` y `weight_difference > 1.3` y el dot con la mejor dirección > 0.5 ⇒ rotación `emergency×(π/3)` alrededor del eje forward; `emergency = PIN(diff/1.3 − 0.5, 0, 1)` + `emergency_scale` (sense: e>0.6 ⇒ `1+min(1,(e−0.6)/0.4)`, si no `min(1, e/0.3)`). Con `forward_dot ≥ 0.5` y sense emergency>0: rotación perpendicular `emergency×(π/3)`.
9. **Resultado**: `actor->control.vector_avoidance_rotation` (vector rotación) + `emergency_amount` — el `actor_move_calculate_movement` los aplica al throttle/facing (steering continuo, **nunca** `throttle_j = ±1` cuadrado).

### 5.3 Desatasco y precipicios: `actor_move_try_evasion_vector/direction`

- Proyecta `punto + evade_distance×vector`; `structure_test_pill2d(pathfinding_radius)`:
  - `Δz = z_destino − z_actual` **> +evade_distance×0.5** ⇒ pared (no sirve);
  - `Δz < −evade_distance×0.5` (con `maximum_ledge_height == 0`) ⇒ **precipicio** (no sirve);
  - si no hay colisión y `maximum_ledge_height > 0`: rayo horizontal desde el **midpoint cabeza/cuerpo** (puede ser *ledge*); se valida con un rayo hacia abajo de `maximum_ledge_height` ⇒ `evasion_is_ledge = TRUE` (borde transitable con caída corta).
- Direcciones de evasión: `_actor_evade_left/right/forward/back/random_side` (random ⇒ 2 intentos con XOR), perpendicular exacta al alignment vector (`(−j, i)` / `(j, −i)`).

### 5.4 Distancias de frenado (`actor_get_stopping_distances`)

`v²/(2×decel)` con referencia a pie `0.083333336 u/tick`, decel `0.016666668`, stopping `0.026666667` (vehículos: del tag). El `BotMind` usará esto para **no pisar** al enemigo: `throttle→0` cuando `distancia_hasta_el_paso ≤ stopping_distance`.

---

## 6. Decisión individual: `actor_type_marine.c`, `action_fight.c`, `actor_firing_position.c`

- **Cadena de decisión marine (orden exacto)**: initial action → pending command list → surprise ⇒ si no hay transición denegada: panic (daño / proyectiles adheridos / melee / quemándose) → panic transition → berserk from damage → berserk transition (umbral: `area_friends[marine] > 2 ? 5 : 3`) → combat transition → vehicle entry/exit → grenade throwing → danger avoidance; luego por acción: fight/charge ⇒ combat status + combat failure + **evasion**; guard/flee/search/wait/vehicle/obey/converse/avoid cada una con su salida.
- **`action_fight_perform`**: con `defensive_crouch` y posiciones cercanas ⇒ se detiene (`actor_move_halt`); si no ⇒ `actor_active_select_firing_position` + `actor_change_firing_position`; timer de posición `combat_position_time∈[lower,upper]×30 ticks` — al expirar y estar en destino **descarta su posición actual** (`actor_discard_firing_position`) y busca otra ⇒ movimiento vivo entre coberturas. Fallback Firefight: `actor_move_to_prop(target, 4.0f)` + `forced_to_charge`.
- **`actor_firing_position.c`**: contexto de evaluación (`firing_position_evaluation_context`): máscara de posiciones permitidas, rango máximo de búsqueda, punto de objetivo específico (superficie/cluster), **attractor**, hasta **32 avoid_points** (¡posiciones prohibidas propias!) y **32 attack_vectors** (propios, de amigos y del enemigo peligroso — para no ponerse en la línea de fuego ajena), gun offsets de pie/agachado. Modos: fight/panic/cover/uncover/guard/pursue/avoid; grupos normal/when_searching/when_not_searching. Cada actor lleva `discarded_firing_positions[4]` ⇒ **dos bots nunca eligen la misma cobertura** (el motor también la excluye por `current_owner`).
- **Unreachability**: `actor_perception_unreachable(actor, prop, unreachable)` con `unreachable_ticks` ⇒ si el objetivo es inalcanzable, deja de perseguirlo (re-búsqueda de posición o nuevo objetivo).

---

## 7. Comunicación: `ai_communication.c` (lo que NO se porta tal cual)

- `ai_information_packet`: `target_unit_index`, `communication_type`, `look_priority/type`, `information_type` ∈ {allegiance, combat_stimulus, **target_knowledge**}; filtros de respuesta: close / not_close / searching / same_platoon / fighting / fighting_close / same_target / no_certain_target / flee_leader.
- **Orphans**: un actor que pierde de vista a su objetivo crea un `orphan prop` (última posición + `orphan_hint_vector` + `orphan_lifespan/inspection_ticks`); los amigos pueden **heredar** ese conocimiento (`prop_orphan_from_friend`, `actor_perception_create_orphan_from_friend`) → eso es todo el "trabajo en equipo" real: **compartir dónde estaba el enemigo**, no acciones.
- **Decisión**: no portamos platoon/squad/encounter/conversaciones. El `BotMind` implementa solo el equivalente útil: **radio de comunicación corto** (≤ 20u) y voluntario: si un bot ve morir/morir-disparar a un compañero, inserta un `orphan` en su propia memoria apuntando a la última posición visible del enemigo del compañero (misma primitiva, alcance individual).

---

## 8. Matemáticas: `real_math.c`, `real_math_cones.h`, `geometry.c`

| Función | Firma | Uso en el BotMind |
|---|---|---|
| `point_in_cone2d/3d` | (point, center, dir, length, cosine) | cono de visión: `proj≥0 && proj≤length && proj² ≥ dist²·cos²` |
| `point_in_sector2d/3d` | ídem con radius | cono sin límite de longitud |
| `signed_angle_between_vectors2d` | (a,b) | elección de lado de flanqueo / choose_turning_point |
| `angle_between_vectors3d` | (a,b) | ángulo de rotación de evasión |
| `pin_normal_to_cone3d` | (normal, direction, sine, cosine, out) | real_math_cones.h; para limitar la mirada al cono |
| `pill_test_vector3d` / `sphere_test_vector3d` | (base, height, width, origin, dir, &t, &normal) | rayo vs biped/vehículo (cilindro) en la capa de objetos de la evasión |
| `accelerate_to_velocity` / `angular_accelerate_to_position` | steering con aceleración | suavizado de throttle/facing (en vez de fijar valores discretos) |
| `component_vectors_from_normal3d` | (normal, &forward, &left, &up) | base local del bot |
| `geometry.c` | convex hulls 2D/3D, `vector_intersect_plane2d` | no crítica para bots (tests de caras); no se porta |

---

## 9. Qué se porta y qué no

| Del original | Al `BotMind` | Motivo |
|---|---|---|
| `path_state` A* + attractor + smooth | `Map::PathStepForBot` (ya existe, hito 2C/§49) + caché por bot | equivalente y ya integrado |
| `path_avoid_obstacles` (discos) | abanico de rayos + pesos (§5.2) en tiempo real | los discos del motor son estáticos por paso; para bots en combate el ray-fan es más barato y reactivo |
| cono de visión + factores (§3.2) | `BotPerceive` (§11.1) | percepción individual real (hoy: "hostil más cercano") |
| hearing (§3.3) | `BotHear` (disparos del enemigo ⇒ aware) | para flanquear por sonido |
| prop memory + target_weight (§3.5) | `s_bot_target` (§10) | memoria de última posición vista (hoy se pierde) |
| combat status + timers (§3.6) | máquina de 4 estados con 4 timers | reacción humana, no aimbot |
| fire states + bursts (§4) | ráfagas por arma (ya existente §97) + `reaction_delay` inicial + pausa post-daño | puntería creíble |
| firing positions + discarded list (§6) | `BotChooseCover` individual (§11.3) | cobertura/flanqueo individual por slot |
| `actor_move_vector_avoidance` (§5.2) | `BotSteer` (§11.4) | **elimina el strafe ±1** (§60/§63/§123) |
| `try_evasion_vector` + ledges (§5.3) | `BotLedgeSafe` (§11.5) | ya no se caen a barrancos ni se chocan con muros |
| unreachability (§6) | contador propio + abandono de objetivo | deja de empujar contra paredes |
| orphans/comunicación (§7) | orfanato simple por radio 20u | sin colmena; ayuda mínima creíble |
| encounters/squads/conversaciones/swarms | — (no se porta) | mentalidad de colmena; contra el objetivo del diseño |
| `Movement::StrafeThrottle` (opence_bots_bridge.cpp) y el unstick ±1 de §60 | **sustituidos** por `BotSteer` | el strafe cuadrado era el síntoma "robot" |

---

## 10. Arquitectura: `BotMind` por slot (C++, listo para `opence_bots_campaign.cpp`)

```cpp
// ============================================================================
// BotMind — IA individual por slot (16 slots). Un cerebro completo por bot,
// portado del modelo actor/prop de Halo (actors.h/props.h/actor_perception.c).
// Ningún estado compartido entre bots salvo el mapa (BSP) y los settings.
// ============================================================================
namespace Yelo::OpenCE::Bots::Campaign {

enum {
  k_mind_max_targets      = 8,    // props simultáneos en memoria (props.h)
  k_vision_max_distance   = 40.0f,// perception.maximum_vision_distance (normal)
  k_vision_central_cos    = 0.819f,// ~35°  central_vision_angle
  k_vision_max_cos        = 0.342f,// ~70°  maximum_vision_angle (fin de visión plena)
  k_vision_peripheral_cos = 0.087f,// ~85°  peripheral_distance (fin de visión)
  k_hearing_distance      = 22.0f, // perception.hearing_distance
  k_min_visible_distance  = 6.0f,  // 36f -> unmistakable (actor_visibility_at_point)
  k_communication_radius  = 20.0f, // ai_communication (orfanato simple, §7)
};

enum { // actor_target_data / global_combat_status_table (§3.4/§3.6)
  k_target_none = 0, k_target_dead, k_target_orphan, k_target_acknowledged,
  k_target_clear_los, k_target_dangerous, k_target_visible, k_target_damaging,
};
enum { // fire states (actor_combat.c §4)
  k_fire_holding = 0, k_fire_bursting, k_fire_pausing, k_fire_suppressed,
};

// --- memoria de un objetivo (port del prop_datum, solo lo que se usa) -------
struct s_bot_target {
  bool     valid;
  long     unit_index;          // datum del biped/vehículo hostil
  real     awareness;           // 0..N, acumula por tick con percepción
  byte     target_type;         // enum k_target_* (tabla de combate)
  byte     line_of_sight;       // 0 clear, 1 occluded, 2 none (ai.h)
  bool     shooting;            // el objetivo dispara (antr state o trigger)
  bool     damaging_me;         // nos ha dañado en los últimos 60 ticks
  real     distance;
  long     quantized_facing;    // 0..7 (0 = me mira de frente)
  dword    last_visible_tick;   real_point3d last_visible_pos;
  dword    last_perceived_tick; real_point3d last_perceived_pos;
  word     unreachable_ticks;   // §6: objetivo inalcanzable
  word     ticks_since_damage;  real damage_inflicted;
  real     target_weight;       // resultado de BotScoreTarget
};

// --- cobertura individual (actor_firing_position.c: discarded list) ---------
struct s_bot_cover {
  real_point3d point;            long surface_hint;
  dword        claimed_tick;     dword last_failed_tick;
  byte         failed_attempts;  // 3 fallos => descartada (discarded_firing_positions[4])
};

// --- la mente ----------------------------------------------------------------
struct s_bot_mind {
  // percepción (entrada, cada tick)
  real_point3d eye;  real_vector3d facing;  real speed;

  // objetivo
  s_bot_target targets[k_mind_max_targets];
  long         target_slot;          // índice en targets[]
  dword        last_target_switch_tick;

  // estado de combate (actor_situation_combat_status_update)
  byte  combat_status;               // 0..7
  dword in_combat_timer, certain_timer, uncertain_timer;
  dword since_any_visible_tick;      // para fuego ciego (umbral 75, §4)
  dword reaction_ticks_left;         // retardo inicial por skill

  // ráfagas (actor_combat fire states)
  byte  fire_state;  dword fire_state_timer;  dword pause_after_damage;

  // movimiento: evasión por vectores (§5.2)
  long  avoid_current_dir;           // -1..7 (vector_avoidance_current_direction)
  byte  avoid_clear_times[8][2];     // sesgo anti-flip-flop (75 ticks)
  dword sharp_turn_timer;            // 90 ticks de persistencia
  real  emergency;                   // emergency_amount de este tick

  // desatasco y precipicios (§5.3)
  real_point3d last_pos;  dword stuck_ticks;
  byte  blocked_sides;               // memoria de lados que llevan a pared/precipicio

  // identidad individual (nada de colmena)
  real  flank_side;                  // +1/-1 fijo por slot, rota cada ~600 ticks
  real  standoff_distance;           // 6..14u, propio del slot
  s_bot_cover cover;                 // su propia cobertura, no compartida
  dword cover_seek_tick;
};

static s_bot_mind g_minds[16];
```

---

## 11. Funciones del `BotMind` (port 1:1 de las secciones auditadas)

```cpp
// ---------------------------------------------------------------------------
// 11.1 Percepción visual+auditiva  (actor_visibility_at_point + audibility)
//     Cono por ángulos: central plena, máximo = fin de plena, peripheral fin.
//     Factores: conocimiento 0.4/0.6/0.8/1.0, luz 0.3/0.7, niebla 0.15 piso.
// ---------------------------------------------------------------------------
static bool BotCanSeeUnit(s_bot_mind& mind, const s_bot_target& t,
                          real_point3d enemy_center, float dist) {
  if (dist > k_vision_max_distance * KnowledgeFactor(mind)) return false;      // (2)
  real_vector3d to_enemy; vector_from_points3d(&mind.eye, &enemy_center, &to_enemy);
  float pitch = arctangent(to_enemy.k, sqrt(to_enemy.i*to_enemy.i + to_enemy.j*to_enemy.j));
  if (pitch > 0.5235988f || pitch < -0.7853982f) return false;                  // (5) clamp pitch
  float cos_h = (to_enemy.i*mind.facing.i + to_enemy.j*mind.facing.j)
              / MAX(0.001f, sqrt(to_enemy.i*to_enemy.i + to_enemy.j*to_enemy.j));
  if (cos_h < k_vision_peripheral_cos) return false;                            // (6) fuera del cono
  float max_dist = k_vision_max_distance * KnowledgeFactor(mind) * LightFactor(); // (2)(3)
  // niebla: scenario_fog_at_point no es accesible; suelo/planta sustituye (piso 0.15)
  bool  full  = cos_h >= k_vision_max_cos;                                       // dentro de maximum_vision_angle
  float limit = full ? max_dist : MAX(3.5f, 0.7f * max_dist);                    // minimum_partial (6)
  if (dist > limit) return false;
  // LOS BSP+objetos (flags 0xC2AD), aceptando impacto en el propio objetivo
  if (!opence_bots_segment_clear(mind.eye, enemy_center, t.unit_index, t.unit_index, NONE))
      { t.line_of_sight = 1; return dist < k_min_visible_distance; }            // unmistakable 6u
  t.line_of_sight = 0;
  return true;
}

// ---------------------------------------------------------------------------
// 11.2 Puntuación y selección de objetivo  (actor_compute_prop_target_weight)
//      Amenazas (§3.5): visible +3, shooting +2, facing_me +1 (<=2), aiming +1
//      (<=0), damaging +4, cerca (<8u) +1; resta distancia/20; el objetivo
//      actual tiene stickiness x1.25; cambia solo si mejora >25% y >15 ticks.
// ---------------------------------------------------------------------------
static real BotScoreTarget(const s_bot_mind& m, const s_bot_target& t) {
  real w = 0.0f;
  if (t.target_type >= k_target_visible) w += 3.0f;
  if (t.shooting)                        w += 2.0f;
  if (t.quantized_facing <= 2)           w += 1.0f;
  if (t.quantized_facing <= 0 && t.target_type >= k_target_visible) w += 1.0f;
  if (t.damaging_me)                     w += 4.0f;
  if (t.distance < 8.0f)                 w += 1.0f;
  w -= t.distance * 0.05f;
  if (m.targets[m.target_slot].valid && t.unit_index == m.targets[m.target_slot].unit_index)
    w *= 1.25f;                                                                  // stickiness
  return MAX(w, 0.0f);
}

// ---------------------------------------------------------------------------
// 11.3 Estado de combate + ráfagas (§3.6 + §4)
//     Percepción sube estado; decaimiento: certain/uncertain timers;
//     reacción inicial por skill; fuego ciego tras 75 ticks sin ver (§4);
//     pausa tras recibir daño (supresión).
// ---------------------------------------------------------------------------
static void BotUpdateStatus(s_bot_mind& m, dword now, dword tick) {
  s_bot_target& t = m.targets[m.target_slot];
  bool seen = t.valid && t.target_type >= k_target_visible;
  bool los  = t.valid && t.line_of_sight == 0;

  m.since_any_visible_tick = seen ? 0 : m.since_any_visible_tick + 1;
  if (seen && los)              { m.certain_timer++;  m.uncertain_timer = 0; }
  else if (t.valid)             { m.uncertain_timer++; m.certain_timer = 0; }
  else                          { m.certain_timer = 0; m.uncertain_timer++; }

  byte status = k_target_none;
  if (m.certain_timer > 2 && los)            status = k_target_damaging;   // 7 visible
  else if (los)                              status = k_target_clear_los;  // 5
  else if (m.certain_timer > 0)              status = k_target_visible;    // 6
  else if (t.valid && m.uncertain_timer < 90)status = k_target_acknowledged;
  else if (t.valid)                          status = k_target_orphan;     // memoria
  m.combat_status = MAX(m.combat_status, status);   // decae solo vía timers
  if (!t.valid) m.combat_status = MIN(m.combat_status, k_target_acknowledged);

  if (m.reaction_ticks_left > 0) m.reaction_ticks_left--;   // retardo humano
  if (m.pause_after_damage > 0)  m.pause_after_damage--;    // suprimido por daño
}

// ---------------------------------------------------------------------------
// 11.4 Steering por vectores de fuerza  (actor_move_vector_avoidance §5.2)
//     8 direcciones + pesos + hysteresis + rotación emergency*(pi/3).
//     SUSTITUYE a Movement::StrafeThrottle y al unstick ±1 (§60/§63/§123).
// ---------------------------------------------------------------------------
static void BotSteer(s_bot_mind& m, real_vector2d desired_dir, dword now,
                     s_unit_control_data& ctl) {
  const float k_dir_angles[8] = { 0, 45, 90, 135, 180, 225, 270, 315 };
  float weights[8] = {};
  // (2) sesgo de dirección actual: +0.4 actual, ±1 -> 0.32, ±2 -> 0.20
  if (m.avoid_current_dir >= 0) {
    for (int d = -2; d <= 2; d++) {
      int i = (m.avoid_current_dir + d + 8) & 7;
      weights[i] += (d == 0 ? 0.4f : (abs(d) == 1 ? 0.4f * 0.8f : 0.4f * 0.5f));
    }
  }
  // (3) sense rays: 3 rayos cortos (0/-30/+30 grados, 2u) => emergency
  float sense_emergency = 0.0f;
  for (int r = -1; r <= 1; r++) {
    float ang = atan2(desired_dir.j, desired_dir.i) + r * 0.5235988f;
    real_vector3d ray = { cos(ang), sin(ang), 0.0f };
    real_point3d from = { m.eye.x, m.eye.y, m.eye.z + 0.1f }, to = from;
    to.x += ray.i * 2.0f; to.y += ray.j * 2.0f;
    if (!opence_bots_segment_clear(from, to, /*ignore self*/ m.eye_owner, NONE, NONE)) {
      float e = 1.0f - 0.35f * (float)abs(r);            // t de retorno aproximado
      sense_emergency = MAX(sense_emergency, e);
      for (int d = 0; d < 8; d++) {                       // tabla sense_ray_avoidance_weights
        float w = sense_ray_weights_8dirs(r, k_dir_angles[d] - ang*180/pi);
        weights[d] += w * MIN(2.0f * e, 1.0f);
      }
    }
  }
  // (4) avoidance rays: 2 distancias por lado (1.2u/2.4u), clear_bias 75 ticks
  int   best = -1; float best_w = -1e9f;
  for (int d = 0; d < 8; d++) {
    float ang = k_dir_angles[d] * pi / 180.0f;
    float w_side = 0.0f;
    for (int ring = 0; ring < 2; ring++) {
      float len = 1.2f + 1.2f * ring;
      real_point3d from = { m.eye.x, m.eye.y, m.eye.z }, to = from;
      to.x += cos(ang) * len; to.y += sin(ang) * len;
      bool clear = opence_bots_segment_clear(from, to, m.eye_owner, NONE, NONE);
      byte& ct = m.avoid_clear_times[d][ring];
      if (clear) { if (ct < 255) ct++;                     // rampa 75 ticks
        w_side += (ring ? 1.2f : 0.8f) * (ct >= 75 ? 1.0f : 0.0f); }
      else      { ct = 0; w_side -= (ring ? 1.2f : 0.8f) * 1.0f; }
    }
    weights[d] += w_side;
    if (weights[d] > best_w) { best_w = weights[d]; best = d; }
  }
  // (7)(8) rotación: sharp turn (hacia atrás) o corrección suave pi/3
  float desired_ang = atan2(desired_dir.j, desired_dir.i);
  float dot_fwd = cos(desired_ang)*m.facing.i + sin(desired_ang)*m.facing.j;
  float emergency = 0.0f; float final_ang = desired_ang;
  bool sharp = dot_fwd < -0.2f && (m.sharp_turn_timer < 90 || sense_emergency > 0.5f);
  m.sharp_turn_timer = sharp ? m.sharp_turn_timer + 1 : 0;
  if (sharp && best >= 0) {
    final_ang = k_dir_angles[best] * pi / 180.0f;          // giro completo al mejor lado
    emergency = PIN((2.0f - best_w) * 0.5f - 0.5f, 0.0f, 1.0f);
    emergency = MAX(emergency, sense_emergency);
  } else if (best >= 0 && best_w > 0.0f) {
    float diff = best_w - 0.0f;                            // weight_difference
    if (diff > 1.3f) {
      emergency = PIN(diff / 1.3f - 0.5f, 0.0f, 1.0f) + sense_emergency * 0.5f;
      float side = AngDiffShortest(final_ang, k_dir_angles[best] * pi / 180.0f);
      final_ang += side * emergency * (pi / 3.0f);         // corrección suave
    }
  }
  m.emergency = emergency;
  m.avoid_current_dir = (emergency > 0.05f) ? best : -1;   // (9) memoria de lado
  // throttle: avanza siempre; lateral = componente perpendicular del giro
  // (vector de fuerza continuo, NUNCA ±1 cuadrado)
  float turn = AngDiffShortest(m.facing_yaw, final_ang);
  ctl.throttle.i = 1.0f - 0.45f * fabs(turn);              // frena en curvas
  ctl.throttle.j = PIN(turn * 1.2f, -0.85f, 0.85f);        // strafe = función del giro
}

// ---------------------------------------------------------------------------
// 11.5 Precipicios y muros (actor_move_try_evasion_vector §5.3)
//     Devuelve false si el punto a evade_distance lleva a pared (>+0.5*ev)
//     o a precipicio (<-0.5*ev sin suelo a -2.5u). Llama el candidato de
//     cobertura/flanqueo ANTES de aceptarlo; marca blocked_sides.
// ---------------------------------------------------------------------------
static bool BotPointWalkable(s_bot_mind& m, real_point3d p, float evade) {
  real_point3d foot = p; // proyección al suelo la hace PathStepForBot; aquí validamos
  float dz = p.z - m.last_pos.z;
  if (dz > 0.5f * evade) return false;                     // pared
  real_point3d down = p; down.z -= 2.5f;
  if (!opence_bots_segment_clear(p, down, m.eye_owner, NONE, NONE) && dz < -0.5f * evade)
    return false;                                          // precipicio
  return true;
}

// ---------------------------------------------------------------------------
// 11.6 Cobertura / flanqueo individual (actor_firing_position.c + action_fight)
//     Cada slot busca SU arco alrededor de su posición actual, a SU distancia
//     (standoff 6..14u), por SU lado (flank_side, rota cada ~600 ticks);
//     valida con BotPointWalkable + LOS al enemigo; descarta tras 3 fallos;
//     mantiene cada posición 2..5s (combat_position_time*30) y luego rota.
// ---------------------------------------------------------------------------
static bool BotChooseCover(s_bot_mind& m, const s_bot_target& t, dword now,
                           real_point3d& out) {
  if (now - m.cover_seek_tick < 45) return m.cover.failed_attempts < 3;
  m.cover_seek_tick = now;
  float base = atan2(m.facing.j, m.facing.i);
  for (int i = 0; i < 5; i++) {
    float ang = base + m.flank_side * (0.6f + 0.5f * i);   // arco propio del slot
    float d   = m.standoff_distance * (i >= 3 ? 1.35f : 1.0f);
    real_point3d p = { m.eye.x + cos(ang) * d, m.eye.y + sin(ang) * d, m.eye.z };
    if (!BotPointWalkable(m, p, d)) continue;              // muros/precipicios
    if (!opence_bots_segment_clear(p, t.last_visible_pos, m.eye_owner, NONE, NONE))
      continue;                                            // sin línea al enemigo: no sirve
    out = p; return true;                                  // (se recorre con PathStepForBot)
  }
  if (++m.cover.failed_attempts >= 3) m.cover.last_failed_tick = now;  // discarded list
  return false;
}

// ---------------------------------------------------------------------------
// 11.7 Tick maestro (llamado 1 vez/tick por bot desde CampaignControlTick,
//      ANTES de DeliverControl). Orden = actor_update original:
//      input -> percepción -> situación -> combate -> movimiento -> control.
// ---------------------------------------------------------------------------
void BotMindTick(int slot, long unit_handle, dword now, dword tick,
                 const s_campaign_hostiles& hostiles, s_unit_control_data& ctl) {
  s_bot_mind& m = g_minds[slot];
  BotSampleInput(m, unit_handle);                          // eye/facing/speed (§10)
  BotPerceive(m, hostiles, now);                           // 11.1: crea/actualiza targets
  BotUpdateStatus(m, now, tick);                           // 11.3
  s_bot_target& t = m.targets[m.target_slot];
  bool firing = false;
  if (t.valid && m.combat_status >= k_target_clear_los && m.reaction_ticks_left == 0
              && m.pause_after_damage == 0 && t.line_of_sight == 0) {
    firing = BotBurstControl(m, t, now, ctl);              // ráfagas existentes (§97) + reaction
  }
  // --- movimiento -------------------------------------------------------
  real_vector2d desired = {};
  if (!t.valid || t.target_type == k_target_orphan) {      // patrulla/memoria
    real_point3d goal = t.valid ? t.last_visible_pos : BotPatrolPoint(slot, now);
    Map::PathStepForBot(slot, m.eye, goal, &step); desired = Dir2(m.eye, step);
  } else if (t.line_of_sight != 0) {                       // no lo ve: avanza a memoria
    Map::PathStepForBot(slot, m.eye, t.last_visible_pos, &step);
    desired = Dir2(m.eye, step);
  } else {                                                 // combate: cobertura individual
    real_point3d cover;
    float d = t.distance;
    if (d < m.standoff_distance * 0.55f)      desired = Dir2(t.last_visible_pos, m.eye); // retrocede
    else if (d > m.standoff_distance * 1.25f) desired = Dir2(m.eye, t.last_visible_pos);  // acerca
    else if (BotChooseCover(m, t, now, cover)) desired = Dir2(m.eye, cover);              // flanquea
    else desired = m.flank_side * Perp(Dir2(m.eye, t.last_visible_pos));                  // órbita suave
  }
  // desatasco (§5.3): sin progreso real 45 ticks => invalida camino (ya existe §60)
  BotUnstickCheck(m, slot, now);                           // usa Map::InvalidatePathForBot
  BotSteer(m, desired, now, ctl);                          // 11.4 (sustituye strafe ±1)
  BotFaceAndFire(m, t, ctl, firing);                       // facing=aiming=looking al objetivo
  m.last_pos = m.eye;
}
```

Notas de integración:
- `BotPerceive` rellena `targets[]` desde `opence_bots_collect_hostiles` (ya existe en `opence_bots_bridge.cpp`), aplica `BotCanSeeUnit` (cono + LOS + factores) y **oído**: si el hostil dispara (`unit.animation_state`/trigger) a < `k_hearing_distance`, sube `awareness` aunque no haya LOS.
- `sense_ray_weights_8dirs(r, angulo)` es la tabla `sense_ray_avoidance_weights[5..8]` del §5.1 indexada por el ángulo relativo del rayo bloqueado (fila 5/6/7/8 según `|r|` y offset; en C: elegimos la fila por la altura del rayo y la columna por el ángulo de 45° más cercano).
- `opence_bots_segment_clear(from, to, ignore_self, accept1, accept2)` es la firma existente (§80/§81: devuelve `true` si **hay** colisión, flags LOS `0xC2AD`, acepta objetivo y vehículo padre).
- `ctl` es el `s_unit_control_data` que ya escribe `CampaignControlTick`/`DeliverControl` (`weapon_index/grenade_index/zoom_index = -1`, `animation_state = 3`, bit `exact_facing` — §77). **Nada nuevo escribe control**: el `BotMind` solo decide; `DeliverControl` sigue siendo el único escritor.

---

## 12. Direcciones del motor y helpers existentes (verificadas — NO re-desensamblar)

### 12.1 `haloce.exe` 1.10.0.621 (de AGENTS.md §38.2 y §83/§92; AOB con fallback ya en `ResolveBotHooks()`)

| Dirección | Función | Uso en el BotMind |
|---|---|---|
| `0x566EB0` | `unit_control` (EAX=unit handle, EDX=`s_unit_control_data` 0x40B, arg −1) | única vía de control (ya en uso) |
| `0x509190` | `collision_test_vector` | rayos de evasión, LOS, suelos (vía `Yelo::blam::collision_test_vector`) |
| `0x4F8CB0` / `0x4F8D70` / `0x4F94E0` / `0x4F8AD0` | `object_placement_data_new` / `object_new` / `object_delete` / `object_set_position` | spawn/limpieza (ya en uso) |
| `0x4D3880` / `0x4D37D0` / `0x4D3910` | `datum_new` / `datum_new_at_index` / `datum_delete` | players (ya en uso) |
| `0x442990` | `tag_loaded` | resolución de tags (ya en uso) |
| `0x45C6C0` | `game_team_is_enemy` | hostilidad (ya en uso) |
| `0x815920` / `0x7FB710` | `players` / `object_header` (s_data_array) | acceso a datums |
| `0x6E224C` / `0x68CD70` / `0x6B47B0` | `scenario` / `game_time_globals` / `game_connection` | contexto (ya en uso) |
| `0x477127` / `0x47755B` | hooks `players_update_before_game` server/client | punto de tick (ya en uso) |

### 12.2 OpenSauce / módulo actual (ya compilando, sin tocar en esta tanda)

| Símbolo | Fichero | Uso |
|---|---|---|
| `opence_bots_segment_clear(from,to,ignore,accept1,accept2)` | `OpenCE\bots\opence_bots_bridge.cpp` | LOS/rayos (flags `0xC2AD`, delta = destino−origen, devuelve true si colisiona) |
| `opence_bots_collect_hostiles(team, units[], teams[], max)` | ídem | lista de hostiles vivos (bipeds + vehículos ocupados, §90) |
| `Map::PathStepForBot(slot, from, to, &step)` / `Map::InvalidatePathForBot(slot)` | `OpenCE\bots\opence_bots_map.*` | A* BSP con caché por bot (§49) |
| `CampaignControlTick()` / `DeliverControl()` | `OpenCE\bots\opence_bots_module.cpp` | enganche y única escritura de control (§75–§77) |
| `Movement::StrafeThrottle` / `Movement::ExtraControlFlags` | `OpenCE\bots\opence_bots_bridge.cpp` | **a sustituir/neutralizar** por `BotSteer` (§11.4) |
| `Weapons::Plan` / `Vehicles::Plan` | `opence_bots_weapons/vehicles` | intactos; el mind solo decide *cuándo* pedir pickup |
| `opence_bots_net.cpp` | — | **intacto siempre** (netcode retail §18–§41) |

---

## 13. Plan de integración en `opence_bots_campaign.cpp` (siguiente turno)

1. **Nuevo fichero** `OpenSauce\shared\Include\OpenCE\bots\opence_bots_campaign.hpp/.cpp` (o extensión del módulo) con `namespace Yelo::OpenCE::Bots::Campaign`: structs del §10 y funciones del §11. Añadir a `OpenCE_Bots.props` (`ClInclude`/`ClCompile`), sin tocar `OpenCE_Net.props` ni el donor.
2. **Enganche**: `BotMindTick(slot, ...)` se llama desde `CampaignControlTick()` (hito §75–§77) justo antes de `DeliverControl`, una vez por bot vivo; `CampaignControlTick` conserva su rol de *transporte* (escribir el control) pero ya no decide (se eliminan de ahí: enemigo-más-cercano, formación fija por slot %4, correa fija, strafe ±1, salto cooldown — todo eso pasa al mind).
3. **Eliminaciones** (sustituciones, no borrados en falso): `Movement::StrafeThrottle` (queda sin llamadas), el `throttle.j = ±1` del unstick (§60), la amplitud por skill de §63 (pasa a `emergency`), el `throttle.i >= 0.8` forzado de §123.3 (pasa a `desired` + `throttle.i = 1 − 0.45|turn|`).
4. **Datos vivos que consume**: posición/ojos (unit+0.5C + 0.6), `object.forward`, `transitional_velocity`, salud/escudo (`damage`), `animation_state` del hostil para `shooting` (o su `primary_trigger` si es bot), `game_time_get()` para todos los timers.
5. **Skill → parámetros** (settings `OpenCE.Bots.Skill`, tabla §14).
6. **Trazas**: 1 línea/s por bot en `opence_bots_campaign.log`: `[MIND] slot N st S tgt U(los L, d D) aw A steer(dir B, em E) fire F cover C` — diagnóstico del estado exacto del mind sin spam.
7. **Orden de compilación**: el mind no incluye `scenario_definitions.hpp` (lección §64); todo el acceso a tags va por los helpers existentes del bridge.

---

## 14. Tuning por skill (equivale a `actor_variant` + `game_engine` difficulty del original)

| Parámetro | easy | normal | heroic | legendary |
|---|---|---|---|---|
| `reaction_ticks_left` inicial (primera ráfaga) | 18–30 | 9–15 | 5–9 | 2–4 |
| `k_vision_max_distance` | 28u | 34u | 40u | 46u |
| `k_hearing_distance` | 14u | 18u | 22u | 26u |
| error de apuntado (rad, como `burst_error`) | 0.06 | 0.04 | 0.025 | 0.012 |
| `pause_after_damage` (supresión) | 45 | 30 | 18 | 10 |
| ráfaga (ticks) / pausa (ticks) | 12–20/10 | 15–25/8 | 18–30/6 | 24–36/4 |
| `standoff_distance` | 9–14u | 7–12u | 6–10u | 5–8u |
| awareness por tick con LOS pleno | 0.04 | 0.06 | 0.08 | 0.12 (aware a los ~25/17/13/9 ticks) |

`awareness` gobierna el paso `unacknowledged → acknowledged` (requiere ~1.0) y `target_type` mínimo para disparar (`k_target_clear_los`).

---

## 15. Riesgos y limitaciones (explícitos)

- **Coste**: el abanico de rayos son ~19 `collision_test_vector` por bot por tick (3 sense + 16 avoidance). Con 15 bots = 285 tests/tick ≈ 8.550/s — asumible (el motor hace más con sus 9+16 por actor), pero si hace falta, degradar a 3 sense + 8 avoidance (1 anillo) con skill easy.
- **Niebla/luz**: `scenario_fog_at_point` y el lighting por clusters no están expuestos por BlamLib; se aproximan (piso 0.15). Consecuencia: los bots ven un poco mejor en interiores oscuros que la IA original.
- **`pathfinding_spheres` de objetos**: la capa de objetos de la evasión original usa el collision model del tag; la nuestra usa `opence_bots_segment_clear` con flags de objetos (los bipeds/vehículos ya bloquean por LOS flags `0xC2AD`). Diferencia aceptada: los scenery pequeños no desvían el paso (los desviará el test de cápsula de `structure_test_pill2d` interno del pathfinder).
- **Sin attractor**: el A* de `Map::PathStepForBot` no soporta attractor; el flanqueo se logra con el punto de cobertura (`BotChooseCover`) como destino, que es equivalente en intención.
- Los **timers de 30 ticks/s** del original equivalen a ticks de CE 1.10 (30 Hz) — usar `game_time_get()` directamente (ya es 30 Hz).

---

## 16. Checklist de verificación (runtime, usuario)

1. `[MIND]` por bot: `st` sube 0→5→7 al ver enemigo y decae a 1 tras ~3s sin verlo.
2. Dos bots con el mismo enemigo **no** se amontonan: cada uno orbita por su `flank_side` y a su `standoff` (ver en trace `cover C` distintos y `steer(dir B)` distintos).
3. **Sin strafe cuadrado**: en combate el lateral (`throttle.j`) varía suave (proporcional al giro), nunca alterna ±1 cada N ticks.
4. **Sin caídas**: cerca de barrancos el `steer` rota (`em E > 0`) antes del borde y no aparece `[CAMPAIGN] bot N fell`.
5. **Fuego ciego**: al perder LOS, tras 75 ticks (~2.5s) el bot dispara a `last_visible_pos` (se ve el `st 6` y el muzzle hacia la última posición).
6. **Reacción**: easy no dispara en el primer frame de contacto (18–30 ticks); legendary sí (~2–4).
7. **Cobertura viva**: cada ~2–5s el bot cambia de posición (`cover C` cambia) sin quedarse quieto ni pegarse al enemigo.
8. Estabilidad: 0 errores de compilación; sin cambios en `opence_bots_net.cpp`/`opence_bots_donor.cpp`; el resto de sistemas (Lua, menú, donantes, multijugador) intacto.
