-- Sun and cloud, or the present weather when it is known. Badge: the temperature.
local V = require "weather"
local x, y, s = ...
local d = store.get("data")
local fresh = d and os.time() - d.at < 2 * 3600
V.icon(fresh and d.code or 2, not fresh or d.day, x + s / 2, y + s / 2, s * 0.78, gfx.BLACK, gfx.TILE)
if fresh then return d.temp .. "°" end
