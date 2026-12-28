-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local w, h = size()
local side = math.min(w, h * 1.15) * 0.9

local function triangle(length, depth)
    if depth == 0 then
        for _ = 1, 3 do
            forward(length)
            turn(120)
        end
        return
    end
    for _ = 1, 3 do
        triangle(length / 2, depth - 1)
        penup()
        forward(length)
        turn(120)
        pendown()
    end
end

penup()
moveto((w - side) / 2, h / 2 + side * 0.43)
heading(0)
pendown()
triangle(side, 6)
