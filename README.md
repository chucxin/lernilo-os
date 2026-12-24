# Lernilo OS

**English** | [Esperanto](README.eo.md)

A small phone-like system for the [M5Stack PaperS3](https://docs.m5stack.com/en/core/papers3),
an e-ink touch device with an ESP32-S3. The firmware is the system; the apps are Lua scripts on
the SD card.

**You can write your own apps in [Lua](https://www.lua.org/)**, a small language that is easy to
learn. An app is a folder with a few text files: no C++, no compiling, no flashing. One command sends
it to the device over WiFi and opens it. See [Write an app in Lua](#write-an-app-in-lua).

<p>
  <img src="docs/images/home.png" width="24%" alt="Home screen with the Weather, Sudoku and Settings icons">
  <img src="docs/images/weather.png" width="24%" alt="Weather app: the weather now, the next hours and seven days">
  <img src="docs/images/sudoku.png" width="24%" alt="Sudoku app: a puzzle in progress">
  <img src="docs/images/settings.png" width="24%" alt="Settings">
</p>

- Home screen with app icons, top bar with clock, WiFi and battery
- Six languages: English (default), Esperanto, Vietnamese, Simplified Chinese, Traditional
  Chinese, Korean
- Lua 5.4 for apps, with functions for drawing, buttons, an on-screen keyboard, storage, HTTPS, web pages
- Installing apps and updating the firmware over WiFi
- Sleep screens drawn by apps, which stay visible while the device is off

Two apps are included:

| App | What it does |
|---|---|
| `apps/vetero` (Weather) | The weather now, the next hours and seven days, for a town you choose. Also a sleep screen. |
| `apps/sudoku` | Makes Sudoku puzzles in three levels. Works offline. |

## Install on the M5Stack PaperS3

You need:

- an M5Stack PaperS3
- a microSD card formatted as FAT32
- a USB-C cable that carries data (some only charge)
- a Mac or Linux computer with [arduino-cli](https://arduino.github.io/arduino-cli/latest/installation/)
- a 2.4 GHz WiFi network

> **This replaces the firmware that is on the device now.** M5Stack links its factory firmware on the
> [PaperS3 page](https://docs.m5stack.com/en/core/papers3), if you want to go back.

### 1. Download Lernilo OS

Download this repository (green **Code** button, **Download ZIP**) and unpack it, or clone it with
git. Then open a terminal in its folder, the one with `ota.sh` in it.

### 2. Install the board and the libraries

```bash
arduino-cli core update-index --additional-urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
```

```bash
arduino-cli core install m5stack:esp32@3.3.7 --additional-urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
```

```bash
arduino-cli lib install M5Unified@0.3.0 M5GFX@0.3.0
```

Newer versions may work too; these are the ones it was made with.

### 3. Put the firmware on the device

1. Put the SD card in the device and connect the USB cable.
2. Hold the power button until the red light on the back blinks, then let go. The device is now in
   download mode.
3. Find its port, for example `/dev/cu.usbmodem1101` on a Mac or `/dev/ttyACM0` on Linux:

   ```bash
   arduino-cli board list
   ```

4. Compile and send the firmware, with your port in place of `<port>`. The first time takes a few
   minutes:

   ```bash
   arduino-cli compile -b m5stack:esp32:m5stack_papers3 --upload -p <port> lernilo-os
   ```

5. If the home screen doesn't appear by itself, press the power button once.

### 4. Connect to WiFi

Tap the WiFi icon at the top of the screen, choose your network and type the password. The computer
must be on the same network for the next steps.

### 5. Send the big font

The letters for Korean, Chinese and Vietnamese don't fit in the firmware, so they are sent once over
WiFi:

```bash
./ota.sh
```

It asks for the 6-digit key shown in **Settings** on the device. It also sends the firmware again,
which shows that wireless updates work; from now on you don't need the cable.

### 6. Install the apps

```bash
./app.sh install vetero sudoku
```

They appear on the home screen. Without the command line: open <http://lernilo.local/> and choose the
app's folder, or copy the folder to `/apoj/` on the SD card and restart the device.

### 7. Set the language and the time zone

The language is in **Settings** on the device. The time zone is on <http://lernilo.local/>.

<img src="docs/images/languages.png" width="24%" alt="The list of languages">

### If something goes wrong

| Problem | What to do |
|---|---|
| The port isn't in the list | Try another cable, then repeat the download mode step. |
| The upload can't connect | Put the device in download mode again and repeat the command. |
| `lernilo.local` isn't found | Use the address shown at the bottom of **Settings**: `LERNILO_URL=http://<address> ./ota.sh`. The same works for `app.sh`. |
| The device doesn't answer | It is probably asleep. Touch the screen or press the power button. |
| "Wrong key" | `rm ~/.lernilo-ota-key`, then run the command again and type the key from **Settings**. |
| "their flash area holds something else" | Older data is in the way of the font. Repeat step 3 with `-b m5stack:esp32:m5stack_papers3:EraseFlash=all`. This erases the device's whole flash memory, including the WiFi password and the key, but not the SD card. Then run `rm ~/.lernilo-ota-key` and continue from step 4. |

## Updating

Get the new version of this repository and run `./ota.sh`, then `./app.sh install vetero sudoku`. What
the apps saved is kept.

## Other devices

Lernilo OS has only been run on the **PaperS3**. Others need changes to the code:

| Device | What it would take |
|---|---|
| M5Stack M5Paper (v1.1) | The best candidate: same screen size and touch chip. It has an older processor, so the USB detection, SD card pins and power-off need changes. It doesn't compile as it is. |
| LilyGo T5 4.7" (ESP32-S3) | Same processor, memory and screen size, but it isn't an M5Stack device: the display, touch, battery and clock code needs replacing. Touch is required. |
| M5Stack PaperColor | Not a good fit. The firmware compiles, but the device has no touch screen, and a full refresh takes 15 to 30 seconds. |
| Kindle, Kobo and similar readers | No. They are a different kind of computer. |

In general a device needs an ESP32 with 16 MB flash and 8 MB PSRAM, a touch screen and an SD card
slot. The system and the apps are laid out for 540 x 960 pixels. Ports are welcome.

## Write an app in Lua

This is a complete app, a counter that remembers its number:

```lua
local app = {}
local count = store.get("count", 0)          -- saved values survive switching off

function app.draw()
  ui.title("My app")
  gfx.text(count, gfx.W / 2, 400, { size = 6, align = "center", valign = "middle" })
  ui.button(60, 600, gfx.W - 120, 110, "Add one", { size = 2, filled = true }, function()
    count = count + 1
    store.set("count", count)
    ui.redraw()
  end)
end

return app
```

The first command makes this app in `apps/hello/`; the second sends it to the device, opens it and
shows its output and errors:

```bash
./app.sh new hello
./app.sh run hello
```

Change `apps/hello/main.lua` and run the second command again to see the new version. Apps can also
have an icon, texts in several languages, a sleep screen and a web page, and can get data from the
internet.

[APP-GUIDE.md](APP-GUIDE.md) is the complete reference. It is written so that you can also give it
to an AI assistant and describe the app you want.

## What is where

| Path | What it is |
|---|---|
| `lernilo-os/` | The firmware (an Arduino sketch), with Lua in `src/lua/` |
| `apps/` | The apps |
| `assets/fonts.bin` | The big bitmap font, made by `tools/makefonts.py` |
| `app.sh` | Installs apps, shows their output, takes screenshots |
| `ota.sh` | Compiles the firmware and sends it over WiFi |

To add a language to the system, see the top of `lernilo-os/lang.h`.

## Security

Lernilo OS is meant for a home network you trust. The web server uses plain HTTP. Installing apps,
updates, screenshots and remote taps need the 6-digit key; the list of apps, the time zone setting
and the web pages of apps don't. The WiFi password is stored unencrypted on the device. Don't make
the device reachable from the internet, and only install apps you trust.

## Licences

Lernilo OS is under the [MIT licence](LICENSE). It includes work by others, under their own
licences (texts in [`licenses/`](licenses)):

| Part | Licence |
|---|---|
| [Lua 5.4](https://www.lua.org/), in `lernilo-os/src/lua/` | MIT |
| [Literata](https://github.com/googlefonts/literata), as bitmaps in `lernilo-os/bookfont.h` | SIL Open Font License 1.1 |
| [efont](http://openlab.ring.gr.jp/efont/), merged and with added Vietnamese letters in `assets/fonts.bin` | BSD 3-Clause |

The weather app uses [Open-Meteo](https://open-meteo.com/), whose data is under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) and whose free service is for
non-commercial use.

This is an independent project, not connected with M5Stack.
