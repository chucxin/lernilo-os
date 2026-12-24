-- Vetero: the weather now, the next hours and seven days for a town you choose.
local V = require "weather"

local app = {}
local WD, HT = gfx.W, gfx.H
local city, data = store.get("city"), store.get("data")
local screen = "weather"             -- weather, results
local results, msg
local STALE = 30 * 60                -- seconds

local function update()
  if not city then return end
  if not sys.online() then msg = tr("no_wifi") ui.redraw() return end
  ui.busy(tr("loading"))
  local d, err = V.update(city)
  if d then data, msg = d, nil else msg = tr("no_update") sys.log("vetero:", err) end
  ui.redraw("full")
end

local function stale() return city and (not data or os.time() - data.at > STALE) end

local function choose()
  ui.keyboard { title = tr("town_name"), ok = tr("search"), done = function(text)
    if not text or not text:find("%S") then return end
    if not sys.online() then msg = tr("no_wifi") return end
    ui.busy(tr("searching"))
    local r, err = V.search(text:match("^%s*(.-)%s*$"))
    if not r then sys.log("search:", err) end
    results, screen = r or {}, "results"
    msg = not r and tr("search_failed") or #results == 0 and tr("none_found") or nil
  end }
end

---------------------------------------------------------------- screens
local function drawResults()
  ui.title(tr("which"), { tr("back"), function() screen, msg = "weather", nil ui.redraw("full") end })
  for i, c in ipairs(results) do
    local y = ui.TOP + (i - 1) * 100
    gfx.text(c.name, 24, y + 36, { size = 1.5, valign = "middle", max = WD - 48 })
    gfx.text(c.region, 24, y + 72, { valign = "middle", color = gfx.DARK, max = WD - 48 })
    gfx.rect(20, y + 99, WD - 40, 1, gfx.LIGHT)
    ui.area(0, y, WD, 100, function()
      city, data, screen, msg = c, nil, "weather", nil
      store.setAll({ city = c })
      update()
    end)
  end
  if msg then gfx.text(msg, WD / 2, 300, { size = 1.5, align = "center", valign = "middle" }) end
  ui.button(60, HT - 130, WD - 120, 90, tr("search_again"), { size = 1.5 }, choose)
end

local function drawWelcome()
  ui.title(tr("title"))
  V.icon(2, true, WD / 2, 330, 220)
  gfx.text(tr("choose_your"), WD / 2, 500, { size = 1.5, align = "center", valign = "middle" })
  ui.button(60, 580, WD - 120, 110, tr("choose"), { size = 2, filled = true }, choose)
  if msg then gfx.text(msg, WD / 2, 740, { align = "center", valign = "middle" }) end
end

local function drawHours(y)
  local now, first = V.now(data), nil
  for i, h in ipairs(data.hours) do if h.time:sub(1, 13) >= now then first = i break end end
  if not first then return end
  local cw = (WD - 20) / 8
  for k = 0, 7 do                    -- every third hour
    local h = data.hours[first + k * 3]
    if not h then break end
    local cx = 10 + cw * (k + 0.5)
    gfx.text(tr("hour", tonumber(h.time:sub(12, 13))), cx, y + 16, { align = "center", valign = "middle", color = gfx.DARK })
    V.icon(h.code, h.day, cx, y + 60, 50)
    gfx.text(h.temp .. "°", cx, y + 106, { align = "center", valign = "middle" })
    if h.rain and h.rain >= 10 then gfx.text(h.rain .. "%", cx, y + 136, { align = "center", valign = "middle", color = gfx.DARK }) end
  end
end

local function drawWeather()
  ui.title(city.name, { tr("refresh"), update }, { tr("town"), choose, false })
  if not data then
    gfx.text(msg or tr("no_data"), WD / 2, 400, { size = 1.5, align = "center", valign = "middle", max = WD - 40 })
    return
  end
  -- now
  V.icon(data.code, data.day, 125, 275, 190)
  gfx.text(data.temp .. "°", 250, 246, { size = 4.5, valign = "middle" })
  gfx.text(V.name(data.code), 250, 326, { valign = "middle", max = WD - 265 })
  local d = data.days[V.today(data) or 1]
  local c = { valign = "middle", color = gfx.DARK, max = WD - 40 }
  gfx.text(tr("details", data.feels, data.wind, data.humidity), 24, 396, c)
  gfx.text(tr("sun", d.sunrise, d.sunset), 24, 428, c)
  gfx.rect(20, 452, WD - 40, 1, gfx.LIGHT)
  drawHours(460)
  gfx.rect(20, 618, WD - 40, 1, gfx.LIGHT)
  V.drawDays(data, 624, 42)
  gfx.text((msg and msg .. "  -  " or "") .. tr("updated", V.age(data)), WD / 2, HT - 20,
    { align = "center", valign = "middle", color = msg and gfx.BLACK or gfx.DARK, max = WD - 40 })
end

---------------------------------------------------------------- app
function app.open()
  -- shows the saved forecast first; WiFi may still be connecting just after switching on
  local tries = 0
  local function check()
    if stale() and sys.online() then update()
    elseif stale() and tries < 10 then tries = tries + 1 ui.after(3, check) end
  end
  ui.after(0.1, check)
  ui.every(STALE, function() if stale() and sys.online() and screen == "weather" then update() end end)
end

function app.draw()
  if screen == "results" then drawResults()
  elseif city then drawWeather()
  else drawWelcome() end
end

return app
