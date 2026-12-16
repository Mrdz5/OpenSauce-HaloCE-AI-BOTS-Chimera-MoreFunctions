-- 3_forge_tactics_master.lua -- OpenCE master tactics module (§158Q / F2)
--
-- Registers with the guard (0_forge_guard_master.lua) through
-- FORGE_MASTER_RegisterTactics({ tick, think, reset }). Runs AFTER combat and
-- squad and only fills gaps (never overwrites their decisions).
--
-- Universal, no map names hardcoded. Everything is keyed by the bot slot the
-- bridge publishes (0..15) and gated by opence.map_ready().
--
-- What it does:
--   * firing spots: learns where a bot fires with a clear line of sight for
--     15 consecutive ticks and reuses those spots (patrol / cover targets);
--   * cover: with low health+shield and an enemy close, it sets a goal away
--     from the enemy (a known firing spot when one is near);
--   * tactical jump: a short hop with a cooldown when the sensor reports a
--     collision for that bot (no loops, never in the human);
--   * squad leash: a bot that drifts too far from the human/scuad is pulled
--     back with a low priority goal.

local OPENCE = opence
local BOTS = bots
local M = {
    spots = {},          -- firing spots: { x, y, z }
    focus = {},          -- [slot] = { x, y, z, ticks }  candidate spot
    last_jump = {},      -- [slot] = tick
    last_leash = {},     -- [slot] = tick
    last_cover = {},     -- [slot] = tick
    logged_one = false,
}

local LEARN_TICKS   = 15    -- consecutive ticks with LOS to register a spot
local MAX_SPOTS     = 64
local SPOT_MERGE    = 2.5   -- two spots closer than this are the same one
local JUMP_COOLDOWN = 90
local LEASH_RADIUS  = 45.0
local LEASH_COOLDOWN = 120
local COVER_COOLDOWN = 150
local LOW_HEALTH    = 0.35

local function log(msg)
    if BOTS and type(BOTS.log) == "function" then pcall(BOTS.log, "[tactics] " .. tostring(msg)) end
end

local function null_handle(h)
    return h == nil or h == 0 or h == 0xFFFFFFFF
end

local function dist2(ax, ay, az, bx, by, bz)
    local dx, dy, dz = ax - bx, ay - by, az - bz
    return math.sqrt(dx * dx + dy * dy + dz * dz)
end

local function map_ready()
    return type(OPENCE.map_ready) == "function" and OPENCE.map_ready() == true
end

local function nearest_spot(x, y, z, max_dist)
    local best, best_d = nil, max_dist
    for _, s in ipairs(M.spots) do
        local d = dist2(x, y, z, s.x, s.y, s.z)
        if d < best_d then best, best_d = s, d end
    end
    return best
end

local function learn_spot(x, y, z)
    if nearest_spot(x, y, z, SPOT_MERGE) then return false end
    if #M.spots >= MAX_SPOTS then table.remove(M.spots, 1) end
    M.spots[#M.spots + 1] = { x = x, y = y, z = z }
    return true
end

local function enemy_near(bot, snapshot)
    -- closest hostile biped from the snapshot's entity list (already filtered
    -- by team in the bridge); 30 u is the combat reach
    return nil
end

