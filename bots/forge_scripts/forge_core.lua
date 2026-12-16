-- forge_core.lua -- OpenCE Forge store (§158, Lua 5.4.6)
-- Port of the forge-master design (lua-redux store + reflectors) into our
-- single-process VM. Infrastructure script: loaded automatically by
-- opence_bots_lua before the toggleable scripts in bots\scripts.
--
-- Global surface used by the F6 menu (through Lua::ForgeStoreCall):
--   forge_dispatch(action, arg)  -> integer
--   forge_load_preset(path)      -> integer
--   forge_set_options(code)      -> integer
--   forge_selected()             -> integer (handle of the grabbed piece)
--
-- Actions: SYNC, CLONE, RESET_ROT, UNDO, REDO, CLEAR, SELECT_GRABBED,
--          TOUCH, SAVE, LOAD.
--
-- Only opence.* bindings are used; no Chimera / SAPP / Balltze dependency.

local opence = opence or {}
local BUDGET = 1024
local HISTORY = 32

local S = {
    objects = {},
    selected = 0,
    history = {},
    future = {},
    grid = 3,        -- index into {Off,0.10,0.25,0.50,1.00}
    angle = 2,       -- index into {Off,5,15,45,90}
    speed = 1,       -- index into {Fine,Normal,Fast}
    version = 0,
    last_nav = -1
}

local function say(msg)
    if bots and type(bots.log) == "function" then
        pcall(bots.log, "[forge] " .. tostring(msg))
    else
        print("[forge] " .. tostring(msg))
    end
end

local function deep_copy(t)
    local out = {}
    for i, v in ipairs(t or {}) do
        local n = {}
        for k, x in pairs(v) do n[k] = x end
        out[i] = n
    end
    return out
end

-- Refresh from the C++ registry (the authoritative list).
local function refresh()
    S.objects = deep_copy(opence.forge_list and opence.forge_list() or {})
    return #S.objects
end

