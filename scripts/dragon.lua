-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local w, h = size()
local depth = 12
local step = math.min(w, h) / 110

local function dragon(n, sign)
    if n == 0 then
        forward(step)
        return
    end
    dragon(n - 1, 1)
    turn(90 * sign)
    dragon(n - 1, -1)
end

penup()
moveto(w * 0.33, h * 0.4)
heading(0)
pendown()
dragon(depth, 1)
