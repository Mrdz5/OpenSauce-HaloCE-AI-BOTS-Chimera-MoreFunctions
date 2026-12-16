-- auto_nav_forge.lua -- motor universal de navegacion/cobertura (BSP + obstaculos)
-- Siempre cargado: el C++ lo habilita al descubrirlo y lo llama cada tick con
-- opence_nav_engine_tick(tick) desde los hooks servidor/cliente, con MapReady()
-- y WorldReady() ya verificados. NO define on_* globales (dueno: 0_forge_guard_master).
-- Publica _G.OpenCE_NavGraph para bots y los 4 scripts de bots\native_scripts\.
--
-- API usada:
--   opence.raycast_solid(x1,y1,z1,x2,y2,z2) -> hit,hx,hy,hz,nx,ny,nz,dist
--   opence.get_map_name() / opence.get_entities() / opence.get_collisions()
--   opence.set_bot_nav_goal(slot,x,y,z,mode) / opence.clear_bot_nav_goal(slot)
--   opence.forge_list() / forge_spawn(path,x,y,z,yaw,pitch,roll) / forge_clear()
--   opence.get_nav_version()
--   opence.firing_positions(x,y,z,radio) -> {{x,y,z,group,cluster},...}
--   opence.scenery_exclusions(radio) -> {{x,y,z,radius},...}

local info = debug.getinfo(1, "S")
local source = info and info.source or ""
local script_dir = source:match("^@(.*)\\scripts\\[^\\]+$") or "C:\\HALOCE\\bots\\scripts"
local bots_dir = script_dir:match("^(.*)\\scripts$") or "C:\\HALOCE\\bots"
local NAV_DIR = bots_dir .. "\\nav_cache"
local FORGE_DIR = bots_dir .. "\\forge_maps"

os.execute('mkdir "' .. NAV_DIR .. '" 2>nul')
os.execute('mkdir "' .. FORGE_DIR .. '" 2>nul')

local MAP_KEY = ""
local nodes = {}          -- [id] = {x,y,z,weight,triggers_near}
local edges = {}          -- [id] = { [id2] = cost }  (math.huge = arista bloqueada)
local next_id = 1
local last_nav_version = -1
local path_cache = {}     -- [slot] = {path, expires}
local dirty = false

local SAMPLE_EVERY = 10
local NODE_SPACING = 2.5
local EDGE_RANGE = 4.5
local WAIST = 0.60
local GROUND_DROP = 2.5
local GROUND_NORMAL = 0.55
local recent_death = {}
local steer_next_tick = {}
local MAX_NODES = 350              -- tope de nodos por mapa (60 FPS)
local first_hit_logged = false
local nav_first_node_logged = false

local function log(msg) if bots and bots.log then bots.log("[auto_nav] " .. tostring(msg)) end end

local function map_file(folder, ext)
    local key = MAP_KEY:lower():gsub("[\\/:%s]+", "_")
    if key == "" then key = "unknown" end
    return folder .. "\\" .. key .. ext
end

local function dist2(ax, ay, az, bx, by, bz)
    local dx, dy, dz = ax - bx, ay - by, az - bz
    return math.sqrt(dx * dx + dy * dy + dz * dz)
end

local function nearest_node(x, y, z, max_dist)
    local best, best_d = nil, max_dist or 1e9
    for id, n in pairs(nodes) do
        local d = dist2(x, y, z, n.x, n.y, n.z)
        if d < best_d then best, best_d = id, d end
    end
    return best, best_d
end

local function clear_los(ax, ay, az, bx, by, bz)
    local hit = opence.raycast_solid(ax, ay, az, bx, by, bz)
    return not hit
end

-- Cobertura/despeje: 8 trazos horizontales cortos con la mascara solida 0x3
-- del puente (estructura + objetos, incluido .scenery con colision). Un nodo
-- pegado a un muro o a un objeto tiene pocos rayos libres y se descarta.
local COVER_RADIUS = 2.2
local COVER_DIRS = {
    { 1.0, 0.0 }, { -1.0, 0.0 }, { 0.0, 1.0 }, { 0.0, -1.0 },
    { 0.707, 0.707 }, { 0.707, -0.707 }, { -0.707, 0.707 }, { -0.707, -0.707 },
}
local MIN_CLEAR_RAYS = 3

local function clearance_at(x, y, z)
    local eye, free, nearest = z + 0.55, 0, math.huge
    for _, d in ipairs(COVER_DIRS) do
        local hit, hx, hy, hz, nx, ny, nz, dist = opence.raycast_solid(
            x, y, eye, x + d[1] * COVER_RADIUS, y + d[2] * COVER_RADIUS, eye)
        if not hit then
            free = free + 1
        elseif dist and dist < nearest then
            nearest = dist
        end
    end
    return free, nearest
