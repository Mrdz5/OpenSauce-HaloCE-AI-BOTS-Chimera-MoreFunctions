--[[
  bodyguard_follow_me.lua -- escolta obligatoria (F8 -> [ON] para activar)

  Los bots siguen al humano por su posicion VIVA en un circulo de 3.5 u
  alrededor suyo. La meta se fija con bots.set_goal(..., true) para que el
  modulo la use incluso en combate y la rodee con el pathfinder del BSP.
  A menos de 5 u se detienen (move_x = 0) y vigilan girando la vista; no
  disparan a las paredes.
--]]

local human_unit = nil
local RADIUS = 3.5
local STOP_DISTANCE = 5.0
local look_tick = 0

local function find_human_unit()
    local players = bots.get_players()
    for i = 1, #players do
        local p = players[i]
        if p.human and p.unit and p.unit ~= 0 then
            return p.unit
        end
    end
    return nil
end

function on_map_load(map_name)
    human_unit = nil
    look_tick = 0
end

function on_tick(tick)
    if tick % 10 ~= 0 then return end

    human_unit = find_human_unit()
    if not human_unit then return end

    local human = bots.get_unit_data(human_unit)
    if not human then return end

    local players = bots.get_players()
    local slot = 0

    for i = 1, #players do
        local p = players[i]
        if not p.human and p.unit and p.unit ~= 0 then
            local angle = slot * 0.9
            local gx = human.x + math.cos(angle) * RADIUS
            local gy = human.y + math.sin(angle) * RADIUS

            bots.set_goal(slot, gx, gy, human.z, true)
            slot = slot + 1
        end
    end
end

function on_bot_think(bot_index, player_slot, unit_handle)
    if not human_unit then return nil end

    local human = bots.get_unit_data(human_unit)
    local bot = bots.get_unit_data(unit_handle)
    if not human or not bot then return nil end

    local dx, dy = human.x - bot.x, human.y - bot.y
    local dist = math.sqrt(dx * dx + dy * dy)
    local yaw = math.atan2(dy, dx)

    if dist < STOP_DISTANCE then
        -- hold the ring and look around (a slow sweep, never a shot)
        if (bot_index % 2) == 0 then
            look_tick = look_tick + 1
        end
        return { move_x = 0.0, move_y = 0.0, yaw = yaw + 0.6 * math.sin(look_tick * 0.05) }
    end

    return { move_x = 1.0, move_y = 0.0, yaw = yaw }
end
