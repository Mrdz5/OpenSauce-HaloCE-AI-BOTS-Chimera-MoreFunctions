-- ai_master_squad_leader.lua -- escolta con lider nativo (unidad o vehiculo).
-- Exige bit 5 del squad (automatic migration) y grupos de firing positions
-- asignados; si no los hay, no emite ordenes para no atascar al escuadron.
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

local function choose_leader(ctx, unit)
    local best, best_d = nil, 1e18
    for _, e in ipairs(ctx.entities or {}) do
        if e.handle ~= unit.handle and (tonumber(e.hp) or 1) > 0 then
            local same_team = tonumber(e.team) == tonumber(unit.team)
            local other_squad = tonumber(e.squad_index) ~= tonumber(unit.squad_index)
            if same_team and other_squad then
                local dx = (tonumber(e.x) or 0) - (tonumber(unit.x) or 0)
                local dy = (tonumber(e.y) or 0) - (tonumber(unit.y) or 0)
                local dz = (tonumber(e.z) or 0) - (tonumber(unit.z) or 0)
                local d = dx * dx + dy * dy + dz * dz
                if d < best_d then best, best_d = e, d end
            end
        end
    end
    return best
end

return {
    tick = function(unit, ctx)
        if not unit or not ctx then return end
        local flags = tonumber(ctx.squad_flags) or 0
        local groups = ctx.squad_firing_groups or {}
        if (flags % 64) < 32 then return end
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
        local target = target_of(ctx)
        if not target then return end
        local leader = choose_leader(ctx, unit)
        if not leader then return end
        local tick = tonumber(ctx.tick) or 0
        local handle = string.format("0x%08X", leader.handle)

        local group = best_group(ctx)
        local score = group and tonumber(group.score) or 1.0
        if group and ready(tick, "navgroup", 600) then
            BOTS.log(string.format("[squad] nav group %s score %.2f (%d positions)",
                group.letter, score, group.count or 0))
        end
        if ready(tick, "follow", 180) then
            hsc('(ai_follow_target_unit "' .. target .. '" "' .. handle .. '")')
            hsc(string.format('(ai_follow_distance "%s" %.1f)', target,
                score >= 0.32 and 6.0 or 10.0))
        end
        if ready(tick, "migrate", 240) and score >= 0.32 then
            hsc('(ai_automatic_migration_target "' .. target .. '" true)')
        end
    end,
    reset = function()
        S = {}
    end,
}
