-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local mode, root = arg[1], arg[2]
assert(mode == "keys" or mode == "check", "usage: catalog.lua keys|check ROOT [CATALOG...]")

local sources = {
    "src/core/app.c", "src/core/appgraph.c", "src/core/appmesh.c", "src/core/ui.c",
    "src/core/draw.c", "src/core/layers.c", "src/core/mesh.c", "src/core/help.c",
    "src/core/ribbon.c",
    "src/core/appscene.c", "src/core/scene.c", "src/core/scene_io.c", "src/core/scene_pick.c",
    "src/core/scene_render.c", "src/core/scene_rig.c", "src/core/scene_sim.c",
    "src/core/scene_view.c", "src/core/scene_link.c", "src/core/pick.c", "src/core/report.c", "src/core/script_none.c",
    "src/wl/shell.c", "src/wl/main.c", "src/xaw/main.c",
}

local function read(path)
    local f = assert(io.open(path, "r"))
    local text = f:read("a")
    f:close()
    return text
end

local function literal_at(text, pos)
    local parts = {}
    while true do
        local start = text:find('^%s*"', pos)
        if not start then
            break
        end
        local i = text:find('"', pos, true) + 1
        local buf = {}
        while true do
            local c = text:sub(i, i)
            assert(c ~= "", "unterminated string")
            if c == "\\" then
                local nxt = text:sub(i + 1, i + 1)
                buf[#buf + 1] = nxt == '"' and '"' or c .. nxt
                i = i + 2
            elseif c == '"' then
                i = i + 1
                break
            else
                buf[#buf + 1] = c
                i = i + 1
            end
        end
        parts[#parts + 1] = table.concat(buf)
        pos = i
    end
    return table.concat(parts)
end

local keys = {}
local function add(key)
    if key ~= "" then
        keys[key] = true
    end
end

for _, file in ipairs(sources) do
    local text = read(root .. "/" .. file)
    local pos = 1
    while true do
        local s, e = text:find('%f[%w_]N?_%(%s*"', pos)
        if not s then
            break
        end
        add(literal_at(text, e))
        pos = e + 1
    end
    for block in text:gmatch("const char %*const [%w_]+%b[]%s*=%s*(%b{})") do
        for lit in block:gmatch('"([^"]*)"') do
            add(lit)
        end
    end
    for lit in text:gmatch('{%s*"([^"]*)"%s*,%s*CMD_') do
        add(lit)
    end
    for lit in text:gmatch('{%s*"([^"]*)"%s*,%s*MOP_') do
        add(lit)
    end
    for lit in text:gmatch('{%s*"([^"]*)"%s*,%s*[%w_]+_menu%s*,') do
        add(lit)
    end
    for lit, cmd in text:gmatch('{%s*"([^"]*)"%s*,%s*"[^"]*"%s*,%s*CMD_([%w_]+)') do
        if cmd ~= "LANG" then
            add(lit)
        end
    end
end
for _, lang_name in ipairs({}) do
    keys[lang_name] = nil
end

local sorted = {}
for key in pairs(keys) do
    sorted[#sorted + 1] = key
end
table.sort(sorted)

if mode == "keys" then
    for _, key in ipairs(sorted) do
        print(key)
    end
    return
end

local function specs(s)
    local list = {}
    for spec in s:gmatch("%%[%-%+ #0]*[%d%*]*%.?%d*[diouxXeEfFgGcsp]") do
        list[#list + 1] = spec:gsub("[%-%+ #0]*[%d%*]*%.?%d*", "", 1):gsub("^%%", "")
    end
    table.sort(list)
    return table.concat(list, ",")
end

local failures = 0
local function fail(file, message)
    io.stderr:write(file, ": ", message, "\n")
    failures = failures + 1
end

for i = 3, #arg do
    local path = arg[i]
    local entries, seen_name = {}, false
    for line in read(path):gmatch("[^\n]+") do
        local id, str = line:match("^([^\t]*)\t(.*)$")
        if line:sub(1, 5) == "@name" then
            seen_name = true
        elseif id then
            if entries[id] then
                fail(path, "duplicate key: " .. id)
            end
            entries[id] = str
        elseif line:sub(1, 1) ~= "#" then
            fail(path, "malformed line: " .. line)
        end
    end
    if not seen_name then
        fail(path, "missing @name line")
    end
    local english = path:match("en%.txt$") ~= nil
    if not english then
        for _, key in ipairs(sorted) do
            local str = entries[key]
            if not str or str == "" then
                fail(path, "missing translation: " .. key)
            elseif specs(key) ~= specs(str) then
                fail(path, "format specifiers differ: " .. key)
            end
        end
        for id in pairs(entries) do
            if not keys[id] then
                fail(path, "unused key: " .. id)
            end
        end
    end
end
if failures > 0 then
    os.exit(1)
end
