--[[
  vip_escort.lua -- Escolta cerrada del VIP (F8 -> [ON] para activar)

  El VIP es el jugador humano. Los bots aliados se reparten en 360 grados
  a 3.5-5.5 u del VIP (alternando radios) y mantienen el anillo. Si cualquier
  enemigo (equipo distinto) se acerca a < 18 u del VIP, todos los escoltas
  lo encaran y disparan; a < 3.5 u del enemigo usan melee. Al apagar ([OFF])
  se liberan las metas y se devuelve el control normal.
--]]

local vip_unit = nil
local vip_team = 0

local function find_vip()
    local players = bots.get_players()
    for i = 1, #players do
        local p = players[i]
        if p.human and p.unit and p.unit ~= 0 then return p end
    end
    return nil
end

function on_map_load(map_name)
    vip_unit = nil
    bots.log("vip_escort: map " .. tostring(map_name))
end

function on_tick(tick)
    if tick % 10 ~= 0 then return end

    local vip = find_vip()
    if not vip then return end
    local data = bots.get_unit_data(vip.unit)
    if not data then return end
    vip_unit = vip.unit
    vip_team = vip.team or 0

    local players = bots.get_players()
    local slot = 0
    local count = math.max(1, bots.count())
    for i = 1, #players do
        local p = players[i]
        if not p.human and p.unit and p.unit ~= 0 then
            bots.set_bot_team(slot, vip_team)
            local angle = (slot * (2 * math.pi)) / count
            local radius = 3.5 + (slot % 2) * 2.0
            local gx = data.x + math.cos(angle) * radius
            local gy = data.y + math.sin(angle) * radius
            bots.set_goal(slot, gx, gy, data.z, true)
            slot = slot + 1
        end
    end
end

function on_bot_think(bot_index, player_slot, unit_handle)
    if not vip_unit then return nil end
    local bot = bots.get_unit_data(unit_handle)
    local vip = bots.get_unit_data(vip_unit)
    if not bot or not vip then return nil end

    -- nearest threat to the VIP, not to the escort
    local best, best_dist = nil, 18.0
    local players = bots.get_players()
    for i = 1, #players do
        local p = players[i]
        if p.unit and p.unit ~= 0 and p.team and p.team ~= vip_team then
            local d = bots.get_unit_data(p.unit)
            if d then
                local dx, dy, dz = d.x - vip.x, d.y - vip.y, d.z - vip.z
                local dist = math.sqrt(dx * dx + dy * dy + dz * dz)
                if dist < best_dist then best, best_dist = d, dist end
            end
        end
    end

    if best then
        local dx, dy, dz = best.x - bot.x, best.y - bot.y, best.z - bot.z
        local flat = math.sqrt(dx * dx + dy * dy)
        if flat < 0.001 then flat = 1.0 end
        local yaw = math.atan2(dy, dx)
        local pitch = math.atan2(dz, flat)
        local dist = math.sqrt(dx * dx + dy * dy + dz * dz)
        if dist < 3.5 then
            return { move_x = 0.0, move_y = 0.0, yaw = yaw, pitch = pitch, action = 1 }
        end
        return { move_x = 0.0, move_y = 0.0, yaw = yaw, pitch = pitch, fire = 1 }
    end

    -- no threat: face away from the VIP and hold the ring
    local dx, dy, dz = bot.x - vip.x, bot.y - vip.y, bot.z - vip.z
    local flat = math.sqrt(dx * dx + dy * dy)
    if flat < 0.001 then flat = 1.0 end
    local yaw = math.atan2(dy, dx)
    local pitch = math.atan2(dz, flat)
    local ring = math.sqrt(dx * dx + dy * dy)
    if ring > 5.5 then
        return { move_x = -1.0, move_y = 0.0, yaw = yaw, pitch = pitch }
    end
    return { move_x = 0.0, move_y = 0.0, yaw = yaw, pitch = pitch }
end

function on_disable()
    local vip = find_vip()
    local data = vip and bots.get_unit_data(vip.unit) or nil
    if data then
        local players = bots.get_players()
        local slot = 0
        for i = 1, #players do
            local p = players[i]
            if not p.human and p.unit and p.unit ~= 0 then
                bots.set_goal(slot, data.x, data.y, data.z, false)
                slot = slot + 1
            end
        end
    end
    vip_unit = nil
    bots.say("VIP escort: disabled, formation released")
end
