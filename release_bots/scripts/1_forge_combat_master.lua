-- 1_forge_combat_master.lua -- §158N: armas, distancia y recogida inteligente
-- NO define callbacks globales. Se registra en el guardia 0_forge_guard_master.

local BOTS = bots
local OPENCE = opence
local FORGE = FORGE_MASTER

local SWITCH_COOLDOWN = 90   -- >= 60 ticks (histéresis)
local HYSTERESIS = 60        -- ticks que la misma arma debe ser preferida
local PICKUP_RANGE = 30.0
local PICKUP_ACTION_RANGE = 3.0
local PICKUP_TIMEOUT = 75
local PICKUP_BLACKLIST = 300

local state = { switch = {}, pickup = {}, nearest = {}, scan = {}, inventory = {},
                ents = { tick = -999, list = {} }, pickup_scan = {} }

local function null_handle(h)
    return h == nil or h == 0 or h >= 0xFFFF0000
end

-- 1 solo barrido de entidades por tick (lo comparten distancia y pickup)
local function Entities(snapshot)
    local tick = snapshot.tick or 0
    if state.ents.tick ~= tick then
        state.ents.tick = tick
        state.ents.list = (type(OPENCE.get_entities) == "function" and OPENCE.get_entities()) or {}
    end
    return state.ents.list
end

local function tick_expired(start, tick)
    return tick - start >= PICKUP_TIMEOUT
end

local function log(msg)
    if type(BOTS.log) == "function" then pcall(BOTS.log, "[combat] " .. tostring(msg)) end
end

-- Clasificación heurística: sin tags por nombre, el tamaño del cargador +
-- reserva distingue armas de precisión (pocas balas) de automáticas (muchas).
local function WeaponRole(info)
    if type(info) ~= "table" then return "none" end
    if info.overheated then return "hot" end
    local total = (tonumber(info.ammo) or 0) + (tonumber(info.reserve) or 0)
    if total <= 40 then return "precision" end
    return "auto"
end

-- §159D: el gatillo solo se permite con un enemigo vivo valido, con linea de
-- tiro limpia y sin el humano delante. Se exporta (FORGE_COMBAT_CanFire) para
-- que el guardia lo aplique a CUALQUIER script que devuelva fire=1.
local function SegmentDistance(px, py, ax, ay, bx, by)
    local ex, ey = bx - ax, by - ay
    local len2 = ex * ex + ey * ey
    if len2 <= 0.0001 then return 999 end
    local t = ((px - ax) * ex + (py - ay) * ey) / len2
    if t <= 0 then t = 0 elseif t > 1 then t = 1 end
    local nx, ny = px - (ax + ex * t), py - (ay + ey * t)
    return math.sqrt(nx * nx + ny * ny)
end

local function CanFire(bot_index, unit_handle, snapshot)
    snapshot = snapshot or {}
    local human = snapshot.human
    local bot = (snapshot.bots or {})[bot_index]
    if not bot or not bot.data or not human then return false end
    if unit_handle == human.unit then return false end
    local health = tonumber(bot.data.health) or 1
    if health <= 0 then return false end

    local best, enemy = 999, nil
    for _, e in ipairs(Entities(snapshot)) do
        if e.kind == 0 and not null_handle(e.handle) and e.handle ~= unit_handle and
           e.handle ~= human.unit and e.team ~= bot.data.team then
            local dx, dy = e.x - bot.data.x, e.y - bot.data.y
            local d = math.sqrt(dx * dx + dy * dy)
            if d > 0.5 and d < 35.0 and d < best then best, enemy = d, e end
        end
    end
    if not enemy then return false end

    -- (b) linea de tiro limpia hacia el enemigo
    if type(OPENCE.los_clear) == "function" then
        local eye_z = bot.data.z + 0.6
        local ok = OPENCE.los_clear(bot.data.x, bot.data.y, eye_z,
                                    enemy.x, enemy.y, enemy.z + 0.5, unit_handle)
        if not ok then return false end
    end

    -- (c) el humano no puede estar en el corredor bot -> enemigo
    local human_dist = math.sqrt((human.x - bot.data.x) ^ 2 + (human.y - bot.data.y) ^ 2)
    local corridor = SegmentDistance(human.x, human.y, bot.data.x, bot.data.y, enemy.x, enemy.y)
    if corridor < 1.5 and human_dist <= best then return false end
    return true
end

FORGE_COMBAT_CanFire = CanFire

