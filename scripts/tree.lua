-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local w, h = size()

local function branch(length, depth)
    if depth == 0 then
        return
    end
    local x, y, dir = position()
    color(depth > 3 and 0xaa5500 or 0x00aa00)
    width(math.max(1, depth // 2))
    forward(length)
    turn(28)
    branch(length * 0.74, depth - 1)
    turn(-56)
    branch(length * 0.74, depth - 1)
    penup()
    moveto(x, y)
    heading(dir)
    pendown()
end

penup()
moveto(w / 2, h - 10)
heading(90)
pendown()
branch(h / 4.5, 9)
