-- 4_native_ai_director.lua -- 160a
-- Arranca [OFF] (F8 -> Lua Scripts). Se engancha a la guardia mediante
-- FORGE_MASTER_RegisterTactics y ejecuta EN CALIENTE los scripts .lua
-- asignados por encounter_index/squad_index desde bots\native_scripts\,
-- SOLO sobre IA nativa: actor_index != NONE y not opence.is_our_bot(handle).

local OPENCE = opence
local BOTS = bots

local M = {
    catalog_tick = -9999,
    catalog_map = "",
    encounters = {},          -- [encounter_index] = name
    squads = {},              -- [encounter_index] = { [squad_index] = name }
    scripts = {},             -- [script_name] = { content, module, checked }
    object_names = {},        -- scenario object_names for master presets
    missing = {},             -- [script_name] = tick
    errors = {},              -- [script_name] = true
    logged = {},              -- [handle|script] = true
    seen = {},                -- [handle] = last trace tick
    hsc_calls = 0,            -- per-tick HSC budget for native scripts
    registered = false,
    ticks = 0,
    last_tick = -1,
}

local function hunt(msg)
    if type(OPENCE.hunt) == "function" then
        pcall(OPENCE.hunt, "[NATIVE_AI] " .. tostring(msg))
    end
end

local function log(msg)
    if BOTS and type(BOTS.log) == "function" then
        pcall(BOTS.log, "[director] " .. tostring(msg))
    end
end

local function map_ready()
    return type(OPENCE) == "table" and
        type(OPENCE.map_ready) == "function" and OPENCE.map_ready() == true
end

local function null_handle(h)
    return h == nil or h == 0 or h == 0xFFFFFFFF
end

local function refresh_catalog(tick)
    local map_name = (type(OPENCE.get_map_name) == "function" and
        OPENCE.get_map_name()) or ""
    if tick - M.catalog_tick < 300 and map_name == M.catalog_map and
       next(M.encounters) ~= nil then
        return
    end
    M.catalog_tick = tick
    M.catalog_map = map_name
    M.encounters = {}
    M.squads = {}
    M.object_names = {}
    if type(OPENCE.get_scenario_catalog) ~= "function" then return end
    local ok, catalog = pcall(OPENCE.get_scenario_catalog)
    if not ok or type(catalog) ~= "table" then return end
    M.object_names = catalog.object_names or {}
    local list = catalog.encounters or {}
    for _, enc in ipairs(list) do
        local enc_index = tonumber(enc.index)
        local enc_name = enc.name
        if enc_index and enc_name then
            M.encounters[enc_index] = enc_name
            local by_index = {}
            for _, sq in ipairs(enc.squads or {}) do
                local sq_index = tonumber(sq.index)
                if sq_index and sq.name then by_index[sq_index] = sq.name end
            end
            M.squads[enc_index] = by_index
        end
    end
end

local function native_scripts_dir()
    if type(OPENCE.get_native_scripts_dir) == "function" then
        local ok, dir = pcall(OPENCE.get_native_scripts_dir)
        if ok and type(dir) == "string" and dir ~= "" then return dir end
    end
    return "C:\\HALOCE\\bots\\native_scripts"
end

local function read_text_file(path)
    if type(io) ~= "table" or type(io.open) ~= "function" then return nil end
    local file = io.open(path, "rb")
    if not file then return nil end
    local content = file:read("a")
    file:close()
    return content
end

local function load_native_script(script_name, tick)
    local path = native_scripts_dir() .. "\\" .. script_name
    local cached = M.scripts[script_name]
    if cached and (tick - (cached.checked or 0) < 15) then
        return cached.module
    end
    local content = read_text_file(path)
    if not content then
        local last = M.missing[script_name]
        if not last or tick - last > 300 then
            M.missing[script_name] = tick
            log("native script not found: " .. tostring(path))
        end
        M.scripts[script_name] = { module = nil, checked = tick }
        return nil
    end
    if cached and cached.content == content then
        cached.checked = tick
        return cached.module
    end
    local safe_bots = {}
    for k, v in pairs(BOTS) do safe_bots[k] = v end
    safe_bots.hsc_execute = function(expr)
        if type(expr) ~= "string" or expr == "" then return false end
        if M.hsc_calls >= 4 then return false end
        M.hsc_calls = M.hsc_calls + 1
        return BOTS.hsc_execute(expr)
    end
    local env = {
        bots = safe_bots, opence = OPENCE,
        math = math, table = table, string = string, os = os, io = io,
        ipairs = ipairs, pairs = pairs, next = next, select = select,
        tonumber = tonumber, tostring = tostring, type = type,
        pcall = pcall, error = error, assert = assert,
    }
    env._G = env
    env.log = function(msg) log("[" .. tostring(script_name) .. "] " .. tostring(msg)) end
    local chunk, err = loadfile(path, "t", env)
    if not chunk then
        log("load error '" .. tostring(script_name) .. "': " .. tostring(err))
        M.scripts[script_name] = { content = content, module = nil, checked = tick }
        return nil
    end
    local ok, module = pcall(chunk)
    if not ok then
        log("exec error '" .. tostring(script_name) .. "': " .. tostring(module))
        M.scripts[script_name] = { content = content, module = nil, checked = tick }
        return nil
    end
    if type(module) ~= "table" then
        log("script '" .. tostring(script_name) .. "' did not return a table")
        module = nil
    end
    if cached and type(cached.module) == "table" and type(cached.module.reset) == "function" then
        pcall(cached.module.reset)
    end
    M.scripts[script_name] = { content = content, module = module, checked = tick }
    if module then
        log("loaded native script '" .. tostring(script_name) .. "' (" .. tostring(path) .. ")")
    end
    return module
