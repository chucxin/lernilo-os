# Lernilo OS

[English](README.md) | **Esperanto**

Malgranda telefonsimila sistemo por la [M5Stack PaperS3](https://docs.m5stack.com/en/core/papers3),
tuŝebla aparato kun e-inka ekrano kaj ESP32-S3. La firmvaro estas la sistemo; la apoj estas
Lua-skriptoj sur la SD-karto.

**Vi povas verki proprajn apojn en [Lua](https://www.lua.org/)**, malgranda kaj facile lernebla
programlingvo. Apo estas dosierujo kun kelkaj tekstaj dosieroj: sen C++, sen kompilado, sen reinstalo
de la firmvaro. Unu komando sendas ĝin al la aparato per WiFi kaj malfermas ĝin. Vidu
[Verki apon en Lua](#verki-apon-en-lua).

<p>
  <img src="docs/images/home-eo.png" width="24%" alt="Hejma ekrano kun la ikonoj Vetero, Sudoku kaj Agordoj">
  <img src="docs/images/weather-eo.png" width="24%" alt="La apo Vetero: la nuna vetero, la venontaj horoj kaj sep tagoj">
  <img src="docs/images/sudoku-eo.png" width="24%" alt="La apo Sudoku: komencita ludo">
  <img src="docs/images/settings-eo.png" width="24%" alt="Agordoj">
</p>

- Hejma ekrano kun apikonoj, supra breto kun horloĝo, WiFi kaj baterio
- Ses lingvoj: la angla (defaŭlta), Esperanto, la vjetnama, la ĉina simpligita, la ĉina tradicia kaj
  la korea
- Lua 5.4 por apoj, kun funkcioj por desegnado, butonoj, surekrana klavaro, konservado, HTTPS, retpaĝoj
- Instalado de apoj kaj ĝisdatigo de la firmvaro per WiFi
- Dormekranoj desegnitaj de apoj, kiuj restas videblaj dum la aparato estas malŝaltita

Du apoj estas inkluzivitaj:

| Apo | Kion ĝi faras |
|---|---|
| `apps/vetero` (Vetero) | La nuna vetero, la venontaj horoj kaj sep tagoj, por urbo elektita de vi. Ankaŭ dormekrano. |
| `apps/sudoku` | Kreas sudokojn en tri niveloj. Funkcias sen interreto. |

## Instali sur la M5Stack PaperS3

Vi bezonas:

- M5Stack PaperS3
- microSD-karton formatitan kiel FAT32
- USB-C-kablon, kiu transdonas datumojn (iuj nur ŝargas)
- komputilon kun macOS aŭ Linukso kaj [arduino-cli](https://arduino.github.io/arduino-cli/latest/installation/)
- WiFi-reton de 2,4 GHz

> **Tio anstataŭigas la nunan firmvaron de la aparato.** Se vi volos reveni, M5Stack ligas al sia
> fabrika firmvaro en la [paĝo pri PaperS3](https://docs.m5stack.com/en/core/papers3).

### 1. Elŝutu Lernilo OS

Elŝutu ĉi tiun deponejon (verda butono **Code**, poste **Download ZIP**) kaj malpaku ĝin, aŭ klonu ĝin
per git. Poste malfermu terminalon en ĝia dosierujo, tiu, en kiu troviĝas `ota.sh`.

### 2. Instalu la subtenon de la aparato kaj la bibliotekojn

```bash
arduino-cli core update-index --additional-urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
```

```bash
arduino-cli core install m5stack:esp32@3.3.7 --additional-urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
```

```bash
arduino-cli lib install M5Unified@0.3.0 M5GFX@0.3.0
```

Eble funkcias ankaŭ pli novaj versioj; per ĉi tiuj la sistemo estis farita.

### 3. Metu la firmvaron sur la aparaton

1. Metu la SD-karton en la aparaton kaj konektu la USB-kablon.
2. Tenu la ŝaltbutonon premita, ĝis la ruĝa lampo sur la malantaŭo ekpalpebrumas, kaj lasu ĝin. La
   aparato nun estas en elŝuta reĝimo.
3. Trovu ĝian pordon, ekzemple `/dev/cu.usbmodem1101` en macOS aŭ `/dev/ttyACM0` en Linukso:

   ```bash
   arduino-cli board list
   ```

4. Kompilu kaj sendu la firmvaron, kun via pordo anstataŭ `<port>`. La unua fojo daŭras kelkajn
   minutojn:

   ```bash
   arduino-cli compile -b m5stack:esp32:m5stack_papers3 --upload -p <port> lernilo-os
   ```

5. Se la hejma ekrano ne aperas mem, premu la ŝaltbutonon unu fojon.

### 4. Konektu al WiFi

Tuŝu la WiFi-ikonon supre sur la ekrano, elektu vian reton kaj tajpu la pasvorton. Por la sekvaj paŝoj
la komputilo devas esti en la sama reto.

### 5. Elektu Esperanton

La aparato komence uzas la anglan. Tuŝu **Settings** en la hejma ekrano, poste la butonon sub
**Language**, kaj elektu **Esperanto**. De nun tiu ekrano nomiĝas **Agordoj**.

<img src="docs/images/languages.png" width="24%" alt="La listo de lingvoj">

### 6. Sendu la grandan tiparon

La koreaj, ĉinaj kaj vjetnamaj literoj ne havas lokon en la firmvaro, do ili estas senditaj unu fojon
per WiFi:

```bash
./ota.sh
```

Ĝi petas la 6-ciferan ŝlosilon montratan en **Agordoj** sur la aparato. Ĝi ankaŭ resendas la firmvaron,
kio montras, ke sendrataj ĝisdatigoj funkcias; de nun vi ne bezonas la kablon. (La mesaĝoj de la
skriptoj estas en la angla.)

### 7. Instalu la apojn

```bash
./app.sh install vetero sudoku
```

Ili aperas sur la hejma ekrano. Sen la komandlinio: malfermu <http://lernilo.local/> kaj elektu la
dosierujon de la apo, aŭ kopiu la dosierujon al `/apoj/` sur la SD-karto kaj restartigu la aparaton.

### 8. Elektu la horzonon

Vi trovas ĝin ĉe <http://lernilo.local/>.

### Se io misfunkcias

| Problemo | Kion fari |
|---|---|
| La pordo ne estas en la listo | Provu alian kablon, poste ripetu la paŝon pri la elŝuta reĝimo. |
| La sendado ne povas konektiĝi | Remetu la aparaton en elŝutan reĝimon kaj ripetu la komandon. |
| `lernilo.local` ne troviĝas | Uzu la adreson montratan malsupre en **Agordoj**: `LERNILO_URL=http://<adreso> ./ota.sh`. Same por `app.sh`. |
| La aparato ne respondas | Ĝi verŝajne dormas. Tuŝu la ekranon aŭ premu la ŝaltbutonon. |
| "Wrong key" (malĝusta ŝlosilo) | `rm ~/.lernilo-ota-key`, poste ripetu la komandon kaj tajpu la ŝlosilon el **Agordoj**. |
| "their flash area holds something else" | Pli malnovaj datumoj okupas la lokon de la tiparo. Ripetu paŝon 3 kun `-b m5stack:esp32:m5stack_papers3:EraseFlash=all`. Tio forviŝas la tutan fulmmemoron de la aparato, ankaŭ la WiFi-pasvorton kaj la ŝlosilon, sed ne la SD-karton. Poste rulu `rm ~/.lernilo-ota-key` kaj daŭrigu de paŝo 4. |

## Ĝisdatigi

Prenu la novan version de ĉi tiu deponejo kaj rulu `./ota.sh`, poste `./app.sh install vetero sudoku`.
Tio, kion la apoj konservis, restas.

## Aliaj aparatoj

Lernilo OS ĝis nun ruliĝis nur sur la **PaperS3**. Aliaj bezonas ŝanĝojn en la kodo:

| Aparato | Kio necesus |
|---|---|
| M5Stack M5Paper (v1.1) | La plej bona kandidato: sama ekrangrando kaj sama ĉipo por tuŝoj. Ĝi havas pli malnovan procesoron, do la detekto de USB, la SD-pingloj kaj la malŝaltado bezonas ŝanĝojn. Nuntempe la kodo ne kompiliĝas por ĝi. |
| LilyGo T5 4.7" (ESP32-S3) | Samaj procesoro, memoro kaj ekrangrando, sed ĝi ne estas aparato de M5Stack: la kodo por ekrano, tuŝo, baterio kaj horloĝo devas esti anstataŭigita. Tuŝekrano estas necesa. |
| M5Stack PaperColor | Ne bone taŭgas. La firmvaro kompiliĝas, sed la aparato ne havas tuŝekranon, kaj plena refreŝigo daŭras 15 ĝis 30 sekundojn. |
| Kindle, Kobo kaj similaj legiloj | Ne. Ili estas alispecaj komputiloj. |

Ĝenerale aparato bezonas ESP32 kun 16 MB da fulmmemoro kaj 8 MB da PSRAM, tuŝekranon kaj ingon por
SD-karto. La sistemo kaj la apoj estas aranĝitaj por 540 x 960 bilderoj. Adaptoj por aliaj aparatoj
estas bonvenaj.

## Verki apon en Lua

Jen kompleta apo, nombrilo, kiu memoras sian nombron:

```lua
local app = {}
local count = store.get("count", 0)          -- konservitaj valoroj restas post malŝalto

function app.draw()
  ui.title("Mia apo")
  gfx.text(count, gfx.W / 2, 400, { size = 6, align = "center", valign = "middle" })
  ui.button(60, 600, gfx.W - 120, 110, "Plus unu", { size = 2, filled = true }, function()
    count = count + 1
    store.set("count", count)
    ui.redraw()
  end)
end

return app
```

La unua komando kreas tian apon (kun anglaj tekstoj) en `apps/hello/`; la dua sendas ĝin al la aparato,
malfermas ĝin kaj montras ĝian eligon kaj erarojn:

```bash
./app.sh new hello
./app.sh run hello
```

Ŝanĝu `apps/hello/main.lua` kaj rulu la duan komandon denove por vidi la novan version. Apoj povas havi
ankaŭ ikonon, tekstojn en pluraj lingvoj, dormekranon kaj retpaĝon, kaj preni datumojn el la interreto.

[APP-GUIDE.md](APP-GUIDE.md) (en la angla) estas la kompleta gvidilo. Ĝi estas verkita tiel, ke vi povas
ankaŭ doni ĝin al AI-asistanto kaj priskribi la apon, kiun vi volas.

## Kio estas kie

| Loko | Kio ĝi estas |
|---|---|
| `lernilo-os/` | La firmvaro (Arduino-programo), kun Lua en `src/lua/` |
| `apps/` | La apoj |
| `assets/fonts.bin` | La granda bitmapa tiparo, farita per `tools/makefonts.py` |
| `app.sh` | Instalas apojn, montras ilian eligon, faras ekrankopiojn |
| `ota.sh` | Kompilas la firmvaron kaj sendas ĝin per WiFi |

Por aldoni lingvon al la sistemo, vidu la komencon de `lernilo-os/lang.h`.

## Sekureco

Lernilo OS estas farita por hejma reto, kiun vi fidas. La retservilo uzas neĉifritan HTTP. Instalado de
apoj, ĝisdatigoj, ekrankopioj kaj foraj tuŝoj bezonas la 6-ciferan ŝlosilon; la listo de apoj, la agordo
de la horzono kaj la retpaĝoj de apoj ne bezonas ĝin. La WiFi-pasvorto estas konservita neĉifrita en la
aparato. Ne faru la aparaton atingebla el la interreto, kaj instalu nur apojn, kiujn vi fidas.

## Permesiloj

Lernilo OS estas sub la [permesilo MIT](LICENSE). Ĝi enhavas verkojn de aliaj, sub iliaj propraj
permesiloj (la tekstoj estas en [`licenses/`](licenses)):

| Parto | Permesilo |
|---|---|
| [Lua 5.4](https://www.lua.org/), en `lernilo-os/src/lua/` | MIT |
| [Literata](https://github.com/googlefonts/literata), kiel bitmapoj en `lernilo-os/bookfont.h` | SIL Open Font License 1.1 |
| [efont](http://openlab.ring.gr.jp/efont/), kunigita kaj kun aldonitaj vjetnamaj literoj en `assets/fonts.bin` | BSD 3-Clause |

La veterapo uzas [Open-Meteo](https://open-meteo.com/), kies datumoj estas sub
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) kaj kies senpaga servo estas por nekomerca uzo.

Ĉi tio estas sendependa projekto, ne ligita al M5Stack.
