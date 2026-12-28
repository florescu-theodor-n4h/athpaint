-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local output = assert(arg[1], "usage: embed_docs.lua OUTPUT DOC...")
local out = assert(io.open(output, "w"))

out:write("typedef struct {\n    const char *name;\n    const char *text;\n    size_t len;\n")
out:write("} HelpDoc;\n\n")
local names = {}
for i = 2, #arg do
    local file = assert(io.open(arg[i], "rb"))
    local data = file:read("a")
    file:close()
    names[#names + 1] = { assert(arg[i]:match("([^/\\]+)$")), #data }
    out:write(string.format("static const char doc%d[] = {\n", #names))
    for at = 1, #data, 16 do
        out:write("    ")
        for _, byte in ipairs({ data:byte(at, at + 15) }) do
            out:write(string.format("'\\x%02x',", byte))
        end
        out:write("\n")
    end
    out:write("    0};\n\n")
end
out:write("static const HelpDoc docs[] = {\n")
for i, doc in ipairs(names) do
    out:write(string.format('    {"%s", doc%d, %d},\n', doc[1], i, doc[2]))
end
out:write("};\n")
assert(out:close())
