--[[
  zombie_horde_hunt.lua -- modo horda (F8 -> [ON] para activar)

  Todos los bots persiguen al jugador humano por su posicion VIVA (la
  posicion mundial del biped que controla ahora, leida con
  bots.get_unit_data en cada tick). Se fija la meta con bots.set_goal(..., true)
  para que el modulo camine hacia ella INCLUSO en combate y rodee los muros
  con el pathfinder del BSP. Solo se dispara cuando el humano esta a < 18 u,
  y el golpe (action) a < 3.5 u; nunca se salta.
--]]

local human_unit = nil
local last_wave = -1
local wave = 0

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
    wave = 0
    last_wave = -1
end

function on_tick(tick)
    if tick % 10 ~= 0 then return end

    human_unit = find_human_unit()
    if not human_unit then return end

    local human = bots.get_unit_data(human_unit)
    if not human then return end

    -- a warning every 20 seconds (1200 ticks a 60 fps)
    local this_wave = math.floor(tick / 1200)
    if this_wave ~= last_wave then
        last_wave = this_wave
        wave = wave + 1
        bots.say("Horde wave " .. tostring(wave) .. " incoming!")
    end

    local players = bots.get_players()
    local slot = 0

    for i = 1, #players do
        local p = players[i]
        if not p.human and p.unit and p.unit ~= 0 then
            bots.set_goal(slot, human.x, human.y, human.z, true)
            slot = slot + 1
        end
    end
end

function on_bot_think(bot_index, player_slot, unit_handle)
    if not human_unit then return nil end

    local human = bots.get_unit_data(human_unit)
    local bot = bots.get_unit_data(unit_handle)
    if not human or not bot then return nil end

    local dx, dy, dz = human.x - bot.x, human.y - bot.y, human.z - bot.z
    local flat = math.sqrt(dx * dx + dy * dy)
    local dist = math.sqrt(dx * dx + dy * dy + dz * dz)
    local yaw = math.atan2(dy, dx)
    local pitch = math.atan2(dz, flat)

    if dist < 3.5 then
        -- on top of the human: swing and fire, facing it
        return { move_x = 0.0, move_y = 0.0, yaw = yaw, pitch = pitch, fire = 1, action = 1 }
    end

    if dist < 18.0 then
        -- close: run at it and fire only when it is in front (the yaw we
        -- return is exactly its direction, so the shots are not into a wall)
        return { move_x = 1.0, move_y = 0.0, yaw = yaw, pitch = pitch, fire = 1 }
    end

    -- far: just run (the BSP pathfinder, through the goal, walks round walls)
    return { move_x = 1.0, move_y = 0.0, yaw = yaw }
end

-- Hito 5/§59: modo zombie real. Todos los bots al equipo contrario al del
-- humano; sin disparo a distancia, solo melee al llegar (<3 u). Al apagar el
-- script (F8 [OFF]) se recarga sin este bloque y vuelven a su equipo normal.
local zombie_previous_on_tick = on_tick

function on_tick(tick)
    if zombie_previous_on_tick then zombie_previous_on_tick(tick) end

    local players = bots.get_players()
    local human_team = 0
    local i

    for i = 1, #players do
        if players[i].human then
            human_team = players[i].team or 0
            break
        end
    end

    local enemy_team = 0
    if human_team == 0 then enemy_team = 1 else enemy_team = 0 end

    local slot = 0
    for i = 1, #players do
        if not players[i].human and players[i].unit and players[i].unit ~= 0 then
            bots.set_bot_team(slot, enemy_team)
            slot = slot + 1
        end
    end
end

-- Restaura los equipos al apagar el script desde el menu F8 ([OFF]).
-- El motor llama a on_disable() antes de recargar sin este script.
function on_disable()
    local players = bots.get_players()
    local slot = 0

    for i = 1, #players do
        if not players[i].human and players[i].unit and players[i].unit ~= 0 then
            bots.set_bot_team(slot, -1)
            slot = slot + 1
        end
    end

    bots.say("zombie_horde_hunt: OFF - teams restored")
end
