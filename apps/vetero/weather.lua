-- Weather data from Open-Meteo (open-meteo.com: free, no account or key) and the
-- drawings shared by main.lua, icon.lua and sleep.lua.
local M = {}

function M.name(code) return tr("codes")[code] or "?" end

local function encode(s)
  return (s:gsub("[^%w%-_%.~]", function(c) return string.format("%%%02X", c:byte()) end))
end

local function getJson(url)
  local body, status = http.get(url)
  if not body then return nil, status end          -- here status is the error text
  if status ~= 200 then return nil, "HTTP " .. status end
  return json.decode(body)
end

-- Towns with this name: { {name, region, lat, lon}, ... } or nil, error
function M.search(name)
  local r, err = getJson("https://geocoding-api.open-meteo.com/v1/search?count=6&language=en&format=json&name=" .. encode(name))
  if not r then return nil, err end
  local out = {}
  for _, p in ipairs(r.results or {}) do
    local region = p.admin1 and p.admin1 ~= p.name and p.admin1 .. ", " or ""
    out[#out + 1] = { name = p.name, region = region .. (p.country or ""), lat = p.latitude, lon = p.longitude }
  end
  return out
end

local function round(v) return v and math.floor(v + 0.5) end

-- Downloads the forecast for a town and saves it. Returns the data, or nil and an error.
function M.update(city)
  local r, err = getJson(string.format("https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f" ..
    "&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,is_day" ..
    "&hourly=temperature_2m,precipitation_probability,weather_code,is_day" ..
    "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset" ..
    "&timezone=auto&forecast_days=7", city.lat, city.lon))
  if not r then return nil, err end
  local c, h, d = r.current, r.hourly, r.daily
  if not (c and h and d) then return nil, "nekompleta respondo" end
  local data = {
    at = os.time(), offset = r.utc_offset_seconds or 0,
    temp = round(c.temperature_2m), feels = round(c.apparent_temperature), humidity = c.relative_humidity_2m,
    wind = round(c.wind_speed_10m), code = c.weather_code, day = c.is_day == 1, hours = {}, days = {},
  }
  for i = 1, math.min(#h.time, 96) do
    data.hours[i] = { time = h.time[i], temp = round(h.temperature_2m[i]), rain = h.precipitation_probability[i],
                      code = h.weather_code[i], day = h.is_day[i] == 1 }
  end
  for i = 1, #d.time do
    data.days[i] = { date = d.time[i], code = d.weather_code[i], max = round(d.temperature_2m_max[i]), min = round(d.temperature_2m_min[i]),
                     rain = d.precipitation_probability_max[i], sunrise = d.sunrise[i]:sub(12, 16), sunset = d.sunset[i]:sub(12, 16) }
  end
  store.setAll({ city = city, data = data })
  return data
end

-- Date and time in the town, "2026-12-22T18"
function M.now(data) return os.date("!%Y-%m-%dT%H", os.time() + data.offset) end

function M.today(data)               -- today's row, even when the data is from yesterday
  local date = M.now(data):sub(1, 10)
  for i, d in ipairs(data.days) do if d.date == date then return i end end
end

---------------------------------------------------------------- pictures
local function cloud(x, y, s, fg)    -- centre, width
  gfx.circle(x - s * 0.24, y + s * 0.06, s * 0.17, fg)
  gfx.circle(x - s * 0.02, y - s * 0.08, s * 0.23, fg)
  gfx.circle(x + s * 0.24, y + s * 0.04, s * 0.19, fg)
  gfx.rect(x - s * 0.24, y, s * 0.48, s * 0.23, fg)
end

local function sun(x, y, r, fg)
  gfx.circle(x, y, r, fg)
  for k = 0, 7 do
    local a = k * math.pi / 4
    local cx, cy = math.cos(a), math.sin(a)
    gfx.line(x + cx * r * 1.4, y + cy * r * 1.4, x + cx * r * 1.85, y + cy * r * 1.85, math.max(2, r * 0.28), fg)
  end
end

local function moon(x, y, r, fg, bg)
  gfx.circle(x, y, r, fg)
  gfx.circle(x + r * 0.5, y - r * 0.35, r * 0.85, bg)
end

-- Weather picture, s pixels wide, centred on x, y.
function M.icon(code, day, x, y, s, fg, bg)
  fg, bg = fg or gfx.BLACK, bg or gfx.WHITE
  local function light(cx, cy, r) if day then sun(cx, cy, r, fg) else moon(cx, cy, r * 1.3, fg, bg) end end
  if code <= 1 then light(x, y, s * 0.24) return end
  if code == 2 then
    light(x + s * 0.16, y - s * 0.16, s * 0.15)
    cloud(x - s * 0.06, y + s * 0.12, s * 1.02, bg)   -- a gap around the cloud
    cloud(x - s * 0.06, y + s * 0.12, s * 0.8, fg)
    return
  end
  if code == 3 then cloud(x, y, s * 0.95, fg) return end
  local w = math.max(2, s * 0.05)
  if code <= 48 then
    for k = 0, 3 do
      local dx = k % 2 == 0 and 0 or s * 0.08
      gfx.line(x - s * 0.36 + dx, y - s * 0.24 + k * s * 0.16, x + s * 0.28 + dx, y - s * 0.24 + k * s * 0.16, w * 1.3, fg)
    end
    return
  end
  cloud(x, y - s * 0.14, s * 0.82, fg)
  local snow = code >= 71 and code <= 77 or code == 85 or code == 86
  if code >= 95 then
    gfx.triangle(x + s * 0.06, y + s * 0.08, x - s * 0.14, y + s * 0.32, x + s * 0.02, y + s * 0.32, fg)
    gfx.triangle(x - s * 0.04, y + s * 0.48, x + s * 0.14, y + s * 0.25, x - s * 0.02, y + s * 0.25, fg)
  elseif snow then
    for k = -1, 1 do gfx.circle(x + k * s * 0.2, y + s * (k == 0 and 0.36 or 0.26), math.max(2, s * 0.045), fg) end
  else
    local heavy = code == 65 or code == 82 or code == 55
    for k = heavy and -3 or -2, heavy and 3 or 2, 2 do
      local cx = x + k * s * 0.1
      gfx.line(cx + s * 0.03, y + s * 0.18, cx - s * 0.05, y + s * 0.38, w, fg)
    end
  end
end

function M.weekday(date) return tr("week")[(sys.dateToDay(date) + 4) % 7 + 1] end

-- The seven days as rows with a bar from the lowest to the highest temperature.
function M.drawDays(data, y, rowH)
  local first = M.today(data) or 1
  local lo, hi = 100, -100
  for i = first, #data.days do lo, hi = math.min(lo, data.days[i].min), math.max(hi, data.days[i].max) end
  local bx, bw = 306, 110
  for i = first, #data.days do
    local d, cy = data.days[i], y + rowH / 2
    gfx.text(i == first and M.today(data) and tr("today") or M.weekday(d.date), 24, cy, { valign = "middle" })
    M.icon(d.code, true, 172, cy, math.min(44, rowH - 4))
    if d.rain and d.rain >= 10 then gfx.text(d.rain .. "%", 252, cy, { align = "right", valign = "middle", color = gfx.DARK }) end
    gfx.text(d.min .. "°", bx - 8, cy, { align = "right", valign = "middle", color = gfx.DARK })
    local k = bw / math.max(1, hi - lo)
    gfx.rect(bx, cy - 4, bw, 8, gfx.LIGHT, 4)
    gfx.rect(bx + (d.min - lo) * k, cy - 4, math.max(8, (d.max - d.min) * k), 8, gfx.BLACK, 4)
    gfx.text(d.max .. "°", bx + bw + 10, cy, { valign = "middle" })
    y = y + rowH
  end
  return y
end

function M.age(data)                 -- "18:20", or with the date when it is old
  local old = os.time() - data.at > 12 * 3600
  return os.date(old and "%Y-%m-%d %H:%M" or "%H:%M", data.at)
end

return M
