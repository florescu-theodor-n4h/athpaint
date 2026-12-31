-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local output = assert(arg[1], "usage: gen_gles.lua OUTPUT MARKER HEADER [SKIP_HEADER]")
local marker = assert(arg[2])
local header = assert(arg[3])
local skip_header = arg[4]

local function prototypes(path)
    local list = {}
    for line in io.lines(path) do
        local ret, name, params = line:match(
            "^" .. marker .. "%s+(.-)%s*[%u_]*APIENTRY%s+([%w_]+)%s*%((.*)%);")
        if ret then
            list[#list + 1] = { ret = ret, name = name, params = params }
        end
    end
    return list
end

local skip = {}
if skip_header then
    for line in io.lines(skip_header) do
        local name = line:match("APIENTRY%s+(gl[%w_]+)%s*%(")
        if name then
            skip[name] = true
        end
    end
end

local found = {}
for _, p in ipairs(prototypes(header)) do
    if not skip[p.name] then
        found[#found + 1] = p
    end
end
assert(#found > 0, "no prototypes in " .. header)

local out = assert(io.open(output, "w"))
local group = assert(output:match("minigles_(%w+)%.c$"), "bad output name")
out:write('#include "minigles_internal.h"\n\n')
if group == "egl" then
    out:write("#include <EGL/egl.h>\n\n")
elseif group == "gles2" then
    out:write("#include <GLES2/gl2.h>\n\n")
else
    out:write("#include <GLES/gl.h>\n\n")
end
for _, p in ipairs(found) do
    local names = {}
    if p.params ~= "void" then
        for param in p.params:gmatch("[^,]+") do
            names[#names + 1] = assert(param:match("([%a_][%w_]*)%s*[%[%]%d]*%s*$"), param)
        end
    end
    out:write(string.format("static %s (*p_%s)(%s);\n\n", p.ret, p.name, p.params))
    out:write(string.format("%s %s(%s)\n{\n", p.ret, p.name, p.params))
    local call = string.format("p_%s(%s)", p.name, table.concat(names, ", "))
    if p.ret == "void" then
        out:write(string.format("    if (p_%s)\n        %s;\n}\n\n", p.name, call))
    else
        out:write(string.format("    return p_%s ? %s : 0;\n}\n\n", p.name, call))
    end
end
out:write(string.format("const MiniglesSymbol minigles_%s_symbols[] = {\n", group))
for _, p in ipairs(found) do
    out:write(string.format('    {"%s", &p_%s},\n', p.name, p.name))
end
out:write("    {NULL, NULL},\n};\n")
assert(out:close())
