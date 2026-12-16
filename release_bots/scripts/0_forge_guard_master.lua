-- 0_forge_guard_master.lua -- §158N: guardia, ciclo de vida, arbitraje y tactica
-- UNICO script que define los callbacks globales (on_map_load / on_tick /
-- on_bot_think / on_disable). Los demas modulos se registran aqui y nunca
-- redefinen esas globales. Todo arranca [OFF] desde F8.
--
-- Solo usa las tablas reales `bots` y `opence`. Sin SAPP, sin Chimera, sin
--execute_command, sin sig_scan. Nada se ejecuta con el mapa cargandose.

local BOTS = bots
local OPENCE = opence
local MAX_SLOTS = 32

local function null_handle(h)
    return h == nil or h == 0 or h >= 0xFFFF0000
end

local function log(msg)
    if BOTS and type(BOTS.log) == "function" then
        pcall(BOTS.log, "[master] " .. tostring(msg))
    end
end

local M = {
    modules = { combat = {}, squad = {}, tactics = {} },
    goals = {},          -- slot -> {x,y,z,override,owner,expires}
    claims = {},         -- slot -> {vehicle,seat,expire}
    blacklist = {},      -- slot -> {[key] = tick_hasta}
    cooldown = {},       -- slot -> {[name] = tick_hasta}
    sprint = {},         -- slot -> {bursts, rest_until, duration}
    evade = {},          -- slot -> tick_hasta
    snapshot = { tick = -999, human = nil, bots = {} },
    map = "",
    ready = false,
    version = 1
}

FORGE_MASTER = M   -- los hijos registran aqui

function FORGE_MASTER_RegisterCombat(module)
    if type(module) == "table" then table.insert(M.modules.combat, module) end
end
function FORGE_MASTER_RegisterSquad(module)
    if type(module) == "table" then table.insert(M.modules.squad, module) end
end
-- §158Q: modulo tactico (firing spots, cobertura, salto, leash). Se despacha
-- despues de combate y escuadra, con la prioridad mas baja.
function FORGE_MASTER_RegisterTactics(module)
    if type(module) == "table" then table.insert(M.modules.tactics, module) end
end

local function Gate()
    if type(OPENCE) ~= "table" or type(OPENCE.map_ready) ~= "function" then
        return false
    end
    if not OPENCE.map_ready() then return false end
    local name = (type(OPENCE.get_map_name) == "function" and OPENCE.get_map_name()) or ""
    return name ~= ""
end

local function ResolveHuman()
    local players = (type(BOTS.get_players) == "function" and BOTS.get_players()) or {}
    for _, p in ipairs(players) do
        if p.human and not null_handle(p.unit) then
            local d = BOTS.get_unit_data and BOTS.get_unit_data(p.unit) or nil
            if d and (d.health or 0) > 0 then
                return { index = p.index, unit = p.unit, slot = p.index, data = d }
            end
        end
    end
    return nil
end

local function ResolveBots(human)
    local out = {}
    local players = (type(BOTS.get_players) == "function" and BOTS.get_players()) or {}
    for _, p in ipairs(players) do
        if not p.human and not null_handle(p.unit) and p.unit ~= human.unit then
            local d = BOTS.get_unit_data and BOTS.get_unit_data(p.unit) or nil
            if d and (d.health or 0) > 0 then
                local slot = p.index
                if slot >= 0 and slot < MAX_SLOTS then
                    out[slot] = { slot = slot, ref = p.index, unit = p.unit, data = d }
                end
            end
        end
    end
    -- unidades puras de campana (sin player_datum)
    local ents = (type(OPENCE.get_entities) == "function" and OPENCE.get_entities()) or {}
    for _, e in ipairs(ents) do
        if e.kind == 0 and not null_handle(e.handle) and e.handle ~= human.unit then
            local slot = e.slot
            if slot and slot >= 0 and slot < MAX_SLOTS and not out[slot] then
                local d = BOTS.get_unit_data and BOTS.get_unit_data(e.handle) or nil
                if d and (d.health or 0) > 0 then
                    out[slot] = { slot = slot, ref = e.handle, unit = e.handle, data = d }
                end
            end
        end
    end
    return out
