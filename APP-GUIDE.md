# Writing apps for Lernilo OS

An app is a folder with a few text files. It runs from the SD card, so adding or changing
one never needs a firmware update. Apps are written in Lua 5.4.

This file is the complete reference. To have Claude write an app, give it this file and
describe what you want.

## Your first app

```bash
./app.sh new hello      # makes apps/hello/ with a small working example
./app.sh run hello      # sends it, opens it, and shows its output
```

Edit `apps/hello/main.lua`, run the second command again, and the new version is on the
screen. The device must be awake and on WiFi. The first time, it asks for the key shown in
**Settings** on the device.

```lua
local app = {}
local count = store.get("count", 0)          -- saved values survive switching off

function app.draw()                          -- draws the whole screen
  ui.title("My app")
  gfx.text(count, gfx.W / 2, 400, { size = 6, align = "center", valign = "middle" })
  ui.button(60, 600, gfx.W - 120, 110, "Add one", { size = 2, filled = true }, function()
    count = count + 1
    store.set("count", count)
    ui.redraw()                              -- ask for app.draw() to run again
  end)
end

return app                                   -- main.lua must end with this
```

The pattern is always the same: keep your data in variables, draw everything from them in
`app.draw()`, and when something changes, update the variables and call `ui.redraw()`.

## Files of an app

`apps/<name>/` on your computer becomes `/apoj/<name>/` on the SD card. The name may have a-z, 0-9
and `-`; other files may have letters, digits and `. _ -`.

| File | What it is |
|---|---|
| `main.lua` | The app. Required. |
| `app.txt` | Name and settings, one `key=value` per line. |
| `icon.lua` | Draws the icon on the home screen. Without it, the first letter is shown. |
| `lang.lua` | The app's texts in several languages, see [Languages](#languages). |
| `sleep.lua` | Draws the sleep screen, if the user picks this app in Settings. |
| `web.lua`, `web/` | A web page and requests, for managing the app from a computer. |
| other `.lua` files | Shared code: `local W = require "words"` loads `words.lua`. |
| `data/` | Made on the device. What the app saves; kept when you update the app. |

An `app.txt` that uses every key:

```
name=Notes
name.ko=메모
version=1.0
order=50
access=/notes
page=/notes
api=/api/notes
```

| Key | Meaning |
|---|---|
| `name` | The name under the icon. The only one you need at first. |
| `name.en`, `name.vi` ... | The name in one language, if it differs. |
| `version` | Shown on the web page. |
| `order` | Position on the home screen: small numbers first, 100 if left out. |
| `access` | Files or folders outside `data/` that the app may use, separated by commas. |
| `page` | Web address that shows `web/index.html`. |
| `api` | Web addresses handled by `web.lua`, separated by commas. |

Lines starting with `#` are skipped.

## Events

All are optional functions of the table that `main.lua` returns.

| Function | When |
|---|---|
| `app.open(resumed)` | Once at the start. `resumed` is true when continuing after the device was off. |
| `app.draw()` | To draw the screen, which is already white. The top bar is added afterwards. |
| `app.tap(x, y)` | A tap that didn't hit a button or `ui.area`. |
| `app.hold(x, y)` | A long press (0.6 s). Without it, a long press counts as a tap. |
| `app.swipe(dir)` | `"left"`, `"right"`, `"up"` or `"down"`: the direction the finger moved. |
| `app.press(x, y)` | A finger touches the screen. Return `true` to follow it yourself, for drawing or sliders. |
| `app.move(x, y)`, `app.release(x, y)` | Follow after `press` returned `true`; there is no tap or swipe then. |
| `app.save()` | Before sleep, switching off, updates, and leaving the app. |
| `app.close()` | The app is being left. |
| `app.changed()` | `web.lua` handled a request that may have changed the app's files. |

## Drawing: `gfx`

The screen is 540 x 960 (`gfx.W`, `gfx.H`), with 0,0 at the top left. The top bar covers
y 0 to 69 (`ui.BAR` = 70). Colours are greys from 0 (black) to 255 (white), or `gfx.BLACK`,
`gfx.DARK`, `gfx.LIGHT`, `gfx.WHITE`; the default is black.

| Function | Draws |
|---|---|
| `gfx.rect(x, y, w, h, color, radius)` | Filled rectangle |
| `gfx.frame(x, y, w, h, color, radius, thickness)` | Outline |
| `gfx.line(x0, y0, x1, y1, width, color)` | Line |
| `gfx.circle(x, y, r, color)` | Filled circle |
| `gfx.ring(x, y, r, color, thickness)` | Circle outline |
| `gfx.arc(x, y, r0, r1, a0, a1, color)` | Part of a ring, degrees clockwise from the right |
| `gfx.triangle(x0, y0, x1, y1, x2, y2, color)` | Filled triangle |
| `gfx.image(file, x, y, maxW, maxH)` | PNG or JPG from the app folder or `data/`, sized to fit |
| `gfx.text(text, x, y, style)` | One line; returns its width |
| `gfx.textbox(text, x, y, w, style)` | Text wrapped to width w; returns the y below it |
| `gfx.clear(color)` | Fills the screen |

