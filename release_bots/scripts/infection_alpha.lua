--[[
  infection_alpha.lua -- Infeccion clasica (F8 -> [ON] para activar)

  Los 2 primeros bots son zombies (equipo 1) y el resto supervivientes
  (equipo 0). Un zombie solo ataca cuerpo a cuerpo (< 3.5 u). Un
  superviviente se infecta (pasa a equipo 1) si muere o si un zombie llega
  a < 2.2 u de el. Al apagar ([OFF]) on_disable devuelve a todos los bots
  a su equipo normal (set_bot_team(i, -1)).
--]]

local infected = {}
local announced = false
local initial_zombies = 2

local function find_human()
    local players = bots.get_players()
    for i = 1, #players do
        local p = players[i]
        if p.human then return p end
    end
    return nil
end

function on_map_load(map_name)
    infected = {}
    announced = false
    bots.log("infection_alpha: map " .. tostring(map_name))
end

function on_tick(tick)
    if tick % 10 ~= 0 then return end

    local players = bots.get_players()
    local slot = 0
    local zombie_slots = {}
    local survivor_slots = {}

    for i = 1, #players do
        local p = players[i]
        if not p.human and p.unit and p.unit ~= 0 then
            if infected[slot] or slot < initial_zombies then
                infected[slot] = true
                zombie_slots[#zombie_slots + 1] = slot
                bots.set_bot_team(slot, 1)
            else
                survivor_slots[#survivor_slots + 1] = slot
                bots.set_bot_team(slot, 0)
            end
            slot = slot + 1
        end
    end

    if not announced and #zombie_slots > 0 then
        announced = true
        bots.say("Infection: " .. tostring(#zombie_slots) .. " zombies, " ..
                 tostring(#survivor_slots) .. " survivors")
    end

    -- infection by contact or by death
    for s = 1, #survivor_slots do
        local victim_slot = survivor_slots[s]
        local victim = nil
        local count = 0
        for i = 1, #players do
            local p = players[i]
            if not p.human and p.unit and p.unit ~= 0 then
                if count == victim_slot then victim = p end
                count = count + 1
            end
        end
        if not victim then
            infected[victim_slot] = true
            bots.set_bot_team(victim_slot, 1)
            bots.say("A survivor has fallen")
        else
            local vd = bots.get_unit_data(victim.unit)
            if vd and (vd.health or 1) <= 0 then
                infected[victim_slot] = true
                bots.set_bot_team(victim_slot, 1)
                bots.say("A survivor has fallen")
            else
                for z = 1, #zombie_slots do
                    local zslot = zombie_slots[z]
                    local zcount = 0
                    local zombie = nil
                    for i = 1, #players do
                        local p = players[i]
                        if not p.human and p.unit and p.unit ~= 0 then
                            if zcount == zslot then zombie = p end
                            zcount = zcount + 1
                        end
                    end
                    if zombie then
                        local zd = bots.get_unit_data(zombie.unit)
                        if zd and vd then
                            local dx, dy, dz = zd.x - vd.x, zd.y - vd.y, zd.z - vd.z
                            local dist = math.sqrt(dx * dx + dy * dy + dz * dz)
                            if dist < 2.2 then
                                infected[victim_slot] = true
                                bots.set_bot_team(victim_slot, 1)
                                bots.say("Infection spreads!")
                                break
                            end
                        end
                    end
                end
            end
        end
    end
end

function on_bot_think(bot_index, player_slot, unit_handle)
    if not infected[player_slot] then return nil end
    local bot = bots.get_unit_data(unit_handle)
    if not bot then return nil end

    -- zombies chase the nearest survivor, melee only
    local best, best_dist = nil, 1000.0
    local players = bots.get_players()
    local other_slot = 0
    for i = 1, #players do
        local p = players[i]
        if not p.human and p.unit and p.unit ~= 0 then
            if not infected[other_slot] then
                local d = bots.get_unit_data(p.unit)
                if d then
                    local dx, dy, dz = d.x - bot.x, d.y - bot.y, d.z - bot.z
                    local dist = math.sqrt(dx * dx + dy * dy + dz * dz)
                    if dist < best_dist then best, best_dist = d, dist end
                end
            end
            other_slot = other_slot + 1
        end
    end
    if not best then return nil end

    local dx, dy, dz = best.x - bot.x, best.y - bot.y, best.z - bot.z
    local flat = math.sqrt(dx * dx + dy * dy)
    if flat < 0.001 then flat = 1.0 end
    local yaw = math.atan2(dy, dx)
    local pitch = math.atan2(dz, flat)

    if best_dist < 3.5 then
        return { move_x = 0.0, move_y = 0.0, yaw = yaw, pitch = pitch, action = 1 }
    end
    return { move_x = 1.0, move_y = 0.0, yaw = yaw, pitch = pitch }
end

function on_disable()
    local players = bots.get_players()
    local slot = 0
    for i = 1, #players do
        if not players[i].human and players[i].unit and players[i].unit ~= 0 then
            bots.set_bot_team(slot, -1)
            slot = slot + 1
        end
    end
    infected = {}
    announced = false
    bots.say("Infection: disabled, teams restored")
end