end

local function coverage_score(x, y, z)
    local free, nearest = clearance_at(x, y, z)
    local neighbours = 0
    for _, n in pairs(nodes) do
        if dist2(x, y, z, n.x, n.y, n.z) <= EDGE_RANGE then neighbours = neighbours + 1 end
    end
    local open = free / #COVER_DIRS
    local link = math.min(neighbours, 4) / 4
    return open * 0.75 + link * 0.25, free, nearest
end

local function edge_crosses_scenery(x1, y1, z1, x2, y2, z2)
    local exclusions = opence.scenery_exclusions(0.8)
    if not exclusions then return false end
    for _, ex in ipairs(exclusions) do
        -- quick rejection: check if both endpoints are outside the sphere's influence
        local dx1 = x1 - ex.x; local dy1 = y1 - ex.y; local dz1 = z1 - ex.z
        local dx2 = x2 - ex.x; local dy2 = y2 - ex.y; local dz2 = z2 - ex.z
        local d1_sq = dx1*dx1 + dy1*dy1 + dz1*dz1
        local d2_sq = dx2*dx2 + dy2*dy2 + dz2*dz2
        local r_ext = ex.radius + EDGE_RANGE
        if d1_sq < r_ext*r_ext or d2_sq < r_ext*r_ext then
            -- segment may cross sphere: check distance from center to segment
            local lx = x2 - x1; local ly = y2 - y1; local lz = z2 - z1
            local seg_len_sq = lx*lx + ly*ly + lz*lz
            if seg_len_sq > 0 then
                local t = ((ex.x - x1)*lx + (ex.y - y1)*ly + (ex.z - z1)*lz) / seg_len_sq
                t = math.max(0, math.min(1, t))
                local cx = x1 + t*lx; local cy = y1 + t*ly; local cz = z1 + t*lz
                local dist_sq = (cx - ex.x)^2 + (cy - ex.y)^2 + (cz - ex.z)^2
                if dist_sq < (ex.radius + 0.5)^2 then return true end
            end
        end
    end
    return false
end

local function add_node(x, y, z)
    local id, d = nearest_node(x, y, z, NODE_SPACING)
    if id and d < NODE_SPACING then
        nodes[id].weight = (nodes[id].weight or 0) + 1
        dirty = true
        return id
    end
    -- 159F: tope de ~350 nodos por mapa; si se supera, se poda el de menor
    -- peso (nunca el que se acaba de crear) para mantener 60 FPS
    do
        local count = 0
        for _ in pairs(nodes) do count = count + 1 end
        if count >= MAX_NODES then
            local victim, victim_weight = nil, math.huge
            for vid, vn in pairs(nodes) do
                local w = vn.weight or 0
                if w < victim_weight then victim, victim_weight = vid, w end
            end
            if victim then
                nodes[victim] = nil
                edges[victim] = nil
                for _, adj in pairs(edges) do adj[victim] = nil end
                dirty = true
            end
        end
    end
    id = next_id
    next_id = next_id + 1
    nodes[id] = { x = x, y = y, z = z, weight = 1, triggers_near = 0, clearance = 8, coverage = 1 }
    edges[id] = {}
    for other, n in pairs(nodes) do
        if other ~= id then
            local dd = dist2(x, y, z, n.x, n.y, n.z)
            if dd <= EDGE_RANGE and
               clear_los(x, y, z + WAIST, n.x, n.y, n.z + WAIST) and
               not edge_crosses_scenery(x, y, z, n.x, n.y, n.z) then
                edges[id][other] = dd
                edges[other][id] = dd
            end
        end
    end
    dirty = true
    return id
end

-- Un bot chocó con geometría: penaliza las aristas del nodo más cercano que
-- apuntan hacia el punto de colisión (para que el A* las evite).
-- §159E: un nodo solo entra si es alcanzable desde el grafo caminable
-- (<=12 u en horizontal y |dz| <= 3.0 respecto a un nodo existente). El
-- primer nodo del mapa siembra el grafo.
local function connected_to_graph(x, y, z)
    local any = false
    for _ in pairs(nodes) do any = true break end
    if not any then return true end
    for _, n in pairs(nodes) do
        local dx, dy, dz = x - n.x, y - n.y, z - n.z
        if (dx * dx + dy * dy) <= (12.0 * 12.0) and math.abs(dz) <= 3.0 then
            return true
        end
    end
    return false
