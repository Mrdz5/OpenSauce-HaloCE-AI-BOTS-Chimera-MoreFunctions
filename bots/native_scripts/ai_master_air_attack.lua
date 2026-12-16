-- ai_master_air_attack.lua -- combate aereo con firing positions 3D.
-- Solo actua si el encounter tiene el bit 5 (3D) y la nave tiene
-- ai_driver_flying en su definicion de vehiculo.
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

return {
    tick = function(unit, ctx)
        if not unit or not ctx then return end
        if not ctx.encounter_info or ctx.encounter_info.three_d ~= true then return end
        if ctx.vehicle_ai_flying ~= true then return end
        local target = target_of(ctx)
        if not target then return end
        local tick = tonumber(ctx.tick) or 0
        local vehicle = string.format("0x%08X", unit.handle)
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

        if ready(tick, "bind", 240) then
            hsc('(ai_vehicle_encounter "' .. vehicle .. '" "' .. target .. '")')
        end
        if ready(tick, "go", 180) then
            hsc('(ai_go_to_vehicle "' .. target .. '" "' .. vehicle .. '" "")')
        end
        if ready(tick, "hover", 600) then
            hsc('(vehicle_hover "' .. vehicle .. '" true)')
        end
        local group = best_group(ctx)
        if group and ready(tick, "navgroup", 600) then
            BOTS.log(string.format("[air] nav group %s score %.2f (%d positions)",
                group.letter, group.score or 0, group.count or 0))
        end
        if ready(tick, "attack", 150) and (not group or (group.score or 0) >= 0.30) then
            hsc('(ai_attack "' .. target .. '")')
        end
    end,
    reset = function()
        S = {}
    end,
}
