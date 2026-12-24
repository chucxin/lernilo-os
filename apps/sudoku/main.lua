-- Sudoku: tap a cell, then a digit. The game is saved after every move.
local P = require "puzzle"
local app = {}

local CELL, GX, GY = 54, 27, 176
local game = store.get("game")       -- puzzle, solution, digits: 81 digits as text; notes: 81 masks; undo
local solved = store.get("solved", { 0, 0, 0 })
local screen = "game"
local sel, noting, checked = nil, false, false

local function list(s) local t = {} for c in s:gmatch(".") do t[#t + 1] = tonumber(c) end return t end
local function at(s, i) return s:byte(i) - 48 end
local function with(s, i, d) return s:sub(1, i - 1) .. d .. s:sub(i + 1) end
local function save() store.set("game", game) end

local function start(level)
  ui.busy(tr("making"))
  local g, s = P.make(level, 8000)
  local notes = {}
  for i = 1, 81 do notes[i] = 0 end
  game = { level = level, puzzle = table.concat(g), digits = table.concat(g), solution = table.concat(s),
           notes = notes, undo = {} }
  sel, noting, checked, screen = nil, false, false, "game"
  save()
  ui.redraw("full")
end

local function done() return game.digits == game.solution end

local function remember()
  local u = game.undo
  u[#u + 1] = { sel, at(game.digits, sel), game.notes[sel] }
  if #u > 60 then table.remove(u, 1) end
end

local function enter(d)
  if not sel or done() or at(game.puzzle, sel) > 0 then return end
  local now = at(game.digits, sel)
  if d == 0 and now == 0 and game.notes[sel] == 0 then return end
  if noting and d > 0 and now > 0 then return end
  remember()
  if noting and d > 0 then
    game.notes[sel] = game.notes[sel] ~ (1 << (d - 1))
  elseif d == 0 then
    if now == 0 then game.notes[sel] = 0 end        -- first the digit, then the notes under it
    game.digits = with(game.digits, sel, 0)
  else
    game.digits = with(game.digits, sel, now == d and 0 or d)
  end
  checked = false
  if done() then
    solved[game.level] = solved[game.level] + 1
    store.setAll { game = game, solved = solved }
    sel = nil
    ui.redraw("full")
  else
    save()
    ui.redraw()
  end
end

local function undo()
  local u = table.remove(game.undo)
  if not u or done() then return end
  sel, checked = u[1], false
  game.digits, game.notes[sel] = with(game.digits, sel, u[2]), u[3]
  save()
  ui.redraw()
end

local function drawGrid()
  local same = sel and at(game.digits, sel) or 0
  for i = 1, 81 do
    local x, y = GX + (i - 1) % 9 * CELL, GY + (i - 1) // 9 * CELL
    local d, given = at(game.digits, i), at(game.puzzle, i) > 0
    if i == sel then gfx.rect(x, y, CELL, CELL, gfx.BLACK)
    elseif d > 0 and d == same then gfx.rect(x, y, CELL, CELL, gfx.LIGHT) end
    local ink = i == sel and gfx.WHITE or gfx.BLACK
    if d > 0 then
      gfx.text(d, x + CELL / 2, y + CELL / 2, { size = 1.5, align = "center", valign = "middle", color = ink })
      if not given and not done() then            -- your own digits have a line below
        gfx.rect(x + 17, y + CELL - 9, CELL - 34, 2, ink)
      end
      if checked and d ~= at(game.solution, i) then
        gfx.line(x + 8, y + 8, x + CELL - 8, y + CELL - 8, 3, ink)
      end
    elseif game.notes[i] > 0 then
      for n = 1, 9 do                              -- notes: small digits, placed like on a phone keypad
        if game.notes[i] & (1 << (n - 1)) ~= 0 then
          gfx.text(n, x + 10 + (n - 1) % 3 * 17, y + 10 + (n - 1) // 3 * 17,
                   { size = 0.7, align = "center", valign = "middle", color = ink })
        end
      end
    end
  end
  for k = 0, 9 do
    local t = k % 3 == 0 and 4 or 1
    gfx.rect(GX + k * CELL - t // 2, GY - 2, t, 9 * CELL + 4)
    gfx.rect(GX - 2, GY + k * CELL - t // 2, 9 * CELL + 4, t)
  end
end

local function drawGame()
  ui.title(tr("level" .. game.level), { tr("new"), function() screen = "new" ui.redraw() end })
  drawGrid()
  ui.area(GX, GY, 9 * CELL, 9 * CELL, function(x, y)
    if done() then return end
    local i = math.min(8, (y - GY) // CELL) * 9 + math.min(8, (x - GX) // CELL) + 1
    i = math.tointeger(i)
    sel = i ~= sel and i or nil
    ui.redraw()
  end)
  if done() then
    gfx.text(tr("solved"), gfx.W / 2, 735, { size = 2.5, align = "center", valign = "middle" })
    ui.button(60, 800, gfx.W - 120, 100, tr("new_sudoku"), { size = 2, filled = true },
              function() screen = "new" ui.redraw() end)
    return
  end
  local left = {}
  for d = 0, 9 do left[d] = d == 0 and 0 or 9 end
  for i = 1, 81 do local d = at(game.digits, i) left[d] = left[d] + (d == 0 and 1 or -1) end
  for d = 1, 9 do
    local x = GX + (d - 1) * CELL
    if left[d] > 0 then ui.button(x + 2, 690, CELL - 4, 90, tostring(d), { size = 1.5 }, function() enter(d) end)
    else ui.area(x, 690, CELL, 90, function() enter(d) end) end
  end
  local w = 117
  ui.button(27, 800, w, 80, tr("notes"), { filled = noting }, function() noting = not noting ui.redraw() end)
  ui.button(27 + 123, 800, w, 80, tr("erase"), function() enter(0) end)
  ui.button(27 + 246, 800, w, 80, tr("undo"), undo)
  ui.button(27 + 369, 800, w, 80, tr("check"), { filled = checked }, function() checked = not checked ui.redraw() end)
  local wrong = 0
  if checked then
    for i = 1, 81 do local d = at(game.digits, i) if d > 0 and d ~= at(game.solution, i) then wrong = wrong + 1 end end
  end
  gfx.text(checked and (wrong == 0 and tr("no_mistakes") or wrong == 1 and tr("one_mistake") or tr("mistakes", wrong))
           or tr("empty", left[0]), gfx.W / 2, 922, { align = "center", valign = "middle", color = gfx.DARK })
end

local function drawNew()
  if game then ui.title(tr("new_sudoku"), { tr("back"), function() screen = "game" ui.redraw() end })
  else ui.title(tr("title")) end
  for i = 1, #P.LEVELS do
    local y = 220 + (i - 1) * 190
    ui.button(60, y, gfx.W - 120, 110, tr("level" .. i), { size = 2 }, function() start(i) end)
    gfx.text(tr("times_solved", solved[i]), gfx.W / 2, y + 135, { align = "center", valign = "middle", color = gfx.DARK })
  end
  if game and not done() then
    gfx.text(tr("will_replace"), gfx.W / 2, 830, { align = "center", valign = "middle", color = gfx.DARK })
  end
end

function app.draw()
  if screen == "new" or not game then drawNew() else drawGame() end
end

function app.save() if game then save() end end

return app
