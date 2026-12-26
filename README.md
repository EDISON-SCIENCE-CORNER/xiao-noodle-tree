# XIAO Noodle Tree 🎄

A 3D-printed spiral Christmas tree lit by **8 LED noodles** and a **WS2812B star**, driven by a **Seeed Studio XIAO ESP32S3**.
The XIAO hosts its own **web app** — dim each colour, pick patterns and watch a **live 3D preview** of the tree from your phone.

### ▶️ [Watch it working (YouTube Short)](https://youtube.com/shorts/lTwiq9BHMDk)

<p align="center">
  <a href="https://youtube.com/shorts/lTwiq9BHMDk"><img src="https://img.youtube.com/vi/lTwiq9BHMDk/hqdefault.jpg" width="420" alt="Watch the XIAO Noodle Tree on YouTube"></a>
  &nbsp;
  <img src="images/tree.jpg" width="300" alt="XIAO Noodle Tree lit up">
</p>

---

## Features

- **8 LED noodles on 8 PWM channels** — 4 green inner spirals (one brightness) + red, white, blue and yellow outer spirals (each its own brightness)
- **WS2812B star** — colour presets, rainbow mode, own brightness, twinkles with the pattern
- **10 patterns** — Steady, Breathe, Spin, Twinkle, Heartbeat, Candle, Swap, Comet, Sparkle, Sequence, with a speed control
- **Web app served by the XIAO** — works with no internet (falls back to its own hotspot)
- **Live 3D preview** — the app draws the real tree geometry and glows each noodle with the actual output
- **Push button + slide switch** — next pattern / power, synced with the app
- **Settings saved** across power cycles
- **18 kHz PWM** — no flicker on camera
- **Seeed logo base cover** and a combined cone + star topper (two halves, LED inside)
- Optional **LiPo** on the XIAO battery pads

<p align="center"><img src="docs/web_app.png" width="900" alt="Web app with live 3D preview"></p>

---

## Gallery

| | |
|---|---|
| ![Tree on desk](images/tree_desktop.jpg) | ![3D printed parts](images/3d_printed_parts.jpg) |
| ![Components](images/components.jpg) | ![Transistor driver](images/transistor_driver.jpg) |
| ![Assembled circuit](images/assembled_circuit.jpg) | ![Circuit in the base](images/circuit_in_base.jpg) |

---

## Bill of materials

| Qty | Part | Notes |
|---|---|---|
| 1 | Seeed Studio XIAO ESP32S3 | |
| 8 | LED noodle, 280 mm | 4 × green, 1 × red, white, blue, yellow (≈200 mA each at full brightness) |
| 1 | WS2812B 5 mm through-hole LED | star |
| 8 | NPN transistor — **BC337 / S8050** recommended | BC547 works but is only rated 100 mA |
| 8 | 10 Ω 1 W resistor | noodle current limit — R = (5 V − Vf) / 0.2 A |
| 8 | 220 Ω resistor | transistor base |
| 8 | 10 kΩ resistor | base pull-down (keeps noodles off at boot) |
| 1 | 330 Ω resistor | WS2812B data line |
| 1 | 100 nF capacitor | across the WS2812B supply |
| 1 | SS14 Schottky diode | 5 V supply → XIAO 5V pin |
| 1 | Slide switch (SPDT, mini) | |
| 1 | 6 × 6 mm tactile button | |
| 1 | 3.7 V 1S LiPo (optional) | e.g. 603450, on the XIAO BAT pads |
| 1 | 5 V 3 A USB-C power input | the noodles draw ~1.6 A at full brightness |
| – | Perfboard, wire, heat-shrink, M3 screws/nuts | |

---

## 3D printed parts

All files are in [`3d-files/`](3d-files) (STEP versions in [`3d-files/STEP`](3d-files/STEP)).

| File | Qty | Notes |
|---|---|---|
| `Tree_210mm_280mmLED.stl` | 1 | 210 mm tall tree; all 8 channels are 263 mm long to suit 280 mm noodles |
| `Star_Topper_Front.stl` / `Star_Topper_Back.stl` | 1 each | cone + star in two halves with a 5 mm LED pocket; join with 1.75 mm filament pins |
| `Tree_Holder_XIAO.stl` | 1 | base with XIAO pocket, USB-C opening, slide switch and button pockets |
| `Bottom_Cover_Seeed.stl` | 1 | solid cover with raised Seeed logo |
| `Seeed_Logo_Only.stl` | – | optional, for a two-colour logo print |

