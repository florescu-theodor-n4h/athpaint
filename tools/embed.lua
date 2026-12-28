-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local output = assert(arg[1], "usage: embed.lua OUTPUT SCRIPT...")
local out = assert(io.open(output, "w"))

out:write("static const Builtin builtins[] = {\n")
for i = 2, #arg do
    local name = assert(arg[i]:match("([%w_]+)%.lua$"), "bad script name: " .. arg[i])
    local file = assert(io.open(arg[i], "r"))
    out:write(string.format('    {"%s",\n', (name:gsub("^%l", string.upper))))
    for line in file:lines() do
        out:write('     "', (line:gsub("\\", "\\\\"):gsub('"', '\\"')), '\\n"\n')
    end
    out:write("    },\n")
    file:close()
end
out:write("};\n")
assert(out:close())
