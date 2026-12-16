-- 2_forge_squad_master.lua -- §158N: vehiculos, asientos y escuadra
-- NO define callbacks globales. Se registra en el guardia 0_forge_guard_master.

local BOTS = bots
local OPENCE = opence
local FORGE = FORGE_MASTER

local SEAT_CAP = 4           -- tope generico (Warthog); si el vehiculo/
local MAX_ASSIGN = 3         -- asiento no existe, el timeout lo libera
local ENTER_RANGE = 4.0
local VEHICLE_RANGE = 25.0
local CLAIM_TICKS = 90       -- si no entra en 90 ticks, libera y bloquea
local VEHICLE_BLACKLIST = 300
local FORMATION_EVERY = 15
local FORMATION_RADIUS = 6.5
local RESCUE_DIST = 38.0
local RESCUE_TICKS = 90
local RESCUE_COOLDOWN = 90

local state = {
    claims = {},       -- slot -> {vehicle, seat, expire, start}
    far = {},          -- slot -> intentos consecutivos lejos del humano
    formation_at = 0,
    ents = { tick = -999, list = {} }
}

local function null_handle(h)
    return h == nil or h == 0 or h >= 0xFFFF0000
end

local function log(msg)
    if type(BOTS.log) == "function" then pcall(BOTS.log, "[squad] " .. tostring(msg)) end
end

-- 1 solo barrido de entidades por tick (compartido por claims y asientos)
local function Entities(snapshot)
    local tick = snapshot.tick or 0
    if state.ents.tick ~= tick then
        state.ents.tick = tick
        state.ents.list = (type(OPENCE.get_entities) == "function" and OPENCE.get_entities()) or {}
    end
    return state.ents.list
end

local function Entity(snapshot, handle)
    for _, e in ipairs(Entities(snapshot)) do
        if e.handle == handle then return e end
    end
    return nil
end

local function OccupiedSeats(snapshot, vehicle_handle)
    local seats = {}
    for _, e in ipairs(Entities(snapshot)) do
        if e.kind == 0 and not null_handle(e.handle) and e.parent == vehicle_handle then
            local d = BOTS.get_unit_data and BOTS.get_unit_data(e.handle) or nil
            if d and d.seat_index and d.seat_index >= 0 then
                seats[d.seat_index] = e.handle
            end
        end
    end
    return seats
end

local function BotCount(snapshot)
    local n = 0
    for _ in pairs(snapshot.bots) do n = n + 1 end
    return n
end

local function Release(slot, tick, reason)
    local c = state.claims[slot]
    if not c then return end
    FORGE_MASTER_ClearGoal(slot)
    if not null_handle(c.vehicle) then
        FORGE_MASTER_Blacklist(slot, "veh:" .. tostring(c.vehicle), tick, VEHICLE_BLACKLIST)
    end
    state.claims[slot] = nil
    log("released bot " .. tostring(slot) .. " from vehicle (" .. tostring(reason) .. ") + 300t blacklist")
end