White or translucent PLA lets the noodles and the star glow best.

---

## Wiring

![Wiring diagram](docs/wiring_diagram.png)

| XIAO pin | Connects to |
|---|---|
| D0 · D1 · D2 · D3 | green noodles (inner spirals) — via transistor |
| D4 · D5 · D6 · D7 | red · white · blue · yellow noodles (outer spirals) — via transistor |
| D8 | WS2812B DIN (through 330 Ω) |
| D9 | slide switch → GND |
| D10 | push button → GND |
| 5V | 5 V supply through SS14 diode |
| BAT+ / BAT− | 3.7 V LiPo (optional, pads on the back) |

**Each noodle channel:** `+5V → 10 Ω → noodle + … noodle − → collector`, `emitter → GND`, `XIAO pin → 220 Ω → base`, `10 kΩ base → GND`.

> The LiPo only keeps the XIAO and web app running — the noodles need the 5 V USB-C supply.

---

## Firmware

1. Install **Arduino IDE** and the **esp32 by Espressif** boards package **v3.x**.
2. Open [`firmware/NoodleTree/NoodleTree.ino`](firmware/NoodleTree/NoodleTree.ino) and set `WIFI_SSID` / `WIFI_PASS`.
3. Tools → Board → **XIAO_ESP32S3**, and keep **USB CDC On Boot: Enabled** (D6/D7 are used as PWM).
4. Upload, open the Serial Monitor (115200) and note the IP address.
5. Open **http://noodletree.local** (or the IP) on your phone.
   No WiFi? The tree starts a hotspot **NoodleTree** (password `12345678`) → **http://192.168.4.1**.

No extra libraries are needed — the web server, PWM and WS2812B (`rgbLedWrite`) are all in the ESP32 core.

**Diagnostics:** `http://noodletree.local/diag` shows the real PWM frequency and duty on every pin; `/diag?full=1` forces all channels to 100 % for 10 s.

---

## Assembly

1. **Print** the parts (see above).
2. **Build the driver board** — 8 transistors with their 220 Ω / 10 kΩ resistors on perfboard.
3. **Wire** the noodles through their 10 Ω resistors to +5V, and their − leads to the collectors.
4. **Fit the XIAO** in its pocket so the USB-C lines up with the opening; add the switch, button and LiPo.
5. **Thread the noodles** into the spiral channels — inner spirals green, outer spirals red/white/blue/yellow.
6. **Star topper** — put the WS2812B in the pocket, run its wires down the cone, pin and glue the two halves.
7. **Close the base** with the Seeed cover, flash the firmware and enjoy.

---

## Notes

- **Transistors:** BC547 is rated 100 mA — it works but limits brightness and can get warm. BC337 / S8050 (same pinout) handle the full 200 mA.
- **PWM:** 18 kHz × 11-bit fits the ESP32-S3's 40 MHz LEDC clock (20 kHz × 11-bit does not).
- **Power:** 8 × 200 mA ≈ 1.6 A — don't run the noodle current through the XIAO's USB-C.

---

## Credits & license

- Remix of the **[LED Noodle Holiday Tree](https://learn.adafruit.com/led-noodle-tree)** by the **Ruiz Brothers / Adafruit**, licensed CC BY-SA.
  Changes: 210 mm tree re-spun for 280 mm noodles, cone + star topper with WS2812B pocket, XIAO ESP32S3 base with switch/button, solid Seeed-logo cover, new firmware and web app.
- **3D files** (`3d-files/`): [CC BY-SA 4.0](LICENSE-3D) — same as the original.
- **Firmware, web app and docs:** [MIT](LICENSE).
- Seeed and XIAO are trademarks of Seeed Technology Co., Ltd.

Made by **Rajesh KT** — [Edison Science Corner on YouTube](https://www.youtube.com/@EDISON_SCIENCE_CORNER) · [Hackster](https://www.hackster.io/e_s_c) · [Buy me a coffee](https://buymeacoffee.com/esclabs)
