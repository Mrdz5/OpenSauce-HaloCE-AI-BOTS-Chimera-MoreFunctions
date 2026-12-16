--[[
  vehicle_gunner_magnet.lua -- artillero/escolta de vehiculo (F8 -> [ON])

  Con el humano dentro de un vehiculo (u.vehicle ~= 0 y seat_index >= 0), los
  bots a menos de 40 u fijan la posicion VIVA del vehiculo como meta y van a
  por el. Solo pulsan la accion (subir de artillero/pasajero) a menos de
  3.5 u y encarandolo; a pie no hacen nada.
--]]

local human_unit = nil
local vehicle_handle = 0
local vehicle_pos = nil
local MAX_DISTANCE = 40.0
local BOARD_DISTANCE = 3.5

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
    vehicle_handle = 0
    vehicle_pos = nil
end

function on_tick(tick)
    if tick % 10 ~= 0 then return end

    human_unit = find_human_unit()
    vehicle_handle = 0
    vehicle_pos = nil

    if not human_unit then return end

    local human = bots.get_unit_data(human_unit)
    if not human then return end

    if human.vehicle and human.vehicle ~= 0 and human.seat_index and human.seat_index >= 0 then
        vehicle_handle = human.vehicle
        vehicle_pos = bots.get_pos(vehicle_handle)   -- live world position
    end
end

function on_bot_think(bot_index, player_slot, unit_handle)
    if vehicle_handle == 0 or not vehicle_pos then return nil end

    local bot = bots.get_unit_data(unit_handle)
    if not bot then return nil end
    if bot.vehicle and bot.vehicle ~= 0 then return nil end   -- already riding

    local dx, dy = vehicle_pos[1] - bot.x, vehicle_pos[2] - bot.y
    local dist = math.sqrt(dx * dx + dy * dy)
    if dist > MAX_DISTANCE then return nil end

    local yaw = math.atan2(dy, dx)

    if dist <= BOARD_DISTANCE then
        -- stand at the vehicle, facing it, and press the engine's action
        return { move_x = 0.0, move_y = 0.0, yaw = yaw, action = 1 }
    end

    return { move_x = 1.0, move_y = 0.0, yaw = yaw }
end