A text style is a table; every field is optional:

| Field | Values |
|---|---|
| `size` | Factor of 24 px: 1, 1.5, 2 ... (`font = "book"`: 1 to 4) |
| `align` | `"left"`, `"center"`, `"right"`: where x is |
| `valign` | `"top"`, `"middle"`, `"bottom"`, `"baseline"`: where y is |
| `color` | Grey 0 to 255 |
| `max` | Shorten with "..." to this many pixels |
| `font` | `"ui"` (default) or `"book"`, a serif font for reading |
| `lines`, `lineHeight` | For `gfx.textbox` and `gfx.wrap`: most lines, and their distance |

`gfx.width(text, style)` measures, `gfx.wrap(text, w, style)` returns a table of lines,
`gfx.lineHeight(style)` gives the line height. Esperanto, Vietnamese, Korean,
Chinese (simplified and traditional) and Japanese letters work. Emoji don't: draw symbols with
shapes. `gfx.fit(text, size, w)` returns the size, or a smaller one that fits the width; buttons and
titles do this by themselves.

## Screen and buttons: `ui`

| Function | What it does |
|---|---|
| `ui.redraw(mode)` | Draws the screen again after this event. Modes below. |
| `ui.button(x, y, w, h, label, style, fn)` | A button. Style: `{ filled = true, size = 1.5 }`; may be left out. |
| `ui.area(x, y, w, h, fn)` | An invisible button. Later ones lie on top. |
| `ui.title(text, {label, fn}, {label, fn, false})` | Title row (y 70 to 159) with up to two buttons; `false` = white button |
| `ui.label(text, y)` | Small grey heading |
| `ui.busy(text)` | A message box, shown at once until the next redraw. Use it before slow work. |
| `ui.keyboard { title=, text=, ok=, done=function(text) end }` | On-screen keyboard. `text` is nil if cancelled. |
| `ui.paint(mode, fn)` | Runs drawing code now, without clearing. For small changes outside `app.draw()`. |
| `ui.after(seconds, fn)`, `ui.every(seconds, fn)` | Timers. `ui.cancel(timer)` stops one. |
| `ui.fullscreen(true)` | Hides the top bar. Leave the user a way back! |
| `ui.home()` | Leaves the app |

Call `ui.button`, `ui.area` and `ui.title` inside `app.draw()`: each redraw starts without
buttons.

Drawing modes, for `ui.redraw` and `ui.paint`:

| Mode | Use |
|---|---|
| `"normal"` | The default. Quick, and leaves faint traces. |
| `"full"` | Flashes and cleans the screen. For a new page. Happens by itself every 15 redraws (`ui.cleanEvery`). |
| `"fast"` | Black and white only. For following a finger. |

## Languages

The user picks the language in the settings. To follow it, put the texts of your app in `lang.lua`:

```lua
return {
  en = { title = "My app", plus = "Add one", total = "%s in all" },
  eo = { title = "Mia apo", plus = "Plus unu", total = "%s entute" },
  ["zh-Hans"] = { title = "我的应用" },
}
```

and write `tr("title")` instead of the text, or `tr("total", count)` to fill in `%s`. A text that is
missing in the chosen language comes from `en`, then `eo`, so you can begin with one language.
(Where `tr` fills something in, write a percent sign as `%%`.) `tr` also returns tables, handy for
the days of the week. The words on the on-screen keyboard are translated by the OS.

In `app.txt`, `name.vi=Thời tiết` gives the name in one language; the codes are those of `sys.lang()`.
Look at your screens in every language: Vietnamese and Esperanto are often the longest.

## Saving: `store` and `fs`

For most apps `store` is enough. It keeps numbers, texts, true/false and tables:

```lua
store.set("city", { name = "Seoul", lat = 37.57 })
local city = store.get("city")              -- nil if never set
local size = store.get("size", 2)           -- 2 if never set
store.setAll({ a = 1, b = 2 })              -- several at once: one write instead of two
```

Tables come back as they were, except that number keys become texts unless the table is a
plain list.

`fs` works with whole files. Names without `/` in front are in the app's `data/` folder;
others need `access=` in `app.txt`.

`fs.read(name)`, `fs.write(name, text)`, `fs.append(name, text)`, `fs.exists(name)`,
`fs.remove(name)`, `fs.rename(from, to)`, `fs.mkdir(name)`, and `fs.list(name)`, which
returns `{ {name=, size=, dir=}, ... }`. `read` and `write` give `nil` and an error text when
they fail. `sys.asset("file.txt")` reads a file from the app folder itself.