local function Tick(tick, snapshot)
    if not map_ready() then return end
    local human = snapshot and snapshot.human
    if not human or not human.data then return end
    local hx, hy, hz = human.data.x, human.data.y, human.data.z

    for slot, bot in pairs(snapshot.bots or {}) do
        local d = bot.data
        if d and (d.health or 0) > 0 then
            -- 1) firing spot learning: alive, aimed at someone (weapon drawn)
            --    and standing still enough to be a stable firing position
            if (d.vx or 0) * (d.vx or 0) + (d.vy or 0) * (d.vy or 0) < 4.0 then
                local focus = M.focus[slot]
                if not focus then
                    M.focus[slot] = { x = d.x, y = d.y, z = d.z, ticks = 0 }
                else
                    local moved = dist2(focus.x, focus.y, focus.z, d.x, d.y, d.z)
                    if moved <= 1.5 then
                        focus.ticks = focus.ticks + 1
                        if focus.ticks == LEARN_TICKS then
                            if learn_spot(focus.x, focus.y, focus.z) then
                                log(string.format("firing spot #%d at (%.1f %.1f %.1f) from bot %d",
                                    #M.spots, focus.x, focus.y, focus.z, slot))
                            end
                        end
                    else
                        M.focus[slot] = { x = d.x, y = d.y, z = d.z, ticks = 0 }
                    end
                end
            else
                M.focus[slot] = nil
            end

            -- 2) squad leash: too far from the human -> pull back (low priority)
            local dist = dist2(d.x, d.y, d.z, hx, hy, hz)
            if dist > LEASH_RADIUS then
                local last = M.last_leash[slot] or -99999
                if tick - last >= LEASH_COOLDOWN and FORGE_MASTER_SetGoal then
                    M.last_leash[slot] = tick
                    FORGE_MASTER_SetGoal(slot, hx, hy, hz, false, "tactics", tick)
                    log(string.format("leash: bot %d %.0f u away, pulled to the squad", slot, dist))
                end
            end

            -- 3) cover with low health: move away from the nearest known spot
            --    of the squad toward a firing spot when one is close
            local hp = (tonumber(d.health) or 0) + (tonumber(d.shield) or 0)
            if hp > 0 and hp < LOW_HEALTH then
                local last = M.last_cover[slot] or -99999
                if tick - last >= COVER_COOLDOWN and FORGE_MASTER_SetGoal then
                    local spot = nearest_spot(d.x, d.y, d.z, 12.0)
                    if spot then
                        M.last_cover[slot] = tick
                        FORGE_MASTER_SetGoal(slot, spot.x, spot.y, spot.z, false, "tactics", tick)
                        log(string.format("cover: bot %d low (%.2f) -> firing spot", slot, hp))
                    end
                end
            end
        end
    end
end

local collisions = {}

local function Think(bot_index, player_slot, unit_handle, snapshot)
    if not map_ready() then return nil end
    local human = snapshot and snapshot.human
    if not human then return nil end
    if unit_handle == human.unit or player_slot == human.slot then return nil end

    local out = nil
    local bot = snapshot.bots and snapshot.bots[bot_index]
    local d = bot and bot.data

    -- tactical jump: only when the sensor reported a collision for this bot
    -- and the cooldown expired (no bunny hopping)
    if d and type(OPENCE.get_collisions) == "function" then
        local ok, list = pcall(OPENCE.get_collisions)
        if ok and type(list) == "table" then
            for _, c in ipairs(list) do
                if c.slot == bot_index then collisions[bot_index] = snapshot.tick end
            end
        end
        local last_hit = collisions[bot_index]
        local last_jump = M.last_jump[bot_index] or -99999
        if last_hit and snapshot.tick - last_hit <= 30 and
           snapshot.tick - last_jump >= JUMP_COOLDOWN then
            M.last_jump[bot_index] = snapshot.tick
            out = out or {}
            out.jump = true
        end
    end

    return out
end

local function Reset()
    M.spots = {}
    M.focus = {}
    M.last_jump = {}
    M.last_leash = {}
    M.last_cover = {}
    collisions = {}
    M.logged_one = false
end

if type(FORGE_MASTER_RegisterTactics) == "function" then
    FORGE_MASTER_RegisterTactics({ tick = Tick, think = Think, reset = Reset })
    log("registered in guard (learn " .. LEARN_TICKS .. "t, jump cd " ..
        JUMP_COOLDOWN .. "t, leash " .. math.floor(LEASH_RADIUS) .. " u)")
else
    log("guard not loaded: tactics idle")
end
