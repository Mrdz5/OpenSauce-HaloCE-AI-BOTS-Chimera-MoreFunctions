--[[
  squad_hold_position.lua -- "Zona a Defender" (F8 -> [ON] para activar)

  Al activarse fija la posicion actual del jugador humano como centro de la
  zona y reparte los bots aliados por un circulo de 8 u (360/slots). Todos
  patrullan su punto y no se alejan mas de 10 u del centro; al volver dentro
  vuelven a su punto. Si un enemigo esta a < 18 u del centro lo encaran y
  disparan; a < 3.5 u usan melee. Al apagar ([OFF]) se llama a on_disable
  y se liberan las metas (se devuelve al humano sin override de combate).
--]]

local zone = nil
local last_tick = -1

local function find_human()
    local players = bots.get_players()
    for i = 1, #players do
        local p = players[i]
        if p.human and p.unit and p.unit ~= 0 then
            return p
        end
    end
    return nil
end

function on_map_load(map_name)
    zone = nil
    last_tick = -1
    bots.log("squad_hold_position: map " .. tostring(map_name))
end

function on_tick(tick)
    if tick % 10 ~= 0 then return end

    local human = find_human()
    if not human then return end
    local human_data = bots.get_unit_data(human.unit)
    if not human_data then return end

    if not zone then
        zone = { x = human_data.x, y = human_data.y, z = human_data.z, team = human.team or 0 }
        bots.say("Hold position: defending this spot (radius 8 u)")
    end

    local players = bots.get_players()
    local slot = 0
    for i = 1, #players do
        local p = players[i]
        if not p.human and p.unit and p.unit ~= 0 then
            -- keep every bot allied with the VIP
            bots.set_bot_team(slot, human.team or 0)
            local angle = (slot * (2 * math.pi)) / math.max(1, bots.count())
            local gx = zone.x + math.cos(angle) * 8.0
            local gy = zone.y + math.sin(angle) * 8.0
            bots.set_goal(slot, gx, gy, zone.z, true)
            slot = slot + 1
        end
    end
    last_tick = tick
end

function on_bot_think(bot_index, player_slot, unit_handle)
    if not zone then return nil end
    local bot = bots.get_unit_data(unit_handle)
    if not bot then return nil end

    local dx, dy, dz = bot.x - zone.x, bot.y - zone.y, bot.z - zone.z
    local from_zone = math.sqrt(dx * dx + dy * dy)
    local hx, hy, hz = -dx, -dy, -dz
    local flat = math.sqrt(hx * hx + hy * hy)
    if flat < 0.001 then hx, hy, flat = 1.0, 0.0, 1.0 end
    local back_yaw = math.atan2(hy, hx)
    local back_pitch = math.atan2(hz, flat)

    if from_zone > 10.0 then
        -- out of the perimeter: walk straight back (goal handles the BSP)
        return { move_x = 1.0, move_y = 0.0, yaw = back_yaw, pitch = back_pitch }
    end

    -- nearest hostile to the defended spot
    local best, best_dist = nil, 18.0
    local players = bots.get_players()
    for i = 1, #players do
        local p = players[i]
        if p.unit and p.unit ~= 0 and p.team and p.team ~= (zone.team or 0) then
            local d = bots.get_unit_data(p.unit)
            if d then
                local ex, ey, ez = d.x - zone.x, d.y - zone.y, d.z - zone.z
                local dist = math.sqrt(ex * ex + ey * ey + ez * ez)
                if dist < best_dist then best, best_dist = d, dist end
            end
        end
    end

    if best then
        local ex, ey, ez = best.x - bot.x, best.y - bot.y, best.z - bot.z
        local eflat = math.sqrt(ex * ex + ey * ey)
        local yaw = math.atan2(ey, ex)
        local pitch = math.atan2(ez, eflat)
        local dist = math.sqrt(ex * ex + ey * ey + ez * ez)
        if eflat < 0.001 then eflat = 1.0 end
        if dist < 3.5 then
            return { move_x = 0.0, move_y = 0.0, yaw = yaw, pitch = pitch, action = 1 }
        end
        return { move_x = 0.0, move_y = 0.0, yaw = yaw, pitch = pitch, fire = 1 }
    end

    -- hold: face outward from the zone, no shooting
    return { move_x = 0.0, move_y = 0.0, yaw = back_yaw, pitch = back_pitch }
end

function on_disable()
    local human = find_human()
    if human then
        local players = bots.get_players()
        local slot = 0
        for i = 1, #players do
            local p = players[i]
            if not p.human and p.unit and p.unit ~= 0 then
                -- no override: the module's own brain takes over again
                bots.set_goal(slot, human.x, human.y, human.z, false)
                slot = slot + 1
            end
        end
    end
    zone = nil
    bots.say("Hold position: disabled, bots released")
end
