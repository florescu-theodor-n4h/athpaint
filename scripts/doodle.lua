-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local w, h = size()
local palette = {0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500}

for i = 1, 18 do
    color(palette[math.random(#palette)])
    width(math.random(1, 3))
    penup()
    moveto(math.random(0, w - 1), math.random(0, h - 1))
    pendown()
    local bend = math.random(-25, 25)
    for step = 1, 90 do
        turn(bend + 20 * math.sin(step / (i % 5 + 2)))
        forward(6)
    end
end