end

-- §159E: nada de nodos cayendo al abismo, recien muertos o desconectados
local function try_seed_node(x, y, z, vz, tick, handle)
    if vz and vz < -1.2 then return nil end
    if z < -15.0 then return nil end
    if handle and recent_death[handle] and (tick - recent_death[handle]) < 60 then
        return nil
    end
    if not connected_to_graph(x, y, z) then return nil end
    -- obstaculos .scenery/muro: descarta el punto si los 8 rayos cortos
    -- encuentran demasiada geometria alrededor o algo pegado al centro
    local free, nearest = clearance_at(x, y, z)
    if free < MIN_CLEAR_RAYS or (nearest ~= math.huge and nearest < 0.45) then
        return nil
    end
    local id = add_node(x, y, z)
    if id and nodes[id] then
        local score = coverage_score(x, y, z)
        nodes[id].clearance = free
        nodes[id].coverage = score
        dirty = true
    end
    return id
end

local function apply_collisions()
    local events = opence.get_collisions()
    for _, e in ipairs(events) do
        local id = nearest_node(e.x, e.y, e.z, 3.0)
        if id then
            for other in pairs(edges[id] or {}) do
                local n = nodes[other]
                if n and dist2(e.x, e.y, e.z, n.x, n.y, n.z) <= 2.2 then
                    edges[id][other] = math.huge
                    edges[other][id] = math.huge
                    dirty = true
                end
            end
        end
    end
end

-- Dijkstra pequeño sobre el grafo vivo; devuelve el siguiente salto.
local function next_hop(from_id, to_id)
    if not from_id or not to_id or from_id == to_id then return nil end
    local dist, prev, seen = {}, {}, {}
    for id in pairs(nodes) do dist[id] = math.huge end
    dist[from_id] = 0
    local guard = 0
    while guard < 512 do
        guard = guard + 1
        local u, best = nil, math.huge
        for id, d in pairs(dist) do
            if not seen[id] and d < best then u, best = id, d end
        end
        if not u or u == to_id then break end
        seen[u] = true
        for v, cost in pairs(edges[u] or {}) do
            if cost < math.huge and best + cost < (dist[v] or math.huge) then
                dist[v] = best + cost
                prev[v] = u
            end
        end
    end
    if not prev[to_id] then return nil end
    local cur = to_id
    while prev[cur] and prev[cur] ~= from_id do cur = prev[cur] end
    return nodes[cur]
end