## Internet: `http` and `json`

```lua
if not sys.online() then return end
ui.busy("Loading...")
local body, status = http.get("https://api.example.org/data?x=1")
if not body then sys.log(status) return end  -- then status is the error text
if status == 200 then
  local data, err = json.decode(body)       -- nil, err if it isn't valid JSON
end
```

`http.get(url, { headers = {...}, timeout = 10 })`, `http.post(url, body, options)`,
`json.encode(value)`. HTTPS certificates are checked. The app waits during a request, and a
reply can have at most 1 MB. Don't put passwords or keys in an app you share.

## Device: `sys`

| Function | Gives |
|---|---|
| `print(...)` or `sys.log(...)` | Writes to the log (`./app.sh log`) |
| `sys.online()`, `sys.ip()` | WiFi connected? IP address or nil |
| `sys.lang()` | The language of the device: `en` (the default), `eo`, `vi`, `zh-Hans`, `zh-Hant` or `ko` |
| `sys.battery()` | Percent, charging |
| `sys.today()` | Day number, good for counting days; nil if the clock isn't set |
| `sys.dayToDate(n)`, `sys.dateToDay("2026-12-22")` | Convert day numbers |
| `os.time()`, `os.date("%H:%M")` | As in normal Lua |
| `sys.millis()` | Milliseconds since the start |
| `sys.beep(frequency, ms)` | A sound |
| `sys.keepAwake(seconds)` | Don't sleep for this long (at most 2 hours) |
| `sys.memory()` | Bytes used, and the limit |

## Long texts: `textdoc`

`local doc = textdoc.open("book.txt", { size = 2 })` splits a text file of up to 4 MB into
pages. Then: `doc:pages()`, `doc:draw(page)`, `doc:setSize(1..4)`, `doc:offset(page)` and
`doc:pageAt(offset)` to remember a place, `doc:chapters()`, `doc:length()`, `doc:close()`.
A line starting with the byte 1 is a heading; one starting with a form feed (`\f`) begins a
new page. Draw it with `ui.fullscreen(true)`.

## Icon, sleep screen, web

**icon.lua** runs each time the home screen is drawn. The light grey tile is already there
(its colour is `gfx.TILE`), so draw in black. It may return a badge text or number.

```lua
local x, y, size = ...                       -- size is 150
gfx.circle(x + size / 2, y + size / 2, 40, gfx.BLACK)
return store.get("todo", 0)                  -- the badge; nil or 0 = none
```

**sleep.lua** draws the screen that stays visible while the device is off. `local bottom = ...`
is the height you can use; the last 90 pixels belong to the OS.

**web.lua** handles the addresses in `api=`. It runs on its own for each request, also when
the app isn't open, so read and write files; variables of `main.lua` aren't there.

```lua
return function(req)                         -- req.method, req.path, req.args, req.body
  if req.method == "POST" then store.set("note", req.body) return 200, "ok" end
  return 200, { note = store.get("note") }   -- status, text (or a table, sent as JSON), type, headers
end
```

A file sent as a multipart form arrives in `data/`; `req.file` is its name. Move it with
`fs.rename`, or it is deleted. Anyone on the same WiFi can use these addresses.

## Finding mistakes

When an app has an error, the device shows the file, the line and the message, with a button
to try again. The same text is in the log.

```bash
./app.sh run <name>          # install, open, show print() output and errors
./app.sh log                 # the log, and memory use
./app.sh shot screen.png     # a picture of the screen
./app.sh tap 270 500         # tap; with four numbers, a swipe
```

`shot` and `tap` let a coding agent such as Claude Code see and try the app by itself.

## Limits and habits for e-ink

- Each script may use 4 MB of memory and 15 seconds per event (waiting for the internet
  doesn't count). Then it is stopped with an error.
- If an app still manages to freeze the device, the device restarts by itself after about two minutes.
- A redraw takes a noticeable moment, so avoid animation, and don't redraw more often than needed.
- Make buttons at least 60 pixels high, and text at least size 1.
- `ui.every` stops while the device sleeps.
- Only one app runs at a time. Leaving it ends it; put what matters in `store`.
- Left out of Lua: `io`, `debug`, `os.execute`, `os.remove` and similar.

## Examples to copy from

- `apps/vetero`: internet, keyboard, timers, icons from shapes, sleep screen, `lang.lua` with tables.
- `apps/sudoku`: a game without internet, saving the game, a second Lua file.

## Installing without the command line

Open `http://lernilo.local/`, type the key, and choose the app's folder. Or copy the folder
to `/apoj/` on the SD card and restart the device.