local function NearestEnemy(snapshot, bot)
    local best = 999
    local human = snapshot.human
    for _, e in ipairs(Entities(snapshot)) do
        if e.kind == 0 and not null_handle(e.handle) and e.handle ~= bot.unit and
           (not human or e.handle ~= human.unit) and e.team ~= bot.data.team then
            local dx, dy = e.x - bot.data.x, e.y - bot.data.y
            local d = math.sqrt(dx * dx + dy * dy)
            if d < best then best = d end
        end
    end
    return best
end

local function ReadInventory(bot)
    if type(BOTS.get_inventory) ~= "function" then return nil end
    local ok, inv = pcall(BOTS.get_inventory, bot.ref)
    if not ok or type(inv) ~= "table" then return nil end
    return inv
end

local function Usable(handle)
    if type(BOTS.get_weapon_info) ~= "function" then return nil end
    local ok, info = pcall(BOTS.get_weapon_info, handle)
    if not ok or type(info) ~= "table" then return nil end
    if info.overheated then return nil end
    if (tonumber(info.ammo) or 0) + (tonumber(info.reserve) or 0) <= 0 then return nil end
    return info
end

local function ChooseSlot(inv, dist)
    if not inv then return nil end
    local wanted = (dist > 18) and "precision" or "auto"
    local best, best_key = nil, -1
    for _, w in ipairs(inv) do
        local info = Usable(w.handle)
        if info then
            local role = WeaponRole(info)
            local key = (role == wanted and 10 or 0) +
                        math.min(9, (tonumber(info.ammo) or 0) + (tonumber(info.reserve) or 0)) / 10
            if key > best_key then best, best_key = w, key end
        end
    end
    -- si no hay arma del tipo deseado, usar cualquier arma util
    if not best then
        for _, w in ipairs(inv) do
            if Usable(w.handle) then best = w break end
        end
    end
    return best
end

local function Tick(tick, snapshot)
    local human = snapshot.human
    if not human then return end
    for slot, bot in pairs(snapshot.bots) do
        -- distancia al enemigo: 1 escaneo cada 10 ticks por bot
        if not state.scan[slot] or tick - state.scan[slot] >= 10 then
            state.scan[slot] = tick
            state.nearest[slot] = NearestEnemy(snapshot, bot)
        end
        local dist = state.nearest[slot] or 999
        -- audicion de batalla: un disparo/alerta lejana rompe la histeresis
        local graph = _G.OpenCE_NavGraph
        local alert = graph and graph.alert
        local alerted = false
        if alert and (tonumber(alert.tick) or -999) >= tick - 30 then
            local ax, ay, az = tonumber(alert.x) or 0, tonumber(alert.y) or 0, tonumber(alert.z) or 0
            local dx, dy, dz = (tonumber(bot.x) or 0) - ax, (tonumber(bot.y) or 0) - ay, (tonumber(bot.z) or 0) - az
            if dx * dx + dy * dy + dz * dz <= 45.0 * 45.0 then
                alerted = true
                dist = math.min(dist, 20.0)
            end
        end

        local inv = ReadInventory(bot)
        state.inventory[slot] = inv
        if inv then
            -- §158Q: decir claramente cuando no hay nada que alternar
            local usable = 0
            for _, w in ipairs(inv) do
                if Usable(w.handle) then usable = usable + 1 end
            end
            if usable <= 1 and FORGE_MASTER_CooldownReady(slot, "one_weapon", tick) then
                FORGE_MASTER_SetCooldown(slot, "one_weapon", tick, 600)
                log("bot " .. tostring(slot) .. " has 1 weapon (no alternation)")
            end
            local choice = ChooseSlot(inv, dist)
            if choice and not choice.active then
                local sw = state.switch[slot] or { handle = choice.handle, since = tick }
                if sw.handle ~= choice.handle then sw = { handle = choice.handle, since = tick } end
                state.switch[slot] = sw
                if tick - sw.since >= (alerted and 5 or HYSTERESIS) and
                   FORGE_MASTER_CooldownReady(slot, "weapon", tick) then
                    local ok, res = pcall(BOTS.equip_weapon, bot.ref, choice.handle)
                    if ok and res then
                        FORGE_MASTER_SetCooldown(slot, "weapon", tick, SWITCH_COOLDOWN)
                        log("bot " .. tostring(slot) .. " switched to slot " ..
                            tostring(choice.slot) .. " (" ..
                            tostring(WeaponRole(Usable(choice.handle))) .. ", dist " ..
                            tostring(math.floor(dist)) .. ")")
                    end
                end
            else
                state.switch[slot] = nil
            end
        end
    end
