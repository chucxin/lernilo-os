-- Makes Sudoku puzzles. A grid is a list of 81 numbers, 0 = empty; masks have bit d-1 for digit d.
local P = {}

P.LEVELS = {
  { clues = 40 },
  { clues = 31 },
  { clues = 26, guess = true },   -- may need more than the two simple rules
}

local ROW, COL, BOX, UNITS, COUNT, DIGIT = {}, {}, {}, {}, {}, {}
for u = 1, 27 do UNITS[u] = {} end
for i = 1, 81 do
  local r, c = (i - 1) // 9, (i - 1) % 9
  ROW[i], COL[i], BOX[i] = r + 1, c + 10, r // 3 * 3 + c // 3 + 19
  for _, u in ipairs { ROW[i], COL[i], BOX[i] } do UNITS[u][#UNITS[u] + 1] = i end
end
P.UNITS = UNITS
for m = 0, 511 do
  local n = 0
  for d = 1, 9 do if m & (1 << (d - 1)) ~= 0 then n = n + 1 end end
  COUNT[m] = n
end
for d = 1, 9 do DIGIT[1 << (d - 1)] = d end

local function load(grid)
  local g, used = {}, {}
  for u = 1, 27 do used[u] = 0 end
  for i = 1, 81 do
    g[i] = grid[i]
    if g[i] > 0 then
      local b = 1 << (g[i] - 1)
      used[ROW[i]], used[COL[i]], used[BOX[i]] = used[ROW[i]] | b, used[COL[i]] | b, used[BOX[i]] | b
    end
  end
  return g, used
end

local function put(g, used, i, b)
  g[i] = DIGIT[b]
  used[ROW[i]], used[COL[i]], used[BOX[i]] = used[ROW[i]] | b, used[COL[i]] | b, used[BOX[i]] | b
end

-- Fills in all that the two simple rules give: one digit left for a cell, or one cell left
-- for a digit. Returns "solved", "stuck" or "wrong".
local function deduce(g, used)
  while true do
    local changed, empty = false, false
    for i = 1, 81 do
      if g[i] == 0 then
        local m = 511 & ~(used[ROW[i]] | used[COL[i]] | used[BOX[i]])
        if m == 0 then return "wrong" end
        if DIGIT[m] then put(g, used, i, m) changed = true else empty = true end
      end
    end
    if not empty then return "solved" end
    if not changed then
      for u = 1, 27 do
        local once, twice = 0, 0
        for _, i in ipairs(UNITS[u]) do
          if g[i] == 0 then
            local m = 511 & ~(used[ROW[i]] | used[COL[i]] | used[BOX[i]])
            twice = twice | (once & m)
            once = once | m
          end
        end
        once = once & ~twice
        if once ~= 0 then
          for _, i in ipairs(UNITS[u]) do
            if g[i] == 0 then
              local m = once & ~(used[ROW[i]] | used[COL[i]] | used[BOX[i]])
              if DIGIT[m] then put(g, used, i, m) changed = true elseif m ~= 0 then return "wrong" end
            end
          end
        end
      end
      if not changed then return "stuck" end
    end
  end
end

-- How many solutions, counting no further than 2.
function P.solutions(grid)
  local g, used = load(grid)
  local r = deduce(g, used)
  if r ~= "stuck" then return r == "solved" and 1 or 0 end
  local best, mask, n = nil, 0, 10
  for i = 1, 81 do
    if g[i] == 0 then
      local m = 511 & ~(used[ROW[i]] | used[COL[i]] | used[BOX[i]])
      if COUNT[m] < n then best, mask, n = i, m, COUNT[m] end
    end
  end
  local found = 0
  for d = 1, 9 do
    if mask & (1 << (d - 1)) ~= 0 then
      g[best] = d
      found = found + P.solutions(g)
      if found >= 2 then return 2 end
    end
  end
  return found
end

function P.simple(grid) return deduce(load(grid)) == "solved" end

local function shuffle(t)
  for i = #t, 2, -1 do local j = math.random(i) t[i], t[j] = t[j], t[i] end
  return t
end

-- A full grid: a known one with rows, columns and digits mixed in the ways that keep it right.
local function fullGrid()
  local function lines()
    local out = {}
    for _, b in ipairs(shuffle { 0, 1, 2 }) do
      for _, k in ipairs(shuffle { 0, 1, 2 }) do out[#out + 1] = b * 3 + k end
    end
    return out
  end
  local rows, cols, digits, flip, g = lines(), lines(), shuffle { 1, 2, 3, 4, 5, 6, 7, 8, 9 }, math.random(2) == 1, {}
  for i = 0, 80 do
    local r, c = rows[i // 9 + 1], cols[i % 9 + 1]
    if flip then r, c = c, r end
    g[i + 1] = digits[(r * 3 + r // 3 + c) % 9 + 1]
  end
  return g
end

-- Returns the puzzle and its solution. Digits are taken away in pairs (which gives the usual
-- symmetric look) as long as there is only one solution; stops after maxMs.
function P.make(level, maxMs)
  local L, solution, start = P.LEVELS[level], fullGrid(), sys.millis()
  local g, left, order = {}, 81, {}
  for i = 1, 81 do g[i] = solution[i] end
  for i = 1, 41 do order[i] = i end
  for _, i in ipairs(shuffle(order)) do
    if left <= L.clues or sys.millis() - start > maxMs then break end
    local j = 82 - i
    g[i], g[j] = 0, 0
    if P.simple(g) or (L.guess and P.solutions(g) == 1) then left = left - (i == j and 1 or 2)
    else g[i], g[j] = solution[i], solution[j] end
  end
  return g, solution, left
end

return P
