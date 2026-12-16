-- ai_master_attack.lua -- asalto terrestre coordinado sobre IA nativa.
-- Devuelve una tabla pura; la guardia 0_forge_guard_master.lua sigue siendo
-- la unica duena de on_map_load/on_tick/on_bot_think/on_disable.
local BOTS = bots

local S = {}

local function target_of(ctx)
    if not ctx then return nil end
    if ctx.squad_name and ctx.squad_name ~= "" then
        return ctx.encounter_name .. "/" .. ctx.squad_name
    end
    return ctx.encounter_name
end

local function hsc(expr)
    if type(BOTS.hsc_execute) == "function" then
        return BOTS.hsc_execute(expr)
    end
    return false
end

-- Consulta al grafo universal: prioriza el grupo de firing_positions (A-Z)
-- mas despejado entre los asignados a este squad. No escribe tags ni datums.
local function best_group(ctx)
    local g = _G.OpenCE_NavGraph
    if type(g) ~= "table" or type(g.best_firing_group) ~= "function" then return nil end
    local ok, r = pcall(g.best_firing_group, ctx)
    if ok and type(r) == "table" and r.letter then return r end
    return nil
end

local function ready(tick, key, interval)
    local last = S[key]
    if last and tick - last < interval then return false end
    S[key] = tick
    return true
end

local function team_name(team)
    if team == 0 then return "human" end
    if team == 1 then return "covenant" end
    return "neutral"
end

local function find_enemy(ctx, unit)
    for _, e in ipairs(ctx.entities or {}) do
        if e.kind == 0 and e.handle ~= unit.handle and (tonumber(e.hp) or 1) > 0 then
            if tonumber(e.team) ~= tonumber(unit.team) and
               tonumber(e.encounter_index) ~= tonumber(unit.encounter_index) then
                return e
            end
        end
    end
    return nil
end

local function find_ground_vehicle(ctx, unit)
    for _, e in ipairs(ctx.entities or {}) do
        if e.kind == 1 and e.handle ~= unit.handle and (tonumber(e.hp) or 1) > 0 and
           tonumber(e.team) == tonumber(unit.team) then
            local dx = (tonumber(e.x) or 0) - (tonumber(unit.x) or 0)
            local dy = (tonumber(e.y) or 0) - (tonumber(unit.y) or 0)
            if dx * dx + dy * dy < 1600 then return e end
        end
    end
    return nil
end

return {
    tick = function(unit, ctx)
        if not unit or not ctx then return end
        local target = target_of(ctx)
        if not target then return end
        local tick = tonumber(ctx.tick) or 0
        local groups = ctx.squad_firing_groups or {}
        if (tonumber(groups.count) or 0) <= 0 then return end
        local graph = _G.OpenCE_NavGraph
        local alert = graph and graph.alert
        if alert and (tonumber(alert.tick) or -999) >= tick - 30 and ready(tick, "hear", 240) then
            local dx = (tonumber(alert.x) or 0) - (tonumber(unit.x) or 0)
            local dy = (tonumber(alert.y) or 0) - (tonumber(unit.y) or 0)
            local dz = (tonumber(alert.z) or 0) - (tonumber(unit.z) or 0)
            if dx * dx + dy * dy + dz * dz <= 45.0 * 45.0 then
                hsc('(ai_try_to_fight "' .. target .. '" "' ..
                    tostring(ctx.encounter_name or target) .. '")')
            end
        end

        if ready(tick, "maneuver", 150) then
            hsc('(ai_maneuver "' .. target .. '")')
        end
        local enemy = find_enemy(ctx, unit)
        if enemy and ready(tick, "fight", 120) then
            hsc('(ai_try_to_fight "' .. target .. '" "' ..
                tostring(enemy.encounter_name or enemy.encounter_index or "") .. '")')
        end
        local group = best_group(ctx)
        if group and ready(tick, "navgroup", 600) then
            BOTS.log(string.format("[attack] nav group %s score %.2f (%d positions)",
                group.letter, group.score or 0, group.count or 0))
        end
        if ready(tick, "attack", 180) and (not group or (group.score or 0) >= 0.32) then
            hsc('(ai_attack "' .. target .. '")')
        end
        local vehicle = find_ground_vehicle(ctx, unit)
        if vehicle then
            local vname = string.format("0x%08X", vehicle.handle)
            if ready(tick, "enter", 210) then
                hsc('(ai_go_to_vehicle "' .. target .. '" "' .. vname .. '" "")')
            end
            if ready(tick, "enterable", 300) then
                hsc('(ai_vehicle_enterable_team "' .. vname .. '" ' ..
                    team_name(unit.team) .. ')')
                hsc('(ai_vehicle_enterable_distance "' .. vname .. '" 20.0)')
            end
        end
    end,
    reset = function()
        S = {}
    end,
}