end

local function Think(bot_index, player_slot, unit_handle, snapshot)
    local human = snapshot.human
    local bot = snapshot.bots[bot_index]
    if not bot or not human or unit_handle == human.unit then return nil end
    local tick = snapshot.tick or 0

    -- recogida: decidir objetivo y avanzar hacia el arma con meta prioritaria
    local p = state.pickup[bot_index]

    -- 1) si ya tenemos un intento, verificar resultado / timeout
    if p then
        local inv = state.inventory[bot_index]
        local got = false
        if inv then
            for _, w in ipairs(inv) do
                if w.handle == p.handle then got = true break end
            end
        end
        local exists = false
        for _, e in ipairs(Entities(snapshot)) do
            if e.kind == 2 and e.handle == p.handle then exists = true break end
        end
        if got then
            state.pickup[bot_index] = nil
            FORGE_MASTER_ClearGoal(bot_index)
            log("bot " .. tostring(bot_index) .. " picked up weapon")
            return nil
        end
        if not exists or tick_expired(p.start, tick) then
            FORGE_MASTER_Blacklist(bot_index, "weapon:" .. tostring(p.handle), p.start,
                                   PICKUP_BLACKLIST)
            state.pickup[bot_index] = nil
            FORGE_MASTER_ClearGoal(bot_index)
            log("bot " .. tostring(bot_index) .. " weapon pickup timed out -> blacklist 300t")
            return nil
        end
        local dx, dy = p.x - bot.data.x, p.y - bot.data.y
        local d = math.sqrt(dx * dx + dy * dy)
        if d <= PICKUP_ACTION_RANGE then
            return { action = true }   -- el motor recoge al pisar el arma
        end
        return nil
    end

    -- 2) seleccionar un arma suelta cercana (1 decision cada 30 ticks POR BOT)
    if tick - (state.pickup_scan[bot_index] or -999) < 30 then return nil end
    state.pickup_scan[bot_index] = tick
    if not FORGE_MASTER_CooldownReady(bot_index, "pickup_scan", tick) then return nil end
    FORGE_MASTER_SetCooldown(bot_index, "pickup_scan", tick, 30)

    local inv = state.inventory[bot_index]
    local current_total = 0
    if inv and inv.current then
        for _, w in ipairs(inv) do
            if w.active then
                local info = Usable(w.handle)
                if info then current_total = (info.ammo or 0) + (info.reserve or 0) end
            end
        end
    end
    local need = current_total <= 8   -- poca munición / sin arma util

    local best, best_score = nil, 0
    for _, e in ipairs(Entities(snapshot)) do
        if e.kind == 2 and not null_handle(e.handle) and not null_handle(e.parent) and
           e.handle ~= bot.unit then
            if not FORGE_MASTER_Blacklisted(bot_index, "weapon:" .. tostring(e.handle), tick) then
                local dx, dy = e.x - bot.data.x, e.y - bot.data.y
                local d = math.sqrt(dx * dx + dy * dy)
                if d <= PICKUP_RANGE then
                    local info = Usable(e.handle)
                    if info then
                        local total = (info.ammo or 0) + (info.reserve or 0)
                        local score = total - d * 2 + (need and 25 or 0)
                        if score > best_score then best, best_score = e, score end
                    end
                end
            end
        end
    end
    if best then
        state.pickup[bot_index] = {
            handle = best.handle, x = best.x, y = best.y, z = best.z, start = tick
        }
        FORGE_MASTER_SetGoal(bot_index, best.x, best.y, best.z, true, "pickup", tick)
        log("bot " .. tostring(bot_index) .. " -> weapon " ..
            tostring(string.format("0x%08X", best.handle)) .. " (" ..
            tostring(math.floor(best_score)) .. " pts)")
    end
    return nil
end

local function Reset()
    state = { switch = {}, pickup = {}, nearest = {}, scan = {}, inventory = {},
              ents = { tick = -999, list = {} }, pickup_scan = {} }
end

if type(FORGE) == "table" and type(FORGE_MASTER_RegisterCombat) == "function" then
    FORGE_MASTER_RegisterCombat({ tick = Tick, think = Think, reset = Reset })
    BOTS.log("[combat] registered in guard (switch cd " .. SWITCH_COOLDOWN ..
             "t, pickup timeout " .. PICKUP_TIMEOUT .. "t)")
end
