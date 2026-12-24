local x, y, s = ...
local c = 34
local x0, y0 = x + (s - 3 * c) / 2, y + (s - 3 * c) / 2
gfx.rect(x0 - 6, y0 - 6, 3 * c + 12, 3 * c + 12, gfx.BLACK, 11)
gfx.rect(x0 - 3, y0 - 3, 3 * c + 6, 3 * c + 6, gfx.WHITE, 8)
for k = 1, 2 do
  gfx.rect(x0 + k * c - 1, y0, 3, 3 * c, gfx.BLACK)
  gfx.rect(x0, y0 + k * c - 1, 3 * c, 3, gfx.BLACK)
end
for i, d in pairs { [1] = 5, [3] = 9, [5] = 7, [6] = 2, [7] = 4 } do
  gfx.text(d, x0 + ((i - 1) % 3 + 0.5) * c, y0 + ((i - 1) // 3 + 0.5) * c, { size = 1, align = "center", valign = "middle", color = gfx.BLACK })
end
