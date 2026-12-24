-- Sleep screen: the last forecast.
local V = require "weather"
local bottom = ...
local city, data = store.get("city"), store.get("data")
if not data then error("no data yet", 0) end
gfx.rect(0, 0, gfx.W, ui.BAR)
gfx.text(city.name, 20, ui.BAR / 2, { valign = "middle", color = gfx.WHITE, max = gfx.W - 200 })
gfx.text(sys.dayToDate(sys.today()), gfx.W - 20, ui.BAR / 2, { align = "right", valign = "middle", color = gfx.WHITE })
local d = data.days[V.today(data) or 1]
V.icon(d.code, true, gfx.W / 2, 220, 230)
gfx.text(d.max .. "° / " .. d.min .. "°", gfx.W / 2, 390, { size = 3, align = "center", valign = "middle" })
gfx.text(V.name(d.code), gfx.W / 2, 460, { size = 1.5, align = "center", valign = "middle", max = gfx.W - 40 })
V.drawDays(data, 510, 46)
gfx.text(tr("updated", V.age(data)), gfx.W / 2, bottom - 20, { align = "center", valign = "middle", color = gfx.DARK })
