-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local output = assert(arg[1], "usage: embed_po.lua OUTPUT CATALOG...")
local out = assert(io.open(output, "w"))

local function literal(text)
    return (text:gsub('[\\"?\t]', {
        ["\\"] = "\\\\",
        ['"'] = '\\"',
        ["?"] = "\\?",
        ["\t"] = "\\t",
    }))
end

local names = {}
for i = 2, #arg do
    local code = assert(arg[i]:match("([%a_]+)%.txt$"), "bad catalog name: " .. arg[i])
    local file = assert(io.open(arg[i], "r"))
    local count = 0
    out:write(string.format("static const char *const lines_%s[] = {\n", code))
    for line in file:lines() do
        out:write('    "', literal(line), '",\n')
        count = count + 1
    end
    out:write("};\n\n")
    file:close()
    names[#names + 1] = string.format('    {"%s", lines_%s, %d},\n', code, code, count)
end
out:write("static const CatalogSrc catalogs[] = {\n", table.concat(names), "};\n")
assert(out:close())