end

local function Tick(tick, snapshot)
    -- guard module and autonomous on_tick may both call us in one frame
    if M.last_tick == tick then return end
    M.last_tick = tick
    M.ticks = M.ticks + 1
    M.hsc_calls = 0
    if not map_ready() then return end
    refresh_catalog(tick)
    if type(OPENCE.get_entities) ~= "function" then return end
    local ok, entities = pcall(OPENCE.get_entities)
    if not ok or type(entities) ~= "table" then return end
    local ctx = { tick = tick, entities = entities, object_names = M.object_names }
    if not M.ctx_cache or M.ctx_cache.tick ~= tick then
        M.ctx_cache = { tick = tick, encounters = {}, command_lists = nil }
    end
    if type(OPENCE.get_command_lists) == "function" then
        local ok_list, lists = pcall(OPENCE.get_command_lists)
        M.ctx_cache.command_lists = ok_list and lists or {}
    end
    ctx.command_lists = M.ctx_cache.command_lists or {}

    for _, e in ipairs(entities) do
        if e.kind == 0 and not null_handle(e.handle) then
            local actor = e.actor_index
            local is_native = actor ~= nil and actor ~= 0 and actor ~= 0xFFFFFFFF
            if is_native then
                local ours = false
                if type(OPENCE.is_our_bot) == "function" then
                    local ok_ours, ours_val = pcall(OPENCE.is_our_bot, e.handle)
                    ours = ok_ours and ours_val == true
                end
                if not ours then
                    local last = M.seen[e.handle]
                    if not last or tick - last >= 60 then
                        M.seen[e.handle] = tick
                        hunt(string.format("detected unit 0x%08X actor 0x%08X team %s pos (%.1f %.1f %.1f)",
                            e.handle, actor, tostring(e.team), tonumber(e.x) or 0,
                            tonumber(e.y) or 0, tonumber(e.z) or 0))
                    end
                    local enc_index = tonumber(e.encounter_index) or -1
                    local enc_name = M.encounters[enc_index]
                    if enc_name then
                        local squad_index = tonumber(e.squad_index) or -1
                        local squad_name = ""
                        local by_index = M.squads[enc_index]
                        if by_index and by_index[squad_index] then
                            squad_name = by_index[squad_index]
                        end
                        local assigned = nil
                        if type(OPENCE.get_squad_script) == "function" then
                            local ok_script, value = pcall(OPENCE.get_squad_script, enc_index, squad_index)
                            if ok_script and type(value) == "string" and value ~= "" then
                                assigned = value
                            end
                        end
                        if assigned then
                            -- 160b: optional per-squad trigger volume gate.
                            local volume = nil
                            if type(OPENCE.get_squad_trigger_volume) == "function" then
                                local ok_vol, value = pcall(OPENCE.get_squad_trigger_volume, enc_index, squad_index)
                                if ok_vol and type(value) == "string" and value ~= "" then volume = value end
                            end
                            if volume and type(OPENCE.test_volume) == "function" then
                                local ok_test, inside = pcall(OPENCE.test_volume, volume, e.handle)
                                if not ok_test or inside ~= true then
                                    assigned = nil
                                end
                            end
                        end
                        if assigned then
                            local module = load_native_script(assigned, tick)
                            if type(module) == "table" and type(module.tick) == "function" then
                                local cached = M.ctx_cache.encounters[enc_index]
                                if not cached then
                                    cached = {}
                                    if type(OPENCE.get_encounter_info) == "function" then
                                        local ok_i, info = pcall(OPENCE.get_encounter_info, enc_index)
                                        cached.info = ok_i and info or {}
                                    end
                                    if type(OPENCE.get_firing_positions) == "function" then
                                        local ok_f, fps = pcall(OPENCE.get_firing_positions, enc_index)
                                        cached.firing_positions = ok_f and fps or {}
                                    end
                                    M.ctx_cache.encounters[enc_index] = cached
                                end
                                ctx.encounter_name = enc_name
                                ctx.squad_name = squad_name
                                ctx.script = assigned
                                ctx.encounter_info = cached.info or {}
                                ctx.firing_positions = cached.firing_positions or {}
                                if type(OPENCE.get_squad_flags) == "function" then
                                    local ok_s, flags = pcall(OPENCE.get_squad_flags, enc_index, squad_index)
                                    ctx.squad_flags = ok_s and flags or 0
                                else
                                    ctx.squad_flags = 0
                                end
                                if type(OPENCE.get_squad_firing_groups) == "function" then
                                    local ok_g, groups = pcall(OPENCE.get_squad_firing_groups,
                                        enc_index, squad_index)
                                    ctx.squad_firing_groups = ok_g and groups or {}
                                else
                                    ctx.squad_firing_groups = {}
                                end
                                if type(OPENCE.vehicle_ai_flying) == "function" then
                                    local ok_fly, flying = pcall(OPENCE.vehicle_ai_flying, e.handle)
                                    ctx.vehicle_ai_flying = ok_fly and flying == true
                                else
                                    ctx.vehicle_ai_flying = false
                                end
                                -- hearing de batalla: la IA nativa cercana al
                                -- foco de disparos deja su patrulla y acude
                                local graph = _G.OpenCE_NavGraph
                                local alert = graph and graph.alert
                                if alert and (tonumber(alert.tick) or -999) >= tick - 30 and
                                   M.hsc_calls < 2 then
                                    local ax = tonumber(alert.x) or 0
                                    local ay = tonumber(alert.y) or 0
                                    local az = tonumber(alert.z) or 0
                                    local ddx, ddy, ddz = ax - (tonumber(e.x) or 0),
                                        ay - (tonumber(e.y) or 0), az - (tonumber(e.z) or 0)
                                    if ddx * ddx + ddy * ddy + ddz * ddz <= 45.0 * 45.0 then
                                        local target = tostring(enc_name)
                                        if squad_name and squad_name ~= "" then
                                            target = target .. "/" .. tostring(squad_name)
                                        end
                                        M.hsc_calls = M.hsc_calls + 1
                                        BOTS.hsc_execute('(ai_magically_see_players "' .. target .. '")')
                                        M.hsc_calls = M.hsc_calls + 1
                                        BOTS.hsc_execute('(ai_maneuver "' .. target .. '")')
                                        if M.hsc_calls < 4 then
                                            M.hsc_calls = M.hsc_calls + 1
                                            BOTS.hsc_execute('(ai_attack "' .. target .. '")')
                                        end
                                    end
                                end
                                hunt(string.format("applying %s to unit 0x%08X (enc %d, sq %d)",
                                    tostring(assigned), e.handle, enc_index, squad_index))
                                local ok_tick, err = pcall(module.tick, e, ctx)
                                if not ok_tick then
                                    if not M.errors[assigned .. "|tick"] then
                                        M.errors[assigned .. "|tick"] = true
                                        log("tick error '" .. tostring(assigned) .. "': " .. tostring(err))
                                    end
                                else
                                    local key = tostring(e.handle) .. "|" .. assigned
                                    if not M.logged[key] then
                                        M.logged[key] = true
                                        log(string.format("native AI 0x%08X enc %d '%s' / squad %d '%s' -> script '%s'",
                                            e.handle, enc_index, enc_name, squad_index, squad_name, assigned))
                                    end
                                    hunt(string.format("applied '%s' to 0x%08X enc '%s' squad '%s' (tick %d)",
                                        tostring(assigned), e.handle, tostring(enc_name), tostring(squad_name), tick))
                                end
                            end
                        end
                    end
                end
            end
        end
    end