end

local function Refresh(tick)
    if tick - M.snapshot.tick < 5 and M.snapshot.human then return end
    M.snapshot.tick = tick
    local human = ResolveHuman()
    M.snapshot.human = human
    M.snapshot.bots = human and ResolveBots(human) or {}
end

-- Arbitraje de metas: un solo dueno por slot, prioridad y renovation antes
-- de los 300 ticks en que bots.set_goal expira.
local PRIORITY = { formation = 0, combat = 1, pickup = 2, vehicle = 3 }
function FORGE_MASTER_SetGoal(slot, x, y, z, override, owner, tick)
    if not slot or slot < 0 or slot >= MAX_SLOTS then return false end
    if not Gate() then return false end
    local human = M.snapshot.human
    if human and (slot == human.slot) then return false end   -- nunca al humano
    local cur = M.goals[slot]
    local p = PRIORITY[owner] or 1
    if cur and (PRIORITY[cur.owner] or 1) > p and cur.expires > tick then
        return false
    end
    M.goals[slot] = {
        x = x, y = y, z = z, override = override and true or false,
        owner = owner, expires = tick + 240
    }
    if BOTS.set_goal then BOTS.set_goal(slot, x, y, z, override and true or false) end
    return true
end

function FORGE_MASTER_ClearGoal(slot)
    if M.goals[slot] then
        M.goals[slot] = nil
        local human = M.snapshot.human
        if not (human and slot == human.slot) and OPENCE.clear_bot_nav_goal then
            OPENCE.clear_bot_nav_goal(slot)
        end
    end
end

function FORGE_MASTER_HasGoal(slot, owner)
    local g = M.goals[slot]
    return g ~= nil and (owner == nil or g.owner == owner)
end

function FORGE_MASTER_CooldownReady(slot, name, tick)
    local t = M.cooldown[slot]
    return not t or not t[name] or t[name] <= tick
end
function FORGE_MASTER_SetCooldown(slot, name, tick, duration)
    M.cooldown[slot] = M.cooldown[slot] or {}
    M.cooldown[slot][name] = tick + duration
end
function FORGE_MASTER_Blacklisted(slot, key, tick)
    local b = M.blacklist[slot]
    return b ~= nil and b[key] ~= nil and b[key] > tick
end
function FORGE_MASTER_Blacklist(slot, key, tick, duration)
    M.blacklist[slot] = M.blacklist[slot] or {}
    M.blacklist[slot][key] = tick + duration
end

local function CleanSlot(slot)
    M.goals[slot] = nil
    M.claims[slot] = nil
    M.cooldown[slot] = nil
    M.blacklist[slot] = nil
    M.sprint[slot] = nil
    M.evade[slot] = nil
    if OPENCE.clear_bot_nav_goal then OPENCE.clear_bot_nav_goal(slot) end
end

local function ResetAll()
    for slot = 0, MAX_SLOTS - 1 do CleanSlot(slot) end
    M.snapshot = { tick = -999, human = nil, bots = {} }
    M.version = M.version + 1
    for _, group in pairs(M.modules) do
        for _, mod in ipairs(group) do
            if type(mod.reset) == "function" then pcall(mod.reset) end
        end
    end
end

