-- SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
-- SPDX-License-Identifier: GPL-3.0-or-later

local labwc, client, dir = arg[1], arg[2], arg[3]
assert(dir, "usage: wayland_smoke.lua LABWC CLIENT WORKDIR")

local function quote(s)
    return "'" .. s:gsub("'", "'\\''") .. "'"
end

local function write(path, text)
    local f = assert(io.open(path, "w"))
    f:write(text)
    assert(f:close())
end

local function read(path)
    local f = io.open(path, "r")
    if not f then
        return ""
    end
    local text = f:read("a")
    f:close()
    return text
end

local log, status = dir .. "/client.log", dir .. "/status"
assert(os.execute("mkdir -p " .. quote(dir .. "/config")))
assert(os.execute("mkdir -p -m 700 " .. quote(dir .. "/run")))
os.remove(log)
os.remove(status)
assert(os.execute("mkdir -p " .. quote(dir .. "/xdg/athpaint")))
write(dir .. "/xdg/athpaint/settings", "scale=2\n")
write(dir .. "/client.sh", string.format(
    "XDG_CONFIG_HOME=%s WAYLAND_DEBUG=1 timeout 3 %s >%s 2>&1\necho $? >%s\n%s --grab %s\n%s --exit\n",
    quote(dir .. "/xdg"), quote(client), quote(log), quote(status), quote(client),
    quote(dir .. "/grab.ppm"), quote(labwc)))
os.remove(dir .. "/grab.ppm")

local function compositor(renderer)
    os.execute(table.concat({
        "env -u WAYLAND_DISPLAY -u DISPLAY -u MESA_LOADER_DRIVER_OVERRIDE -u GALLIUM_DRIVER",
        "XDG_RUNTIME_DIR=" .. quote(dir .. "/run"),
        "WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1",
        "WLR_RENDERER=" .. (renderer or "pixman"),
        "timeout 30", quote(labwc), "-C", quote(dir .. "/config"),
        "-s", quote("sh " .. dir .. "/client.sh"),
        ">" .. quote(dir .. "/compositor.log"), "2>&1",
    }, " "))
end
compositor()

local trace = read(log)
local code = read(status):match("%d+")
local function expect(ok, what)
    if not ok then
        io.stderr:write("wayland smoke failed: ", what, "\n", trace:sub(-2000), "\n",
            read(dir .. "/compositor.log"):sub(-2000), "\n")
        os.exit(1)
    end
end

expect(code == "124", "client should still be running after 3 s, status " .. tostring(code))
expect(trace:find("get_toplevel", 1, true), "no toplevel window created")
expect(trace:find("ack_configure", 1, true), "configure not acknowledged")
expect(trace:find("attach(wl_buffer", 1, true), "no buffer attached")
expect(trace:find("set_min_size(960, 640)", 1, true), "saved 2x scale not applied")
expect(read(dir .. "/grab.ppm"):sub(1, 2) == "P6", "screen capture produced no picture")
expect(not trace:find("wl_display@1.error", 1, true), "protocol error")

local function shown(name, accel, renderer)
    local picture, grab = dir .. "/red.bmp", dir .. "/" .. name .. ".ppm"
    local out = dir .. "/" .. name .. ".log"
    write(picture, "BM" .. string.pack("<I4I4I4I4i4i4I2I2I4I4i4i4I4I4", 54 + 600 * 150, 0, 54,
        40, 200, 150, 1, 24, 0, 600 * 150, 0, 0, 0, 0) .. string.rep("\0\0\255", 200 * 150))
    write(dir .. "/xdg/athpaint/settings", "scale=1\naccel=" .. (accel and 1 or 0) .. "\n")
    os.remove(grab)
    write(dir .. "/client.sh", string.format(
        "export XDG_CONFIG_HOME=%s\n%sWAYLAND_DEBUG=1 timeout 8 %s %s >%s 2>&1 &\n" ..
        "sleep 5\n%s --grab %s\nwait\n%s --exit\n",
        quote(dir .. "/xdg"), accel and "ATHPAINT_DIRECT=1 " or "", quote(client),
        quote(picture), quote(out), quote(client), quote(grab), quote(labwc)))
    compositor(renderer)
    trace = read(out)
    expect(not trace:find("wl_display@1.error", 1, true), name .. ": protocol error")
    local data, red = read(grab), 0
    for _ in data:gmatch("\255%z%z") do
        red = red + 1
    end
    print(name, "red pixels", red,
        trace:find("direct presentation on", 1, true) and "direct" or "copied",
        trace:find("direct presentation failed", 1, true) and "fell back" or "no fallback")
    return red
end

local plain = shown("plain", false)
expect(plain > 10000, "picture not on screen")
for _, renderer in ipairs({"pixman", "gles2"}) do
    local control = shown("plain-" .. renderer, false, renderer)
    if control == 0 then
        print(renderer, "compositor does not work here, skipped")
    else
        local red = shown("direct-" .. renderer, true, renderer)
        expect(red == control, "accelerated view differs from the plain one on " .. renderer)
    end
end