end

local function Think(bot_index, player_slot, unit_handle, snapshot)
    return nil   -- native AI is never driven by on_bot_think
end

local function Reset()
    M.catalog_tick = -9999
    M.catalog_map = ""
    M.encounters = {}
    M.squads = {}
    M.object_names = {}
    M.ctx_cache = nil
    M.scripts = {}
    M.hsc_calls = 0
    M.missing = {}
    M.errors = {}
    M.logged = {}
    M.seen = {}
    M.ticks = 0
    M.last_tick = -1
end

local function try_register()
    if M.registered then return true end
    if type(FORGE_MASTER_RegisterTactics) == "function" then
        FORGE_MASTER_RegisterTactics({ tick = Tick, think = Think, reset = Reset })
        M.registered = true
        log("registered in guard (native_scripts hot load, native AI only)")
        return true
    end
    return false
end

if not try_register() then
    log("guard not loaded yet: retrying via coroutine")
    if BOTS and type(BOTS.spawn) == "function" then
        pcall(BOTS.spawn, function()
            for _ = 1, 200 do
                if try_register() then break end
                BOTS.wait_ticks(15)
            end
            if not M.registered then log("guard unavailable: running autonomously" ) end
        end)
    end
end

-- 160b: autonomous fallback. The guard adopts a foreign on_tick into its
-- chained list, so defining this does not break the chain; when no guard is
-- loaded it is the only driver. Tick() dedupes by game tick.
_G.on_tick = function(tick)
    local ok, err = pcall(Tick, tonumber(tick) or 0, nil)
    if not ok and not M.errors["autonomous"] then
        M.errors["autonomous"] = true
        hunt("autonomous tick error: " .. tostring(err))
    end
end
hunt("director ready (guard " .. (M.registered and "yes" or "pending") .. ")")