-- ---------------- mejoras propias de la guardia ----------------
local function Tactical(tick, bot)
    local out = {}
    local d = bot.data
    local sl = bot.slot
    local g = M.goals[sl]
    local sp = M.sprint[sl] or { bursts = 0, rest_until = 0, duration = 0 }

    -- reaccion a colisiones del sensor: esquivo corto, sin saltos en bucle
    if type(OPENCE.get_collisions) == "function" then
        local ev = OPENCE.get_collisions() or {}
        for _, e in ipairs(ev) do
            if e.slot == sl then M.evade[sl] = tick + 20 end
        end
    end
    if M.evade[sl] and M.evade[sl] > tick then
        out.move_y = ((sl % 2 == 0) and 0.6 or -0.6)
    end

    -- sprint tactico con cooldown y fatiga (cerrar distancia, no abusar)
    local target = nil
    if g then target = g
    elseif d then target = nil end
    local dist = 0
    if target then
        local dx, dy = target.x - d.x, target.y - d.y
        dist = math.sqrt(dx * dx + dy * dy)
    end
    if sp.duration > 0 then
        sp.duration = sp.duration - 1
        out.move_x = 1.0
        out.move_y = 0
    elseif dist > 12 and (d.stuck == false or d.stuck == nil) and
           (d.seat_index == nil or d.seat_index < 0) and
           tick >= (sp.rest_until or 0) and FORGE_MASTER_CooldownReady(sl, "sprint", tick) then
        sp.duration = 12
        sp.bursts = (sp.bursts or 0) + 1
        FORGE_MASTER_SetCooldown(sl, "sprint", tick, 180)
        if sp.bursts >= 3 then
            sp.rest_until = tick + 300   -- fatiga
            sp.bursts = 0
        end
        log("sprint bot " .. tostring(sl) .. " -> " .. tostring(math.floor(dist)) .. " u")
    end
    M.sprint[sl] = sp

    -- limpieza de metas inalcanzables (sin progreso en 60 ticks)
    if g then
        M.goals[sl].last_x = M.goals[sl].last_x or d.x
        M.goals[sl].last_y = M.goals[sl].last_y or d.y
        M.goals[sl].still = M.goals[sl].still or 0
        local moved = math.sqrt((d.x - M.goals[sl].last_x)^2 + (d.y - M.goals[sl].last_y)^2)
        if moved < 1.0 then
            M.goals[sl].still = M.goals[sl].still + 5
        else
            M.goals[sl].still = 0
            M.goals[sl].last_x, M.goals[sl].last_y = d.x, d.y
        end
        if M.goals[sl].still >= 60 then
            FORGE_MASTER_Blacklist(sl, "goal:" .. tostring(math.floor(g.x)) .. "," ..
                tostring(math.floor(g.y)), tick, 300)
            FORGE_MASTER_ClearGoal(sl)
            log("unreachable goal cleared for bot " .. tostring(sl))
        end
    end
    return out
end

local function Merge(into, extra, allow_move)
    if type(extra) ~= "table" then return into end
    for _, k in ipairs({ "yaw", "pitch", "fire", "jump", "action" }) do
        if extra[k] ~= nil then into[k] = extra[k] end
    end
    if allow_move ~= false then
        if extra.move_x ~= nil then into.move_x = extra.move_x end
        if extra.move_y ~= nil then into.move_y = extra.move_y end
    end
    return into
end

local function Dispatch(list, ...)
    local result = {}
    for _, mod in ipairs(list) do
        if type(mod.think) == "function" then
            local ok, extra = pcall(mod.think, ...)
            if ok then Merge(result, extra) end
        end
    end
    return result
end

-- ---------------- callbacks globales (los unicos) ----------------
local GuardTick, GuardThink, GuardMapLoad, GuardDisable

GuardMapLoad = function(name)
    if M.chaining_map_load then return end
    M.chaining_map_load = true
    M.map = name or ""
    M.ready = false
    ResetAll()
    local chained = M.chained and M.chained.map_load
    if type(chained) == "function" and chained ~= GuardMapLoad then
        pcall(chained, name)
    end
    M.chaining_map_load = false
    log("map load: " .. tostring(M.map))
end
_G.on_map_load = GuardMapLoad

GuardTick = function(tick)
    if not Gate() then return end             -- §158B/C: mapa a medias = inert
    M.ready = true
    Refresh(tick)

    local human = M.snapshot.human
    if not human then return end             -- sin humano valido = inerte

    -- renewal de metas antes de los 300 ticks y limpieza de bots muertos
    local alive = {}
    for slot, bot in pairs(M.snapshot.bots) do
        alive[slot] = true
        local g = M.goals[slot]
        if g then
            if tick >= g.expires - 60 then
                if BOTS.set_goal then
                    BOTS.set_goal(slot, g.x, g.y, g.z, g.override and true or false)
                end
                g.expires = tick + 240
            end
        end
    end
    for slot = 0, MAX_SLOTS - 1 do
        if not alive[slot] and (M.goals[slot] or M.claims[slot]) then CleanSlot(slot) end
    end

    for _, mod in ipairs(M.modules.combat) do
        if type(mod.tick) == "function" then pcall(mod.tick, tick, M.snapshot) end
    end
    for _, mod in ipairs(M.modules.squad) do
        if type(mod.tick) == "function" then pcall(mod.tick, tick, M.snapshot) end
    end
    for _, mod in ipairs(M.modules.tactics) do
        if type(mod.tick) == "function" then pcall(mod.tick, tick, M.snapshot) end
    end

