-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local w, h = size()
local fg, bg = colors()
local cell = 32

for y = 0, h - 1, cell do
    for x = 0, w - 1, cell do
        color((x // cell + y // cell) % 2 == 0 and fg or bg)
        rect(x, y, cell, cell)
    end
end
