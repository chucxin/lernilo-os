// The part of the app API that is written in Lua. It runs before every app script.
// "B" holds the private functions from luaapi.h. Returns the event function.
#pragma once

const char LUA_PRELUDE[] = R"lua(
local B = ...
local app, modal                    -- the running app, and a screen on top (keyboard)
local areas, timers = {}, {}
local want                          -- pending redraw: "fast", "normal" or "full"
local draws, painting = 0, false
local RANK = { fast = 1, normal = 2, full = 3 }

-- scripts are always text, never precompiled
local rawload = load
function load(chunk, name, _, env)
  if env ~= nil then return rawload(chunk, name, "t", env) end
  return rawload(chunk, name, "t")
end

local loaded = {}
function require(name)
  if loaded[name] == nil then
    local src = sys.asset(name .. ".lua")
    if not src then error("module not found: " .. name .. ".lua", 2) end
    local f = assert(load(src, "@" .. name .. ".lua"))
    local r = f(name)
    loaded[name] = r == nil and true or r
  end
  return loaded[name]
end

---------------------------------------------------------------- json, store
local ESC = { ['"'] = '\\"', ["\\"] = "\\\\", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
local function str(s)
  return '"' .. s:gsub('[%c"\\]', function(c) return ESC[c] or string.format("\\u%04x", c:byte()) end) .. '"'
end
local function enc(v, out, depth)
  if depth > 40 then error("json.encode: nested too deeply") end
  local t = type(v)
  if t == "string" then out[#out + 1] = str(v)
  elseif t == "number" then
    if v ~= v or v == math.huge or v == -math.huge then out[#out + 1] = "null"
    elseif math.type(v) == "integer" then out[#out + 1] = tostring(v)
    else out[#out + 1] = string.format("%.14g", v) end
  elseif t == "boolean" then out[#out + 1] = tostring(v)
  elseif t == "nil" then out[#out + 1] = "null"
  elseif t == "table" then
    local n = 0
    for _ in pairs(v) do n = n + 1 end
    if n == #v then
      out[#out + 1] = "["
      for i = 1, n do
        if i > 1 then out[#out + 1] = "," end
        enc(v[i], out, depth + 1)
      end
      out[#out + 1] = "]"
    else
      out[#out + 1] = "{"
      local first = true
      for k, x in pairs(v) do
        if not first then out[#out + 1] = "," end
        first = false
        out[#out + 1] = str(tostring(k)) .. ":"
        enc(x, out, depth + 1)
      end
      out[#out + 1] = "}"
    end
  else error("json.encode: can't encode a " .. t) end
end
function json.encode(v) local out = {} enc(v, out, 0) return table.concat(out) end

store = {}
local data
local function all()
  if not data then
    local s = fs.read("store.json")
    data = s and json.decode(s) or {}
    if type(data) ~= "table" then data = {} end
  end
  return data
end
function store.get(key, default)
  local v = all()[key]
  if v == nil then return default end
  return v
end
function store.set(key, value) all()[key] = value return fs.write("store.json", json.encode(data)) end
function store.setAll(t) for k, v in pairs(t) do all()[k] = v end return fs.write("store.json", json.encode(data)) end

---------------------------------------------------------------- texts in the chosen language
-- tr("key", ...): from lang.lua, a table { en = { key = "text" }, eo = {...}, ... }. A text that is
-- missing in the language comes from English, then Esperanto. More arguments fill in %s.
local texts
function tr(key, ...)
  texts = texts or require "lang"
  local s
  for _, code in ipairs { sys.lang(), "en", "eo" } do
    s = texts[code] and texts[code][key]
    if s ~= nil then break end
  end
  if s == nil then return key end
  if select("#", ...) > 0 then return string.format(s, ...) end
  return s
end

---------------------------------------------------------------- drawing helpers
-- the size, or a smaller one (not below 1) that fits the width
function gfx.fit(text, size, width)
  while size > 1 and gfx.width(text, { size = size }) > width do size = math.max(1, size - 0.25) end
  return size
end

function gfx.textbox(s, x, y, w, o)
  o = o or {}
  local lh = o.lineHeight or gfx.lineHeight(o)
  local o2 = {}
  for k, v in pairs(o) do o2[k] = v end
  o2.valign, o2.max = "top", nil
  local tx = o.align == "center" and x + w / 2 or o.align == "right" and x + w or x
  for _, line in ipairs(gfx.wrap(s, w, o)) do
    gfx.text(line, tx, y, o2)
    y = y + lh
  end
  return y
end

---------------------------------------------------------------- ui
ui = { BAR = 70, TOP = 160, cleanEvery = 15 }

function ui.redraw(mode)
  mode = mode or "normal"
  if not RANK[mode] then error('ui.redraw: mode must be "fast", "normal" or "full"', 2) end
  if not want or RANK[mode] > RANK[want] then want = mode end
end

-- draws right now, on top of what is there
function ui.paint(mode, fn)
  if type(mode) == "function" then mode, fn = "normal", mode end
  if not RANK[mode] then error('ui.paint: mode must be "fast", "normal" or "full"', 2) end
  if painting then return fn() end
  painting = true
  B.begin(mode)
  fn()
  B.finish()
  painting = false
end

function ui.area(x, y, w, h, fn) areas[#areas + 1] = { x, y, w, h, fn } end

function ui.button(x, y, w, h, label, o, fn)
  if type(o) == "function" then o, fn = nil, o end
  o = o or {}
  B.button(x, y, w, h, label, o.filled or false, o.size or 1)
  if fn then ui.area(x, y, w, h, fn) end
end

-- title row under the top bar, with up to two buttons on the right: {label, function, filled}
function ui.title(text, ...)
  local x = gfx.W - 20
  for _, b in ipairs({ ... }) do
    local w = math.max(120, gfx.width(b[1]) + 36)
    x = x - w
    ui.button(x, 87, w, 56, b[1], { filled = b[3] ~= false }, b[2])
    x = x - 16
  end
  gfx.text(text, 20, 115, { size = gfx.fit(text, 1.5, x - 20), valign = "middle", max = x - 20 })
  gfx.rect(0, 158, gfx.W, 2)
end

function ui.label(text, y, x) gfx.text(text, x or 20, y, { valign = "middle", color = gfx.DARK }) end

-- a message box in the middle, until the next redraw
function ui.busy(text)
  ui.paint("normal", function()
    local w = math.min(gfx.W - 60, gfx.width(text) + 80)
    local x, y = (gfx.W - w) / 2, gfx.H / 2 - 45
    gfx.rect(x - 6, y - 6, w + 12, 102, gfx.WHITE, 20)
    gfx.rect(x, y, w, 90, gfx.BLACK, 16)
    gfx.text(text, gfx.W / 2, y + 45, { align = "center", valign = "middle", color = gfx.WHITE, max = w - 30 })
  end)
end

local full = false
function ui.fullscreen(on) full = on and true or false B.fullscreen(full) end
function ui.home() B.home() end

local function addTimer(sec, fn, rep)
  local t = { at = sys.millis() + sec * 1000, every = rep and math.max(0.05, sec) * 1000 or nil, fn = fn }
  timers[#timers + 1] = t
  return t
end
function ui.after(sec, fn) return addTimer(sec, fn, false) end
function ui.every(sec, fn) return addTimer(sec, fn, true) end
function ui.cancel(t) for i = #timers, 1, -1 do if timers[i] == t then table.remove(timers, i) end end end

-- on-screen keyboard; done(text) gets nil when cancelled
function ui.keyboard(o)
  local text, shift, sym = o.text or "", false, false
  local ROWS = { "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm", "ĉĝĥĵŝŭ" }
  local SYMS = { "1234567890", "-_/:;()&@\"", ".,?!'+*=%", "#[]{}<>", "ĉĝĥĵŝŭ" }
  local UP = { ["ĉ"] = "Ĉ", ["ĝ"] = "Ĝ", ["ĥ"] = "Ĥ", ["ĵ"] = "Ĵ", ["ŝ"] = "Ŝ", ["ŭ"] = "Ŭ" }
  local KH, FY = 84, 180
  local wasFull, L = full, B.texts()
  local function field()
    gfx.rect(20, FY, gfx.W - 40, 76, gfx.WHITE)
    gfx.frame(20, FY, gfx.W - 40, 76, gfx.BLACK, 8)
    local s = text .. "_"
    while gfx.width(s, { size = 1.5 }) > gfx.W - 80 do s = s:sub(utf8.offset(s, 2)) end
    gfx.text(s, 36, FY + 38, { size = 1.5, valign = "middle" })
  end
  local function close(result)
    modal = nil
    ui.fullscreen(wasFull)
    ui.redraw("full")
    if o.done then o.done(result) end
  end
  local function key(x, y, w, label, fn, on)
    gfx.rect(x + 3, y + 3, w - 6, KH - 6, on and gfx.BLACK or gfx.WHITE, 8)
    gfx.frame(x + 3, y + 3, w - 6, KH - 6, gfx.BLACK, 8, 1)
    gfx.text(label, x + w / 2, y + KH / 2, { size = utf8.len(label) > 1 and 1 or 1.5, align = "center",
      valign = "middle", color = on and gfx.WHITE or gfx.BLACK })
    ui.area(x, y, w, KH, fn)
  end
  modal = {
    draw = function()
      gfx.text(o.title or "", 20, 125, { size = gfx.fit(o.title or "", 1.5, gfx.W - 40), valign = "middle", max = gfx.W - 40 })
      field()
      local hw = (gfx.W - 60) / 2
      ui.button(20, 280, hw, 80, L.cancel, { size = 1.5 }, function() close(nil) end)
      ui.button(40 + hw, 280, hw, 80, o.ok or L.ok, { size = 1.5, filled = true }, function() close(text) end)
      local kw, y = gfx.W / 10, gfx.H - 6 * KH - 10
      for _, row in ipairs(sym and SYMS or ROWS) do
        local x = (gfx.W - utf8.len(row) * kw) / 2
        for _, c in utf8.codes(row) do
          local ch = utf8.char(c)
          if shift then ch = UP[ch] or ch:upper() end
          key(x, y, kw, ch, function()
            if #text < (o.max or 200) then text = text .. ch end
            if shift then shift = false ui.redraw() else ui.paint("normal", field) end
          end)
          x = x + kw
        end
        y = y + KH
      end
      key(0, y, 2 * kw, "Aa", function() shift = not shift ui.redraw() end, shift)
      key(2 * kw, y, 2 * kw, sym and "abc" or "#+=", function() sym = not sym ui.redraw() end)
      key(4 * kw, y, 3 * kw, L.space, function() text = text .. " " ui.paint("normal", field) end)
      key(7 * kw, y, 3 * kw, L.delete, function()
        if #text > 0 then text = text:sub(1, utf8.offset(text, -1) - 1) end
        ui.paint("normal", field)
      end)
    end,
  }
  ui.fullscreen(false)
  ui.redraw("full")
end

---------------------------------------------------------------- events
local function render()
  local mode, v = want, modal or app
  draws = draws + 1
  if draws >= ui.cleanEvery and mode ~= "fast" then mode = "full" end
  if mode == "full" then draws = 0 end
  areas = {}
  painting = true
  B.begin(mode)
  gfx.clear()
  if v.draw then v.draw() end
  if not full then B.bar() end
  B.finish()
  painting = false
  want = nil
end

local function handle(kind, x, y)
  local v = modal or app
  if kind == "open" then
    local r = assert(load(sys.asset("main.lua") or error("main.lua is missing", 0), "@main.lua"))()
    if type(r) ~= "table" then error("main.lua must end with: return app", 0) end
    app = r
    if app.open then app.open(x) end
    ui.redraw("full")
  elseif kind == "redraw" then ui.redraw(x)
  elseif kind == "tap" then
    for i = #areas, 1, -1 do
      local a = areas[i]
      if x >= a[1] and x < a[1] + a[3] and y >= a[2] and y < a[2] + a[4] then a[5](x, y) return end
    end
    if v.tap then v.tap(x, y) end
  elseif kind == "hold" then
    if v.hold then v.hold(x, y) return true end
  elseif kind == "tick" then
    local now = sys.millis()
    for _, t in ipairs({ table.unpack(timers) }) do
      if t.at <= now then
        if t.every then t.at = now + t.every else ui.cancel(t) end
        t.fn()
      end
    end
  elseif kind == "script" then   -- icon.lua, sleep.lua, web.lua: x = file name, y = arguments
    return assert(load(sys.asset(x) or error(x .. " is missing", 0), "@" .. x))(table.unpack(y))
  elseif kind == "web" then
    local f = assert(load(sys.asset("web.lua") or error("web.lua is missing", 0), "@web.lua"))()
    if type(f) ~= "function" then error("web.lua must return a function", 0) end
    local status, body, ctype, headers = f(x)
    if type(body) == "table" then body, ctype = json.encode(body), ctype or "application/json; charset=utf-8" end
    return status, body, ctype, headers
  elseif app and app[kind] and (v == app or kind == "save" or kind == "changed" or kind == "close") then
    return app[kind](x, y)       -- press, move, release, swipe, save, changed, close
  end
end

return function(kind, x, y)
  local r = table.pack(handle(kind, x, y))
  if want and app and kind ~= "save" and kind ~= "close" then render() end
  local due = -1
  for _, t in ipairs(timers) do if due < 0 or t.at < due then due = t.at end end
  B.wake(due)
  return table.unpack(r, 1, r.n)
end
)lua";
