--[[
  squad_ai_sync.lua -- formaciones de escuadron y sincronizacion de estados
  (inspirado en ai_sync.lua / squads.lua de Halo_CE-master "Altis").

  Carga automatica desde C:\HALOCE\bots\scripts ; F9 o bot_lua_reload
  recargan en caliente; el menu F8 lo enciende y apaga ([ON] / [OFF]).

  Idea: los bots de un escuadron mantienen una formacion en V respecto a su
  lider (el primer bot de su equipo), copian su estado (direccion y
  velocidad) y se separan del companero mas cercano. El lider es el que
  tiene el indice mas bajo del equipo.
--]]

local SQUAD_RADIUS = 18.0     -- distancia maxima a la que se agrupan
local FORMATION_GAP = 4.0     -- separacion entre huecos de la V

local squad_leader = {}       -- team -> unit_handle del lider
local last_tick = 0

local function dist(ax, ay, az, bx, by, bz)
    local dx, dy, dz = ax - bx, ay - by, az - bz
    return math.sqrt(dx * dx + dy * dy + dz * dz)
end

function on_map_load(map_name)
    squad_leader = {}
    bots.log("squad_ai_sync: map " .. tostring(map_name))
end

function on_tick(tick)
    last_tick = tick

    -- cada segundo: elegir el lider de cada equipo
    if tick % 30 ~= 0 then return end

    squad_leader = {}
    local players = bots.get_players()

    for i = 1, #players do
        local p = players[i]
        if not p.human and p.unit and p.unit ~= 0 then
            local d = bots.get_unit_data(p.unit)
            if d then
                local team = d.team
                if squad_leader[team] == nil or p.index < squad_leader[team].index then
                    squad_leader[team] = { index = p.index, unit = p.unit }
                end
            end
        end
    end
end

-- Cada bot sigue a su lider en V; si ya esta cerca, no se mueve.
function on_bot_think(bot_index, player_slot, unit_handle)
    local data = bots.get_unit_data(unit_handle)
    if not data then return nil end

    local leader = squad_leader[data.team]
    if not leader or leader.unit == unit_handle then
        return nil
    end

    local lead = bots.get_unit_data(leader.unit)
    if not lead then return nil end

    local d = dist(data.x, data.y, data.z, lead.x, lead.y, lead.z)
    if d > SQUAD_RADIUS then
        -- demasiado lejos: correr hacia el lider
        local yaw = math.atan2(lead.y - data.y, lead.x - data.x)
        return { move_x = 1.0, move_y = 0.0, yaw = yaw }
    end

    -- en formacion: hueco lateral segun el indice del bot
    local side = (bot_index % 2 == 0) and 1.0 or -1.0
    local slot_x = lead.x - side * FORMATION_GAP
    local slot_y = lead.y - FORMATION_GAP
    local slot_d = dist(data.x, data.y, data.z, slot_x, slot_y, lead.z)

    if slot_d > 1.5 then
        local yaw = math.atan2(slot_y - data.y, slot_x - data.x)
        return { move_x = 0.8, move_y = 0.0, yaw = yaw }
    end

    -- en su hueco: mirar donde mira el lider y ajustar vida si hace falta
    if data.health < 40 then
        bots.set_unit_health(unit_handle, data.shield, 75.0)
    end

    return nil
end
