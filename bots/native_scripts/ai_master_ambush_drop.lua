-- ai_master_ambush_drop.lua -- emboscada por trigger volume.
-- La activacion del volumen la decide el director (opence.get_squad_trigger_volume
-- + opence.test_volume); este modulo solo encola la secuencia HSC defensiva.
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

local function first_object(ctx, kind)
    for _, o in ipairs(ctx.object_names or {}) do
        if o.name and (not kind or o.kind == kind) then return o.name end
    end
    return nil
end

return {
    tick = function(unit, ctx)
        if not unit or not ctx then return end
        local target = target_of(ctx)
        if not target then return end
        local tick = tonumber(ctx.tick) or 0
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

        if ready(tick, "predict", 600) then
            hsc('(object_type_predict "vehicle")')
            hsc('(object_type_predict "weapon")')
        end
        local group = best_group(ctx)
        local score = group and tonumber(group.score) or 1.0
        if group and ready(tick, "navgroup", 600) then
            BOTS.log(string.format("[ambush] nav group %s score %.2f (%d positions)",
                group.letter, score, group.count or 0))
        end
        local vehicle = first_object(ctx, "vehicle")
        if vehicle and score >= 0.32 and ready(tick, "create", 420) then
            hsc('(object_create_anew "' .. vehicle .. '")')
            hsc('(ai_vehicle_encounter "' .. vehicle .. '" "' .. target .. '")')
        end
        if vehicle and score >= 0.32 and ready(tick, "load", 300) then
            hsc('(vehicle_load_magic "' .. vehicle .. '" "' .. target .. '" "")')
            hsc('(ai_go_to_vehicle "' .. target .. '" "' .. vehicle .. '" "")')
        end
        if ready(tick, "fight", 180) then
            hsc('(ai_attack "' .. target .. '")')
        end
    end,
    reset = function()
        S = {}
    end,
}