-- Serializador mínimo (tablas numéricas/anidadas, sin funciones).
local function serialize(v)
    local t = type(v)
    if t == "number" then
        if v == math.huge then return "math.huge" end
        return tostring(v)
    elseif t == "string" then
        return string.format("%q", v)
    elseif t == "boolean" then return v and "true" or "false" end
    if t ~= "table" then return "nil" end
    local parts = {}
    for k, val in pairs(v) do
        local key = type(k) == "number" and ("[" .. tostring(k) .. "]") or
                    ("[" .. string.format("%q", tostring(k)) .. "]")
        parts[#parts + 1] = key .. "=" .. serialize(val)
    end
    return "{" .. table.concat(parts, ",") .. "}"
end

-- §158M: MAP_KEY se resuelve de forma perezosa (on_map_load puede no haber
-- llegado si el script se activa despues de cargar el mapa, o con nombre vacio)
local function ensure_map_key()
    if MAP_KEY == nil or MAP_KEY == "" then
        MAP_KEY = (opence.get_map_name and opence.get_map_name()) or ""
        if MAP_KEY == nil then MAP_KEY = "" end
        if MAP_KEY ~= "" then log("map key: " .. MAP_KEY) end
    end
    return MAP_KEY ~= ""
end

local function count_edges()
    local n = 0
    for _, list in pairs(edges) do n = n + #list end
    return n / 2
end

local function save_nav()
    if not ensure_map_key() then
        log("nav no guardado: el mapa aun no tiene nombre")
        return
    end
    local path = map_file(NAV_DIR, ".lua")
    -- §158Y: fusionar con clave dispersa y nunca sobreescribir un grafo bueno
    do
        local existing = io.open(path, "r")
        if existing then
            existing:close()
            local ok, data = pcall(dofile, path)
            if ok and type(data) == "table" and type(data.nodes) == "table" then
                if next_id <= 1 and #data.nodes > 0 then
                    log("nav no sobreescrito: el archivo ya tiene nodos")
                    return
                end
                for _, n in ipairs(data.nodes) do
                    if not nearest_node(n.x, n.y, n.z, 1.5) then
                        local mid = next_id
                        next_id = next_id + 1
                        nodes[mid] = { x = n.x, y = n.y, z = n.z, weight = 1, triggers_near = 0 }
                        edges[mid] = {}
                        for other, other_node in pairs(nodes) do
                            if other ~= mid then
                                local dd = dist2(n.x, n.y, n.z, other_node.x, other_node.y, other_node.z)
                                if dd <= EDGE_RANGE and
                                   clear_los(n.x, n.y, n.z + WAIST, other_node.x, other_node.y,
                                             other_node.z + WAIST) then
                                    edges[mid][other] = dd
                                    edges[other][mid] = dd
                                end
                            end
                        end
                    end
                end
            end
        end
    end
    local f = io.open(path, "w")
    if not f then log("no se pudo guardar " .. path); return end
    f:write("-- auto_nav_forge cache, generada automaticamente\n")
    f:write("return " .. serialize({ nodes = nodes, edges = edges, next_id = next_id }) .. "\n")
    f:close()
    dirty = false
    log("nav guardado: " .. path .. " (" .. tostring(next_id - 1) .. " nodos, " .. tostring(count_edges()) .. " aristas)")
end

-- Callback global llamado por el botón "Save Nav (BSP graph)" de F8.
function opence_nav_save() save_nav() end

-- §159E: tras cargar, se conserva solo la componente conectada mayor; los
-- nodos del abismo (clusters aislados, p.ej. z = -226) se descartan.
local function prune_unreachable()
    local seen, best, best_size = {}, nil, 0
    for id in pairs(nodes) do
        if not seen[id] then
            local stack, comp = { id }, {}
            seen[id] = true
            while #stack > 0 do
                local u = table.remove(stack)
                comp[#comp + 1] = u
                for v, cost in pairs(edges[u] or {}) do
                    if cost < math.huge and not seen[v] and nodes[v] then
                        seen[v] = true
                        stack[#stack + 1] = v
                    end
                end
            end
            if #comp > best_size then best_size, best = #comp, comp end
        end
    end
    if not best or best_size == 0 then return 0 end
    local keep = {}
    for _, id in ipairs(best) do keep[id] = true end
    local removed = 0
    for id in pairs(nodes) do
        if not keep[id] then
            nodes[id] = nil
            edges[id] = nil
            removed = removed + 1
        end
    end
    for id in pairs(edges) do
        if not nodes[id] then
            edges[id] = nil
        else
            for v in pairs(edges[id]) do
                if not keep[v] then edges[id][v] = nil end
            end
        end
    end
    return removed
end

-- Carga 100% incremental: los nodos guardados nunca se descartan; si el
-- grafo en memoria ya tenia nodos, se fusionan los del archivo por posicion
-- y se anaden las aristas nuevas. Tampoco se poda aqui la componente mayor.
local function load_nav()
    local path = map_file(NAV_DIR, ".lua")
    local f = io.open(path, "r")
    if not f then return end
    f:close()
    local ok, data = pcall(dofile, path)
    if not ok or type(data) ~= "table" or type(data.nodes) ~= "table" then
        log("nav cache invalida, conservando el grafo en memoria")
        return
    end
    local added = 0
    local id_of = {}
    for i, n in ipairs(data.nodes) do
        local id = nearest_node(n.x, n.y, n.z, NODE_SPACING)
        if not id then
            id = next_id
            next_id = next_id + 1
            nodes[id] = { x = n.x, y = n.y, z = n.z,
                          weight = n.weight or 1, triggers_near = n.triggers_near or 0,
                          clearance = n.clearance or 8, coverage = n.coverage or 1 }
            edges[id] = {}
            added = added + 1
        end
        id_of[i] = id
    end
    for a, list in pairs(data.edges or {}) do
        local u = id_of[a]
        if u then
            for b, cost in pairs(list) do
                local v = id_of[b]
                if v and u ~= v and cost < math.huge then
                    edges[u][v] = cost
                    edges[v][u] = cost
                end
            end
        end
    end
    dirty = dirty or added > 0
    log("nav cargado: " .. path .. " (+" .. tostring(added) .. " nodos, " ..
        tostring(count_edges()) .. " aristas)")
end

-- Grafo compartido: los bots propios y los 4 maestros nativos leen esta tabla.
-- Solo lectura para ellos; el motor la actualiza en segundo plano.
local GRAPH_LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
local graph_revision = 0

local function group_allowed(ctx, g)
    local groups = ctx and ctx.squad_firing_groups
    if type(groups) ~= "table" or (tonumber(groups.count) or 0) <= 0 then return true end
    local mask = tonumber(groups[math.floor(g / 32) + 1]) or 0
    local bit = 2 ^ (g % 32)
    return (math.floor(mask / bit) % 2) == 1
end

local function best_firing_group(ctx)
    if type(ctx) ~= "table" then return nil end
    local acc = {}
    for _, fp in ipairs(ctx.firing_positions or {}) do
        local g = tonumber(fp.group) or -1
        if g >= 0 and g < 26 and group_allowed(ctx, g) then
            local score, free = coverage_score(fp.x, fp.y, fp.z)
            local a = acc[g]
            if not a then a = { sum = 0, n = 0, best = nil }; acc[g] = a end
            a.sum, a.n = a.sum + score, a.n + 1
            if not a.best or score > a.best.score then
                a.best = { x = fp.x, y = fp.y, z = fp.z, score = score, clearance = free }
            end
        end
    end
    local best = nil
    for g, a in pairs(acc) do
        local r = { group = g, letter = GRAPH_LETTERS:sub(g + 1, g + 1),
                    score = a.sum / a.n, count = a.n,
                    x = a.best.x, y = a.best.y, z = a.best.z,
                    clearance = a.best.clearance }
        if not best or r.score > best.score then best = r end
    end
    return best
end

local G = {}
_G.OpenCE_NavGraph = G
G.version = 1

local function inject_firing_positions()
    local fps = opence.firing_positions(0, 0, 0, 5000)
    if not fps or #fps == 0 then return end
    for _, fp in ipairs(fps) do
        local id, d = nearest_node(fp.x, fp.y, fp.z, NODE_SPACING)
        if id and d < NODE_SPACING then
            nodes[id].priority = 99
            nodes[id].weight = (nodes[id].weight or 0) + 10
            dirty = true
        else
            id = next_id
            next_id = next_id + 1
            nodes[id] = { x = fp.x, y = fp.y, z = fp.z, weight = 11, triggers_near = 0, clearance = 8, coverage = 1, priority = 99 }
            edges[id] = {}
            for other, n in pairs(nodes) do
                if other ~= id then
                    local dd = dist2(fp.x, fp.y, fp.z, n.x, n.y, n.z)
                    if dd <= EDGE_RANGE and clear_los(fp.x, fp.y, fp.z + WAIST, n.x, n.y, n.z + WAIST) then
                        edges[id][other] = dd
                        edges[other][id] = dd
                    end
                end
            end
            dirty = true
        end
    end
end

local function apply_scenery_exclusions()
    local exclusions = opence.scenery_exclusions(0.8)
    if not exclusions or #exclusions == 0 then return end
    for _, ex in ipairs(exclusions) do
        for u, n in pairs(nodes) do
            if dist2(n.x, n.y, n.z, ex.x, ex.y, ex.z) < ex.radius + EDGE_RANGE then
                for v, cost in pairs(edges[u] or {}) do
                    if cost < math.huge then
                        local n2 = nodes[v]
                        if n2 and dist2(n2.x, n2.y, n2.z, ex.x, ex.y, ex.z) < ex.radius + EDGE_RANGE then
                            edges[u][v] = math.huge
                            edges[v][u] = math.huge
                            dirty = true
                        end
                    end
                end
            end
        end
    end
end

local function publish_graph()
    inject_firing_positions()
    apply_scenery_exclusions()
    graph_revision = graph_revision + 1
    G.map, G.revision = MAP_KEY, graph_revision
    G.nodes, G.edges = nodes, edges
    local n = 0
    for _ in pairs(nodes) do n = n + 1 end
    G.node_count = n
end

G.get_nodes = function() return nodes end
G.get_edges = function() return edges end
G.coverage = function(x, y, z) return coverage_score(x, y, z) end
G.clearance = function(x, y, z) return clearance_at(x, y, z) end
G.nearest = function(x, y, z, maxd) return nearest_node(x, y, z, maxd) end
G.best_firing_group = best_firing_group
G.best_firing_position = function(ctx) return best_firing_group(ctx) end

local function sample_entities(tick)
    if (tick % SAMPLE_EVERY) ~= 0 then return end
    -- 159F: el navmesh se muestrea UNICAMENTE desde el jugador humano vivo.
    -- Los bots ya no siembran nodos (dejaban nodos en bordes y caidas).
    local ents = opence.get_entities()
    local human_handle = 0
    for _, p in ipairs(bots.get_players() or {}) do
        if p.human then human_handle = p.unit or 0 break end
    end
    if human_handle == 0 then return end
    local human = nil
    for _, e in ipairs(ents) do
        if e.kind == 0 and e.handle == human_handle then human = e break end
    end
    if not human then return end

    local vz = tonumber(human.vz) or 0
    if vz <= -1.0 then return end                    -- cayendo / en el aire
    local px, py, pz = human.x, human.y, human.z
    if px == 0.0 and py == 0.0 and pz == 0.0 then return end
    if type(bots.get_unit_data) == "function" then
        local ok_hp, ud = pcall(bots.get_unit_data, human_handle)
        if ok_hp and ud and (tonumber(ud.health) or 1) <= 0 then return end
    end

    -- siembra la posicion actual del humano
    local before = 0
    for _ in pairs(nodes) do before = before + 1 end
    try_seed_node(px, py, pz, vz, tick, human_handle)
    if before == 0 and not nav_first_node_logged then
        nav_first_node_logged = true
        local hunt = (type(opence.hunt) == "function") and opence.hunt or log
        pcall(hunt, string.format(
            "[HUNT] nav: primer nodo del mapa %s en (%.1f %.1f %.1f)",
            tostring(MAP_KEY), px, py, pz))
    end

    -- 4 rayos N/S/E/O a 2.5 u (desde z+1.2 hasta z-2.0): solo suelo solido
    -- con nz >= 0.65 y |hit_z - player_z| <= 1.5
    local dirs = { { 0.0, 2.5 }, { 0.0, -2.5 }, { 2.5, 0.0 }, { -2.5, 0.0 } }
    for _, d in ipairs(dirs) do
        local hx, hy = px + d[1], py + d[2]
        local hit, gx, gy, gz, nx, ny, nz = opence.raycast_solid(
            hx, hy, pz + 1.2, hx, hy, pz - 2.0)
        if not hit and not first_hit_logged then
            first_hit_logged = true
        end
        if hit and nz >= 0.65 and math.abs(gz - pz) <= 1.5 then
            try_seed_node(gx, gy, gz, 0.0, tick, human_handle)
        end
    end

    apply_collisions()

    -- Forge cambio objetos: descarta nodos en radio 10 u y vuelve a muestrear.
    local version = opence.get_nav_version()
    if last_nav_version >= 0 and version ~= last_nav_version then
        local placed = opence.forge_list()
        for id, n in pairs(nodes) do
            for _, o in ipairs(placed) do
                if dist2(n.x, n.y, n.z, o.x, o.y, o.z) <= 10.0 then
                    nodes[id] = nil
                    edges[id] = nil
                    for _, adj in pairs(edges) do adj[id] = nil end
                    break
                end
            end
        end
        dirty = true
    end
    last_nav_version = version
end

-- Conciencia tactica: disparos/proyectiles y unidades en combate hasta 45 u.
local HEAR_RADIUS = 45.0
local LEASH_RADIUS = 35.0
local PROBE_MAX = 30.0
local alert = nil
local last_human = nil
local teleport_tick = -1
local probe_radius = 8.0

local function find_human(ents)
    local handle, slot = 0, -1
    for _, p in ipairs(bots.get_players() or {}) do
        if p.human then handle = p.unit or 0; slot = p.slot or -1; break end
    end
    if handle == 0 then return nil, 0, -1 end
    for _, e in ipairs(ents) do
        if e.kind == 0 and e.handle == handle then return e, handle, slot end
    end
    return nil, handle, slot
end

local function battle_scan(tick)
    local ents = opence.get_entities()
    local human = find_human(ents)
    if not human then return end
    if last_human then
        local jump = dist2(human.x, human.y, human.z, last_human.x, last_human.y, last_human.z)
        if jump > 25.0 then
            teleport_tick = tick
            path_cache, steer_next_tick = {}, {}
            probe_radius = 8.0
            if type(opence.hunt) == "function" then
                pcall(opence.hunt, string.format("[HUNT] nav: leader teleport %.1f u, re-anchor at tick %d",
                    jump, tick))
            end
        end
    end
    last_human = { x = human.x, y = human.y, z = human.z, tick = tick }

    local sx, sy, sz, weight = 0.0, 0.0, 0.0, 0.0
    for _, e in ipairs(ents) do
        if e.in_combat and e.handle ~= human.handle and
           dist2(e.x, e.y, e.z, human.x, human.y, human.z) <= HEAR_RADIUS then
            local w = (tonumber(e.team) == tonumber(human.team)) and 1.0 or 1.5
            sx, sy, sz = sx + e.x * w, sy + e.y * w, sz + e.z * w
            weight = weight + w
        end
    end
    if type(opence.get_projectiles) == "function" then
        local ok, ps = pcall(opence.get_projectiles)
        if ok and type(ps) == "table" then
            for _, p in ipairs(ps) do
                if dist2(p.x, p.y, p.z, human.x, human.y, human.z) <= HEAR_RADIUS then
                    sx, sy, sz = sx + p.x * 2.0, sy + p.y * 2.0, sz + p.z * 2.0
                    weight = weight + 2.0
                end
            end
        end
    end
    if weight > 0.0 then
        alert = { tick = tick, x = sx / weight, y = sy / weight, z = sz / weight,
                  strength = weight }
    elseif alert and tick - alert.tick > 180 then
        alert = nil
    end
    G.alert, G.teleport_tick, G.probe_radius = alert, teleport_tick, probe_radius
end

-- Offset radial unico por slot: dos bots nunca reciben las mismas (x,y).
local function dispersed(slot, node)
    if not node then return nil end
    local angle = (slot % 12) * (math.pi * 2.0 / 12.0) + slot * 0.37
    local radius = 2.0 + (slot % 6) * 0.5
    local cx, cy = node.x + math.cos(angle) * radius, node.y + math.sin(angle) * radius
    if opence.raycast_solid(node.x, node.y, node.z + 0.55, cx, cy, node.z + 0.55) then
        return node
    end
    local hit, gx, gy, gz, nx, ny, nz = opence.raycast_solid(
        cx, cy, node.z + 1.2, cx, cy, node.z - 2.0)
    if not hit or (nz or 0) < 0.55 then return node end
    return { x = gx, y = gy, z = gz }
end
G.disperse = dispersed

local function apply_goal(slot, node, tick)
    if not node then
        opence.clear_bot_nav_goal(slot)
        return
    end
    local p = dispersed(slot, node)
    path_cache[slot] = { point = p, expires = tick + 15 }
    opence.set_bot_nav_goal(slot, p.x, p.y, p.z, 0)
end

local function steer_bots(tick)
    local ents = opence.get_entities()
    local human = nil
    local human_handle = 0
    local human_slot = -1
    -- §158L: el humano se toma de bots.get_players() (p.human), nunca por equipo:
    -- en Slayer el humano puede estar en rojo (team 1) y el filtro por team == 0
    -- le pasaba la meta de navegacion a su propia unidad
    for _, p in ipairs(bots.get_players() or {}) do
        if p.human then human_handle = p.unit or 0; human_slot = p.slot or -1; break end
    end
    if human_handle ~= 0 then
        for _, e in ipairs(ents) do
            if e.kind == 0 and e.handle == human_handle then human = e break end
        end
    end
    if not human then return end
    for _, e in ipairs(ents) do
        if e.kind == 0 and e.handle ~= human_handle and e.slot ~= human_slot then
            local slot = e.slot
            if slot and slot >= 0 then
                -- audicion de batalla / teleport / sondeo lejano: rompe la patrulla
                local override = nil
                if alert and tick - alert.tick < 180 and
                   dist2(alert.x, alert.y, alert.z, human.x, human.y, human.z) <= HEAR_RADIUS then
                    override = nearest_node(alert.x, alert.y, alert.z, 14.0)
                elseif teleport_tick == tick then
                    override = nearest_node(human.x, human.y, human.z, 8.0)
                end
                if not override and not e.in_combat then
                    if (tick % 150) == 0 then
                        probe_radius = math.min(PROBE_MAX, probe_radius + 2.0)
                    end
                    local pool = {}
                    for _, n in pairs(nodes) do
                        local d = dist2(n.x, n.y, n.z, human.x, human.y, human.z)
                        if d >= probe_radius - 4.0 and d <= probe_radius and d <= LEASH_RADIUS then
                            pool[#pool + 1] = n
                        end
                    end
                    for _, n in ipairs(pool) do
                        if not override or (n.coverage or 0) > (override.coverage or 0) then
                            override = n
                        end
                    end
                end
                if override then
                    apply_goal(slot, override, tick)
                    slot = -1             -- salta la patrulla estatica
                end
            end
            if slot and slot >= 0 then
                -- 159F: Dijkstra/next_hop como mucho 1 vez cada 10 ticks por bot
                local next_ok = steer_next_tick[slot] or -1
                local far = dist2(e.x, e.y, e.z, human.x, human.y, human.z) > 8.0
                if tick < next_ok then
                    local cached_n = path_cache[slot]
                    if cached_n and tick < cached_n.expires and cached_n.point then
                        local p = cached_n.point
                        opence.set_bot_nav_goal(slot, p.x, p.y, p.z, 0)
                    end
                elseif (e.stuck or far) and not e.in_combat then
                    steer_next_tick[slot] = tick + 10
                    local cached = path_cache[slot]
                    if cached and tick < cached.expires and cached.point then
                        local p = cached.point
                        opence.set_bot_nav_goal(slot, p.x, p.y, p.z, 0)
                    else
                        -- los bots propios consultan el mismo grafo: entre los
                        -- nodos alcanzables prefieren el de mayor despeje
                        local best_node, best_score = nil, -1
                        for _, n in pairs(nodes) do
                            if dist2(n.x, n.y, n.z, human.x, human.y, human.z) <= 18.0 then
                                local s = n.coverage or 0
                                if s > best_score then best_node, best_score = n, s end
                            end
                        end
                        if best_node then
                            apply_goal(slot, best_node, tick)
                        else
                            local from = nearest_node(e.x, e.y, e.z, 4.5)
                            local to = nearest_node(human.x, human.y, human.z, 6.0)
                            local n = next_hop(from, to)
                            if n then
                                apply_goal(slot, n, tick)
                            else
                                opence.clear_bot_nav_goal(slot)
                            end
                        end
                    end
                else
                    opence.clear_bot_nav_goal(slot)
                end
            end
        end
    end
end

local nav_loaded = false

-- Punto de entrada universal, llamado por C++ una vez por tick (servidor o
-- cliente) con Map::IsMapLoaded() && WorldReady() y sin pantalla de carga.
-- No define ningun on_* global: 0_forge_guard_master.lua sigue siendo el
-- unico dueno de los callbacks.
function opence_nav_engine_tick(tick)
    local name = (type(opence.get_map_name) == "function" and opence.get_map_name()) or ""
    if name == "" or type(opence.map_ready) == "function" and not opence.map_ready() then
        return
    end
    if MAP_KEY == "" or MAP_KEY ~= name then
        MAP_KEY = name
        alert, last_human = nil, nil
        teleport_tick, probe_radius = -1, 8.0
        first_hit_logged = false
        nav_first_node_logged = false
        path_cache = {}
        steer_next_tick = {}
        last_nav_version = -1
        nav_loaded = false
        log("map key: " .. MAP_KEY)
    end
    if not nav_loaded then
        nav_loaded = true
        load_nav()
        publish_graph()
    end
    battle_scan(tick)
    sample_entities(tick)
    steer_bots(tick)
    -- guardia periódica: el mapa aprendido sobrevive a checkpoints/reloads
    if dirty and (tick % 60) == 0 then
        save_nav()
        publish_graph()
    end
end

-- Persistencia Forge (.fmap): botones "Export/Import Forge .fmap" de F8.
function opence_forge_export()
    -- §158: the store writes the Sledmine-compatible JSON .fmap; keep the
    -- legacy line writer only when forge_core.lua is not loaded.
    if type(forge_dispatch) == "function" then
        local count = forge_dispatch("SAVE", 0)
        log("forge exportado via store (" .. tostring(count) .. " objetos)")
        return
    end
    local path = map_file(FORGE_DIR, ".fmap")
    local f = io.open(path, "w")
    if not f then log("no se pudo exportar " .. path); return end
    local count = 0
    for _, o in ipairs(opence.forge_list()) do
        f:write(string.format("%s|%.3f|%.3f|%.3f\n", o.path, o.x, o.y, o.z))
        count = count + 1
    end
    f:close()
    log("forge exportado: " .. path .. " (" .. tostring(count) .. " objetos)")
end

function opence_forge_import()
    if type(forge_dispatch) == "function" then
        local count = forge_dispatch("LOAD", 0)
        log("forge importado via store (" .. tostring(count) .. " objetos)")
        return
    end
    local path = map_file(FORGE_DIR, ".fmap")
    local f = io.open(path, "r")
    if not f then log("no hay fmap: " .. path); return end
    local count = 0
    for line in f:lines() do
        local p, x, y, z = line:match("^([^|]+)|([^|]+)|([^|]+)|([^|]+)$")
        if p and x and y and z then
            if opence.forge_spawn(p, tonumber(x), tonumber(y), tonumber(z), 0, 0, 0) then
                count = count + 1
            end
        end
    end
    f:close()
    log("forge importado: " .. tostring(count) .. " objetos")
end

publish_graph()
log("auto_nav_forge listo (motor automatico; _G.OpenCE_NavGraph publicado)")