local function push_history()
    S.history[#S.history + 1] = deep_copy(S.objects)
    if #S.history > HISTORY then table.remove(S.history, 1) end
    S.future = {}
end

-- Rebuild the world from a snapshot. Handles are recreated by forge_spawn;
-- path, position and rotation are preserved exactly (Sledmine convention).
local function apply_snapshot(snap)
    if opence.forge_clear then opence.forge_clear() end
    local made = 0
    for _, o in ipairs(snap or {}) do
        if opence.forge_spawn then
            local h = opence.forge_spawn(o.path or o.tagPath,
                o.x or 0, o.y or 0, o.z or 0,
                o.yaw or 0, o.pitch or 0, o.roll or 0)
            if h then made = made + 1 end
        end
    end
    refresh()
    S.version = S.version + 1
    if opence.forge_touch then opence.forge_touch() end
    return made
end

local function find_selected()
    if S.selected == 0 or S.selected == nil then return nil end
    for _, o in ipairs(S.objects) do
        if o.handle == S.selected then return o end
    end
    return nil
end

local function spawn_copy(o, dx, dy, dz)
    if not o then return nil end
    if #S.objects >= BUDGET then
        say("budget reached (" .. BUDGET .. " objects)")
        return nil
    end
    return opence.forge_spawn(o.path or o.tagPath,
        (o.x or 0) + (dx or 0), (o.y or 0) + (dy or 0), (o.z or 0) + (dz or 0),
        o.yaw or 0, o.pitch or 0, o.roll or 0)
end

-- ---------------------------------------------------------------------------
-- JSON: minimal encoder / decoder restricted to the .fmap schema.
-- ---------------------------------------------------------------------------
local function json_string(s)
    local v = tostring(s or "")
    v = v:gsub("\\", "\\\\"):gsub('"', '\\"'):gsub("\n", "\\n"):gsub("\r", "\\r")
    return '"' .. v .. '"'
end

local function json_encode(map)
    local parts = {}
    parts[#parts + 1] = '{'
    parts[#parts + 1] = '"name":' .. json_string(map.name)
    parts[#parts + 1] = '"author":' .. json_string(map.author)
    parts[#parts + 1] = '"description":' .. json_string(map.description)
    parts[#parts + 1] = '"version":""'
    parts[#parts + 1] = '"map":' .. json_string(map.map)
    parts[#parts + 1] = '"objects":['
    for i, o in ipairs(map.objects or {}) do
        if i > 1 then parts[#parts + 1] = ',' end
        parts[#parts + 1] = '{' ..
            '"tagPath":' .. json_string(o.path or o.tagPath) ..
            ',"x":' .. string.format("%.6f", o.x or 0) ..
            ',"y":' .. string.format("%.6f", o.y or 0) ..
            ',"z":' .. string.format("%.6f", o.z or 0) ..
            ',"yaw":' .. string.format("%.6f", o.yaw or 0) ..
            ',"pitch":' .. string.format("%.6f", o.pitch or 0) ..
            ',"roll":' .. string.format("%.6f", o.roll or 0) ..
            ',"teamIndex":' .. tostring(o.teamIndex or 0) ..
            ',"color":' .. tostring(o.color or 1) .. '}'
    end
    parts[#parts + 1] = ']}'
    return table.concat(parts)
end

local function json_decode(text)
    local pos = 1
    local n = #text
    local function skip()
        while pos <= n and text:sub(pos, pos):match("%s") do pos = pos + 1 end
    end
    local function parse_string()
        pos = pos + 1 -- opening quote
        local out = {}
        while pos <= n do
            local c = text:sub(pos, pos)
            pos = pos + 1
            if c == '"' then break end
            if c == '\\' then
                local e = text:sub(pos, pos); pos = pos + 1
                if e == 'n' then out[#out + 1] = '\n'
                elseif e == 'r' then out[#out + 1] = '\r'
                elseif e == 't' then out[#out + 1] = '\t'
                elseif e == 'u' then out[#out + 1] = '?'; pos = pos + 4
                else out[#out + 1] = e end
            else
                out[#out + 1] = c
            end
        end
        return table.concat(out)
    end
    local function value()
        skip()
        local c = text:sub(pos, pos)
        if c == '"' then return parse_string() end
        if c == '{' then
            pos = pos + 1
            local t = {}
            skip()
            if text:sub(pos, pos) ~= '}' then
                while pos <= n do
                    skip()
                    local key = parse_string()
                    skip()
                    if text:sub(pos, pos) == ':' then pos = pos + 1 end
                    t[key] = value()
                    skip()
                    local sep = text:sub(pos, pos); pos = pos + 1
                    if sep == '}' then break end
                end
            else
                pos = pos + 1
            end
            return t
        end
        if c == '[' then
            pos = pos + 1
            local t = {}
            skip()
            if text:sub(pos, pos) ~= ']' then
                while pos <= n do
                    t[#t + 1] = value()
                    skip()
                    local sep = text:sub(pos, pos); pos = pos + 1
                    if sep == ']' then break end
                end
            else
                pos = pos + 1
            end
            return t
        end
        local start = pos
        while pos <= n and not text:sub(pos, pos):match("[,}%]%s]") do pos = pos + 1 end
        local raw = text:sub(start, pos - 1)
        if raw == "true" then return true end
        if raw == "false" then return false end
        if raw == "null" then return nil end
        return tonumber(raw)
    end
    return value()
end

local function map_path(name)
    local dirs = { forge_maps = nil, forge_presets = nil }
    if opence.forge_paths then
        dirs.forge_maps, dirs.forge_presets = opence.forge_paths()
    end
    dirs.forge_maps = dirs.forge_maps or "bots\\forge_maps"
    return dirs.forge_maps .. "\\" .. tostring(name):gsub(" ", "_"):lower() .. ".fmap"
end

local function safe_name()
    local name = (opence.get_map_name and opence.get_map_name()) or "map"
    return tostring(name):gsub("[^%w_%-]", "_")
end

local function save_fmap()
    refresh()
    local map = {
        name = safe_name(), author = "Unknown", description = "Forge map",
        map = (opence.get_map_name and opence.get_map_name()) or "",
        objects = {}
    }
    for _, o in ipairs(S.objects) do
        map.objects[#map.objects + 1] = {
            path = o.path, x = o.x, y = o.y, z = o.z,
            yaw = o.yaw or 0, pitch = o.pitch or 0, roll = o.roll or 0,
            teamIndex = o.teamIndex or 0, color = o.color or 1
        }
    end
    local path = map_path(map.name)
    local file = io.open(path, "w")
    if not file then say("cannot save " .. path); return 0 end
    file:write(json_encode(map))
    file:close()
    say("saved " .. #map.objects .. " objects to " .. path)
    return #map.objects
end

local function load_fmap()
    local path = map_path(safe_name())
    local file = io.open(path, "r")
    if not file then
        -- legacy folder used by OpenSauce (§156): try the unsuffixed name too
        local legacy = map_path((opence.get_map_name and opence.get_map_name()) or "map")
        file = io.open(legacy, "r")
        path = legacy
    end
    if not file then say("no fmap: " .. path); return 0 end
    local text = file:read("*a")
    file:close()
    local objects = {}
    local first = text:match("^%s*(.)")
    if first == "{" then
        local ok, map = pcall(json_decode, text)
        if ok and map and map.objects then
            for _, o in ipairs(map.objects) do
                objects[#objects + 1] = {
                    path = o.tagPath or o.path,
                    x = tonumber(o.x) or 0, y = tonumber(o.y) or 0, z = tonumber(o.z) or 0,
                    yaw = tonumber(o.yaw) or 0, pitch = tonumber(o.pitch) or 0,
                    roll = tonumber(o.roll) or 0,
                    teamIndex = o.teamIndex or 0, color = o.color or 1
                }
            end
        else
            say("invalid JSON fmap: " .. path)
        end
    else
        -- our previous line format: path|x|y|z
        for line in text:gmatch("[^\r\n]+") do
            local p, x, y, z = line:match("^([^|]+)|([^|]+)|([^|]+)|([^|]+)$")
            if p and x and y and z then
                objects[#objects + 1] = {
                    path = p, x = tonumber(x) or 0, y = tonumber(y) or 0,
                    z = tonumber(z) or 0, yaw = 0, pitch = 0, roll = 0
                }
            end
        end
    end
    if #objects == 0 then say("empty fmap: " .. path); return 0 end
    push_history()
    local made = apply_snapshot(objects)
    say("loaded " .. made .. " objects from " .. path)
    return made
end

local function load_preset(path)
    if not path or path == "" then return 0 end
    local objects = {}
    if path:match("%.lua$") then
        local chunk, err = loadfile(path)
        if not chunk then say("bad preset " .. tostring(err)); return 0 end
        local ok, result = pcall(chunk)
        if ok and type(result) == "table" then objects = result end
    else
        local file = io.open(path, "r")
        if not file then say("no preset: " .. path); return 0 end
        local text = file:read("*a"); file:close()
        local ok, map = pcall(json_decode, text)
        if ok and map then objects = map.objects or map end
    end
    if #objects == 0 then say("preset has no objects"); return 0 end
    push_history()
    local made = apply_snapshot(objects)
    say("preset loaded: " .. made .. " objects")
    return made
end

-- ---------------------------------------------------------------------------
-- Store dispatch (called from C++ and from other scripts)
-- ---------------------------------------------------------------------------
function forge_dispatch(action, arg)
    action = tostring(action or ""):upper()
    arg = arg or 0
    refresh()
    if action == "SYNC" then
        push_history()
        refresh()
    elseif action == "SELECT_GRABBED" then
        local list = opence.forge_list and opence.forge_list() or {}
        S.selected = (#list > 0) and list[#list].handle or 0
    elseif action == "CLONE" then
        local o = find_selected()
        if o then
            push_history()
            local h = spawn_copy(o, 2.0, 0, 0)
            if h then say("cloned selected piece -> " .. tostring(h)) end
        else
            say("no selected piece (use Grab first)")
        end
    elseif action == "RESET_ROT" then
        local o = find_selected()
        if o and opence.forge_set_transform then
            push_history()
            opence.forge_set_transform(o.handle, o.x or 0, o.y or 0, o.z or 0, 0, 0, 0)
            refresh()
        end
    elseif action == "UNDO" then
        if #S.history == 0 then say("nothing to undo"); return 0 end
        local target = table.remove(S.history)
        S.future[#S.future + 1] = deep_copy(S.objects)
        apply_snapshot(target)
        say("undo")
    elseif action == "REDO" then
        if #S.future == 0 then say("nothing to redo"); return 0 end
        local target = table.remove(S.future)
        S.history[#S.history + 1] = deep_copy(S.objects)
        apply_snapshot(target)
        say("redo")
    elseif action == "CLEAR" then
        if #S.objects > 0 then
            push_history()
            opence.forge_clear()
            refresh()
        end
    elseif action == "TOUCH" then
        if opence.forge_touch then opence.forge_touch() end
    elseif action == "SAVE" then
        return save_fmap()
    elseif action == "LOAD" then
        return load_fmap()
    elseif action == "UPDATE" then
        local o = find_selected()
        if o then
            push_history()
            opence.forge_set_transform(o.handle, arg, arg, arg, 0, 0, 0)
            refresh()
        end
    else
        return -1
    end
    return #S.objects
end

function forge_load_preset(path)
    return load_preset(path)
end

function forge_set_options(code)
    -- encoded by the F6 menu: grid*100 + angle*10 + speed
    code = tonumber(code) or 0
    S.speed = code % 10
    S.angle = math.floor(code / 10) % 10
    S.grid = math.floor(code / 100) % 10
    return code
end

function forge_selected()
    return S.selected or 0
end

-- Let auto_nav_forge.lua know a new piece set is live even if it missed the
-- nav version change during its own tick.
function forge_nav_version()
    return (opence.get_nav_version and opence.get_nav_version()) or 0
end

say("forge_core ready (budget " .. BUDGET .. ", history " .. HISTORY .. ")")
