# RC-TX Bluetooth

Add Bluetooth to a BetaFPV RC transmitter with an **ESP32-C3**: it reads stick
commands from the TX over **CRSF** and presents them to your laptop as a
**BLE HID Game Pad**, so you can fly **Uncrashed** (or any SDL game) on the
desk instead of in the field.

```
 BetaFPV TX        ESP32-C3                       macOS / laptop
 ┌──────────┐  CRSF   ┌───────────────┐  BLE HID  ┌───────────────┐
 │ sticks   │ ───────▶│ parse + map    │ ─────────▶│  "RC-TX       │
 │ -> CRSF  │  UART   │ (4 axes +      │  gamepad  │   Game Pad"   │
 │  port    │ 420k    │  11 buttons)   │           │  -> Uncrashed │
 └──────────┘         └───────────────┘           └───────────────┘
```

The ESP32-C3 speaks **BLE only** (no classic Bluetooth), so "Bluetooth HID" is
BLE-HID over GATT (the HOGP profile) via the NimBLE stack.

> **Heads-up (macOS):** macOS reliably accepts BLE **keyboard / mouse**, but its
> support for a *generic* BLE **gamepad** is inconsistent — SDL / Uncrashed may
> or may not enumerate a custom HID gamepad. This is the build to try first
> (it's what you asked for, needs no host software). If macOS won't show it as a
> controller, see **Fallback: host bridge** at the bottom.

---

## 1. Hardware

You need an **ESP32-C3** dev board (USB-C, BLE) and a BetaFPV TX that can hand
out CRSF. CRSF is a 3.3 V serial stream; **ELRS default baud is 420000**.

### Wiring

The TX's debug / CRSF port is wired into the ESP32-C3's **UART1**:

```
   TX debug port            ESP32-C3
   ─────────────            ─────────
   data out (RX side)  ──▶  GPIO8  (CRSF_RX_PIN)
   data in  (TX side)  ◀──  GPIO9  (CRSF_TX_PIN)   ; optional, see below
   3V3            ──────▶  3V3
   GND            ──────▶  GND
```

* **Data out from the TX → C3 GPIO8.** This is the only wire you strictly need.
* **C3 GPIO9 → TX data in** is only needed if the link talks back (telemetry,
  handshake). A CRSF-sticks-only link works with just the first wire — set
  `CRSF_TX_PIN = -1` in `config.h` to disable it.
* **5 V ports:** the C3 GPIOs are 3.3 V. If your TX debug port is 5 V, put a
  3.3 V logic-level converter on the TX→C3 line. Do **not** connect 5 V to a C3
  pin.

> Where is the CRSF port? On most BetaFPV TXs it's a 3.5 mm **debug** socket or a
> pin header labelled `CRSF` / `S` / `UART`, and/or the **ELRS module's** serial
> (`S`) port. The module's CRSF output is a fine source. Confirm against your
> TX's manual; pins and baud live in `include/config.h`.

---

## 2. Configure

Edit **`include/config.h`** — the only file that needs tuning:

| Knob | What it does |
|------|--------------|
| `CRSF_RX_PIN` / `CRSF_TX_PIN` | UART1 pins (default GPIO8 / GPIO9) |
| `CRSF_BAUD` | Baud rate (default `420000`) |
| `AXIS_*_CH` | Which CRSF channel each stick axis reads |
| `AXIS_*_INVERT` | Mirror an axis that reads backwards |
| `BTN_CH[11]` | Which channel presses each aux button (0 = unused) |
| `BTN_THRESHOLD` | Channel value that counts as "high" (button pressed) |
| `SAFE_ON_LOSS` | `0` = hold last values on signal loss; `1` = neutralise |
| `CH_MIN/MAX/CENTER/HALF` | Input range if your TX differs from ELRS defaults |

Default stick mapping (Mode 2): **X=roll (CH1), Y=pitch (CH2),
Z=throttle (CH3), RZ=yaw (CH4)**.

---

## 3. Build & flash

### PlatformIO (recommended)

```sh
pio run                 # compile
pio run -t upload       # flash over USB
pio device monitor      # open the USB serial console (115200)
```

Requires the [PlatformIO Core](https://platformio.org/install/ide) or the
PlatformIO IDE extension. `platformio.ini` targets `esp32-c3-devkitm-1` and
pulls in `NimBLE-Arduino`.

### Arduino IDE

Board: **ESP32 Arduino → ESP32C3 Dev Module**. Install
**NimBLE-Arduino** via the Library Manager, then open `src/` as a sketch
(`main.cpp` is the entry point; `crsf.cpp` / `gamepad.cpp` are its helpers).
Set **Tools → Port** to your C3's USB serial device.

---

## 4. Connect & fly

1. Power the C3. It advertises **`RC-TX Gamepad`** over BLE.
2. **macOS:** System Settings → **Bluetooth** → find **`RC-TX Gamepad`** →
   **Connect**. (Or use a BLE-HID tester app first to confirm reports arrive.)
3. Launch **Uncrashed**. In its controller settings, the four axes and eleven
   buttons should appear — assign throttle / pitch / roll / yaw and an arm key.
4. Move the sticks. Done.

**Serial console** (USB) prints a startup banner and, with `DEBUG_CHANNELS 1`,
the live channel values — great for confirming the CRSF link before touching BLE.

---

## 5. How it works

* **`crsf.cpp`** — streaming CRSF parser. Synchronises on the `0x22` byte,
  reads the 9-bit frame type + length, checks the CRC8 (poly `0x8C`), and emits
  the 16-channel `RC_CHANNELS_PACKED` (type `0x16`) frames. Self-resynchronising.
* **`gamepad.cpp`** — a 10-byte HID report: **11 buttons + 4 signed axes**. The
  button field is 16 bits so the axes start on a byte boundary (no sub-byte HID
  packing to get wrong on the host). Reports are throttled to 100 Hz.
* **`main.cpp`** — drains the UART, feeds the parser, drives the gamepad and a
  status LED (solid = ok, fast blink = stale input, slow blink = not connected).

---

## 6. Troubleshooting

| Symptom | Try |
|--------|-----|
| No channel values in monitor | Wrong baud — try `115200`, `460800`. Check RX/TX aren't swapped. Confirm the TX port actually emits CRSF (an ELRS module bound to a receiver will). |
| Axis reads backwards | Flip `AXIS_*_INVERT` in `config.h`. |
| Sticks stuck / frozen | `SAFE_ON_LOSS 1` to neutralise on loss; check `INPUT_LOSS_MS`. |
| Values look wrong | Open `DEBUG_CHANNELS`, watch the range, adjust `CH_MIN/MAX/CENTER/HALF`. |
| macOS doesn't show it as a controller | See the fallback below, or test with a BLE-HID monitor first. |
| Low range / dropouts | Try a C3 board with better BLE, or increase TX power in NimBLE (documented in the library). |

## Fallback: host bridge (if macOS won't accept the BLE gamepad)

If macOS refuses to enumerate the custom HID gamepad, the robust route is to
keep the transport but hand the input off to a tiny host listener:

1. Flip the firmware to a **raw-channel GATT characteristic** (the `OUTPUT_MODE`
   knob in `config.h` is the seam for this — `gamepad.cpp`/`main.cpp` are
   structured so the output stage is swappable).
2. Run a small listener on the laptop that subscribes to that characteristic and
   feeds the sim — driving a **virtual HID gamepad** (e.g. via `uinput` on Linux,
   a virtual-HID lib on Windows) or, as a last resort, keyboard/mouse.

This is left as a documented seam rather than built in v1, since the BLE HID
gamepad is the no-host-software path you asked to try first.

---

## 7. Safety

This drives a **simulator**, not a real aircraft — but keep `SAFE_ON_LOSS 1` on
when experimenting so a dropped link can't leave a sim plane throttled, and
never reuse the stick mapping on real hardware without the usual failsafes.
