--[[
  OpenCE bots -- example tactics script (hito 4E)

  Every *.lua of C:\HALOCE\bots\scripts is loaded when a map starts and
  again on F9 (or the "bot_lua_reload" console command), so a change here
  needs no restart.

  Callbacks
    on_map_load(map_name)
    on_tick(tick)                      every game tick
    on_bot_think(bot_index, player_slot, unit_handle)
        return a table { move_x, move_y, yaw, pitch, fire, jump, action }
        to steer that bot this tick (the module applies it on top of the
        brain's action). Return nothing to leave the bot alone.

  Global table `bots`
    bots.count()                         number of bots
    bots.get_pos(unit_handle)            x, y, z of a unit (nil if gone)
    bots.set_goal(bot_index, x, y, z)    send a bot there (5 s)
    bots.get_players()                   { {index, machine, team, unit, human}, ... }
    bots.spawn_object(type, name, x,y,z) weapon|scenery|equipment|vehicle|biped|machine
    bots.say(msg)                        console line
    bots.log(msg)                        debug output (DebugView)
--]]

local tick_seen = 0

function on_map_load(map_name)
    bots.log("example_tactics: map loaded")
    bots.say("example_tactics.lua active (F9 reloads)")
end

function on_tick(tick)
    tick_seen = tick
    -- every 10 seconds, count the bots and say it (comment it out if noisy)
    if tick % 300 == 0 then
        bots.log("bots alive: " .. tostring(bots.count()))
    end
end

-- A bot that is far from the middle heads there, and fires down its facing
-- when an enemy is close. The brain still does the real fighting; this is
-- just a demonstration of the override.
function on_bot_think(bot_index, player_slot, unit_handle)
    local x, y, z = bots.get_pos(unit_handle)
    if not x then return nil end

    -- when it is beyond 60 units from the map's middle, walk there
    local dx, dy = 0.0 - x, 0.0 - y
    if (dx * dx + dy * dy) > 3600 then
        return { move_x = 1.0, move_y = 0.0, yaw = math.atan2(dy, dx) }
    end

    return nil
end

-- Hito 5: coroutines (bots.spawn + bots.wait_ticks). Secuencia segura:
-- cada 5 s avisa por consola y vuelve a esperar, sin bloquear el motor.
local function demo_loop()
    while true do
        bots.say("example_tactics: coroutine alive")
        bots.wait_ticks(300)
    end
end

local coroutine_started = false

function on_tick_coroutines(tick)
    if not coroutine_started then
        coroutine_started = true
        bots.spawn(demo_loop)
    end
end

-- engancha el arranque de la coroutine al on_tick del motor
local previous_on_tick = on_tick
function on_tick(tick)
    if previous_on_tick then previous_on_tick(tick) end
    if not coroutine_started then
        coroutine_started = true
        bots.spawn(demo_loop)
    end
end
