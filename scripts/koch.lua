-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local w, h = size()
local side = math.min(w, h) * 0.7

local function koch(length, depth)
    if depth == 0 then
        forward(length)
        return
    end
    for _, angle in ipairs({60, -120, 60, 0}) do
        koch(length / 3, depth - 1)
        turn(angle)
    end
end

penup()
moveto((w - side) / 2, h / 2 - side * 0.29)
heading(0)
pendown()
for _ = 1, 3 do
    koch(side, 4)
    turn(-120)
end