local function Tick(tick, snapshot)
    local human = snapshot.human
    if not human then return end
    local hd = human.data
    if not hd then return end

    -- 1) validar/renovar asignaciones existentes
    for slot, c in pairs(state.claims) do
        local bot = snapshot.bots[slot]
        if not bot then
            Release(slot, tick, "bot died")
        else
            local bd = bot.data
            local veh = Entity(snapshot, c.vehicle)
            local in_vehicle = not null_handle(bd.vehicle) and bd.vehicle == c.vehicle
            if in_vehicle and bd.seat_index ~= nil and bd.seat_index >= 0 then
                -- éxito: el motor puede haberlo sentado en otra plaza
                state.claims[slot] = nil
                FORGE_MASTER_ClearGoal(slot)
                log("bot " .. tostring(slot) .. " seated in vehicle seat " ..
                    tostring(bd.seat_index) .. " (wanted " .. tostring(c.seat) .. ")")
            elseif not veh or tick >= c.expire or
                   (not null_handle(bd.vehicle) and bd.vehicle ~= c.vehicle) then
                Release(slot, tick, not veh and "vehicle gone" or "timeout/other vehicle")
            elseif veh then
                local dx, dy = veh.x - bd.x, veh.y - bd.y
                if math.sqrt(dx * dx + dy * dy) > VEHICLE_RANGE then
                    Release(slot, tick, "too far")
                else
                    c.expire = tick + CLAIM_TICKS   -- renovar mientras siga acercandose
                end
            end
        end
    end

    -- 2) humano montado: asignar bots libres a plazas vacantes
    if not null_handle(hd.vehicle) then
        local veh = Entity(snapshot, hd.vehicle)
        if veh then
            local seats = OccupiedSeats(snapshot, hd.vehicle)
            local assigned = 0
            for _, c in pairs(state.claims) do
                if c.vehicle == hd.vehicle then assigned = assigned + 1 end
            end
            local candidates = {}
            for slot, bot in pairs(snapshot.bots) do
                if not state.claims[slot] and (bot.data.seat_index == nil or
                   bot.data.seat_index < 0) and
                   not FORGE_MASTER_Blacklisted(slot, "veh:" .. tostring(hd.vehicle), tick) then
                    local dx, dy = veh.x - bot.data.x, veh.y - bot.data.y
                    candidates[#candidates + 1] = { slot = slot, d = math.sqrt(dx * dx + dy * dy) }
                end
            end
            table.sort(candidates, function(a, b) return a.d < b.d end)

            local seat = 0
            while assigned < MAX_ASSIGN and seat < SEAT_CAP do
                if not seats[seat] then
                    local candidate = nil
                    for _, c in ipairs(candidates) do
                        if not state.claims[c.slot] then candidate = c break end
                    end
                    if not candidate then break end
                    if candidate.d <= VEHICLE_RANGE then
                        state.claims[candidate.slot] = {
                            vehicle = hd.vehicle, seat = seat,
                            expire = tick + CLAIM_TICKS, start = tick
                        }
                        FORGE_MASTER_SetGoal(candidate.slot, veh.x, veh.y, veh.z,
                                             true, "vehicle", tick)
                        assigned = assigned + 1
                        log("assigned bot " .. tostring(candidate.slot) .. " -> seat " ..
                            tostring(seat) .. " (" .. tostring(math.floor(candidate.d)) .. " u)")
                    else
                        break
                    end
                end
                seat = seat + 1
            end
            if assigned >= MAX_ASSIGN then
                -- los demás dejan de perseguir el vehículo
                for slot, bot in pairs(snapshot.bots) do
                    if not state.claims[slot] and FORGE_MASTER_HasGoal(slot, "vehicle") then
                        FORGE_MASTER_ClearGoal(slot)
                    end
                end
            end
        end
    else
        -- el humano bajó: ningún bot debe seguir persiguiendo
        for slot, c in pairs(state.claims) do Release(slot, tick, "human left vehicle") end
    end

    -- 3) formación básica solo si nadie más tiene meta
    -- audicion de batalla: romper la formacion, soltar vehiculos y acudir
    local graph = _G.OpenCE_NavGraph
    local alert = graph and graph.alert
    if alert and (tonumber(alert.tick) or -999) >= tick - 30 then
        local ax, ay, az = tonumber(alert.x) or 0, tonumber(alert.y) or 0, tonumber(alert.z) or 0
        local dx, dy, dz = ax - hd.x, ay - hd.y, az - hd.z
        if dx * dx + dy * dy + dz * dz <= 45.0 * 45.0 then
            for slot, c in pairs(state.claims) do Release(slot, tick, "battle alert") end
            for slot, bot in pairs(snapshot.bots) do
                local gx, gy, gz = ax, ay, az
                if type(graph.disperse) == "function" then
                    local p = graph.disperse(slot, { x = ax, y = ay, z = az })
                    if p then gx, gy, gz = p.x, p.y, p.z end
                end
                FORGE_MASTER_SetGoal(slot, gx, gy, gz, true, "alert", tick)
            end
        end
    end

    if tick - state.formation_at >= FORMATION_EVERY then
        state.formation_at = tick
        for slot, bot in pairs(snapshot.bots) do
            if not state.claims[slot] and not FORGE_MASTER_HasGoal(slot) and
               (bot.data.seat_index == nil or bot.data.seat_index < 0) then
                local angle = (slot * 2 * math.pi) / math.max(1, BotCount(snapshot))
                local gx = hd.x + math.cos(angle) * FORMATION_RADIUS
                local gy = hd.y + math.sin(angle) * FORMATION_RADIUS
                if type(graph.disperse) == "function" then
                    local p = graph.disperse(slot, { x = gx, y = gy, z = hd.z })
                    if p then gx, gy, gz = p.x, p.y, p.z end
                end
                FORGE_MASTER_SetGoal(slot, gx, gy, hd.z, false, "formation", tick)
            end
        end
    end

    -- 4) rescate anti-atasco detrás del humano
    for slot, bot in pairs(snapshot.bots) do
        local dx, dy = bot.data.x - hd.x, bot.data.y - hd.y
        local d = math.sqrt(dx * dx + dy * dy)
        if d > RESCUE_DIST then
            state.far[slot] = (state.far[slot] or 0) + 5   -- 90/5 = 18 ticks reales
            if state.far[slot] >= RESCUE_TICKS and
               FORGE_MASTER_CooldownReady(slot, "rescue", tick) then
                local a = (slot * 1.7) % (2 * math.pi)
                local ok = pcall(BOTS.set_unit_pos, bot.unit,
                    hd.x - math.cos(a) * 4.0, hd.y - math.sin(a) * 4.0, hd.z + 0.2)
                if ok then
                    FORGE_MASTER_SetCooldown(slot, "rescue", tick, RESCUE_COOLDOWN)
                    FORGE_MASTER_ClearGoal(slot)
                    log("rescued bot " .. tostring(slot) .. " behind human")
                end
                state.far[slot] = 0
            end
        else
            state.far[slot] = 0
        end
    end
end

local function Think(bot_index, player_slot, unit_handle, snapshot)
    local c = state.claims[bot_index]
    if not c then return nil end
    local bot = snapshot.bots[bot_index]
    if not bot or not snapshot.human or unit_handle == snapshot.human.unit then return nil end
    local veh = Entity(snapshot, c.vehicle)
    if not veh then
        Release(bot_index, snapshot.tick or 0, "vehicle gone (think)")
        return nil
    end
    local dx, dy = veh.x - bot.data.x, veh.y - bot.data.y
    if math.sqrt(dx * dx + dy * dy) <= ENTER_RANGE then
        return { action = true }   -- el motor sienta al bot al pisar el vehículo
    end
    return nil
end

local function Reset()
    state = { claims = {}, far = {}, formation_at = 0, ents = { tick = -999, list = {} } }
end

if type(FORGE) == "table" and type(FORGE_MASTER_RegisterSquad) == "function" then
    FORGE_MASTER_RegisterSquad({ tick = Tick, think = Think, reset = Reset })
    BOTS.log("[squad] registered in guard (claim " .. CLAIM_TICKS ..
             "t, blacklist " .. VEHICLE_BLACKLIST .. "t)")
end