end
M.chained = { tick = nil, map_load = nil }
_G.chained_on_tick = nil
local GuardDispatch = function(tick)
    local chained = M.chained and M.chained.tick
    if type(chained) == "function" and chained ~= GuardTick then
        pcall(chained, tick)   -- siempre primero, aunque la guardia este inerte
    end
    GuardTick(tick)
end
_G.on_tick = GuardDispatch

GuardThink = function(bot_index, player_slot, unit_handle)
    if not Gate() or not M.ready then return nil end
    local human = M.snapshot.human
    if not human then return nil end
    if unit_handle == human.unit or player_slot == human.slot then return nil end

    local slot = bot_index
    local bot = M.snapshot.bots[slot]
    if not bot then return nil end

    local out = Merge({}, Tactical(M.snapshot.tick, bot))
    local combat = Dispatch(M.modules.combat, bot_index, player_slot, unit_handle, M.snapshot)
    Merge(out, combat, true)
    local squad = Dispatch(M.modules.squad, bot_index, player_slot, unit_handle, M.snapshot)
    Merge(out, squad, true)  -- el escuadra solo escribe move cuando tiene prioridad
    local tactics = Dispatch(M.modules.tactics, bot_index, player_slot, unit_handle, M.snapshot)
    Merge(out, tactics)      -- la tactica rellena huecos, no pisa combate/escuadra

    -- acotar valores: nunca mandar una order fuera del rango del control
    if out.move_x ~= nil then out.move_x = math.max(-1, math.min(1, out.move_x)) end
    if out.move_y ~= nil then out.move_y = math.max(-1, math.min(1, out.move_y)) end
    if out.fire and not out.yaw then out.fire = false end
    -- §159D: ningun script dispara sin enemigo valido, con LOS y sin el
    -- humano en el corredor de tiro (el C++ lo vuelve a comprobar)
    if out.fire and (type(_G.FORGE_COMBAT_CanFire) ~= "function" or
                     not _G.FORGE_COMBAT_CanFire(bot_index, unit_handle, M.snapshot)) then
        out.fire = false
    end
    return out
end
_G.on_bot_think = GuardThink

GuardDisable = function()
    ResetAll()
    log("disabled: state restored")
end
_G.on_disable = GuardDisable

-- Re-assert: si otro script cargado despues pisa las globales, las recuperamos.
-- Las coroutines corren aunque nuestro on_tick haya sido sobrescrito (§58).
if type(BOTS.spawn) == "function" then
    pcall(BOTS.spawn, function()
        BOTS.wait_ticks(30)
        for _ = 1, 24 do
            if _G.on_tick ~= GuardDispatch then
                -- §158Q: cooperativo: el on_tick ajeno se adopta (no se pierde)
                if type(_G.on_tick) == "function" then
                    M.chained.tick = _G.on_tick
                    _G.chained_on_tick = _G.on_tick
                    log("on_tick chained from another script")
                end
                _G.on_tick = GuardDispatch
            end
            if _G.on_bot_think ~= GuardThink then
                _G.on_bot_think = GuardThink
                log("on_bot_think reclaimed from another script")
            end
            if _G.on_map_load ~= GuardMapLoad then
                if type(_G.on_map_load) == "function" then
                    M.chained.map_load = _G.on_map_load
                end
                _G.on_map_load = GuardMapLoad
            end
            if _G.on_disable ~= GuardDisable then
                _G.on_disable = GuardDisable
            end
            BOTS.wait_ticks(300)
        end
    end)
end

log("guard ready (modules registran con FORGE_MASTER_RegisterCombat/Squad)")
