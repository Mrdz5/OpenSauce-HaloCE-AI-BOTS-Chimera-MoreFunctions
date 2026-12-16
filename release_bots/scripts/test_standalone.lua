-- C:\HALOCE\bots\scripts\test_standalone.lua
-- Prueba integral de API Lua 5.4.6 en OpenCE_Bots_Standalone (§84)

local tick_counter = 0
local spawned_once = false

function on_map_load(map_name)
    tick_counter = 0
    spawned_once = false
    bots.log("[LuaTest] Mapa cargado: " .. tostring(map_name))
    bots.say("Lua 5.4.6 listo en " .. tostring(map_name))
end

function on_tick()
    tick_counter = tick_counter + 1

    -- Ejecutar una prueba inicial a los 3 segundos (90 ticks a 30Hz)
    if tick_counter == 90 and not spawned_once then
        spawned_once = true

        local current = bots.count()
        bots.log("[LuaTest] Bots actuales antes de prueba: " .. tostring(current))

        -- Leer jugadores activos en partida
        local players = bots.get_players()
        if players then
            bots.log("[LuaTest] Jugadores detectados: " .. tostring(#players))
            for i, p in ipairs(players) do
                bots.log(string.format("  -> [%d] %s", i, tostring(p.name or p)))
            end
        end

        -- Asegurar al menos 2 bots aliados y probar spawn directo
        if current < 2 then
            bots.set_count(2)
            bots.log("[LuaTest] set_count(2) ejecutado")
        else
            bots.spawn()
            bots.log("[LuaTest] bots.spawn() extra ejecutado")
        end

        bots.say("LuaTest: Escuadron desplegado (" .. tostring(bots.count()) .. " bots)")
    end

    -- Latido cada 10 segundos (300 ticks) para confirmar que on_tick sigue vivo sin fugas
    if tick_counter % 300 == 0 then
        bots.log("[LuaTest] Heartbeat tick=" .. tostring(tick_counter) .. " | bots=" .. tostring(bots.count()))
    end
end
