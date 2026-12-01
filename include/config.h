// ============================================================
//  config.h  —  everything you need to wire and tune the link
// ============================================================
//
//  Edit this file to match your hardware. Nothing else should need changing.
//
//  Pipeline:  BetaFPV TX  --CRSF-->  ESP32-C3 (UART1)  --BLE HID-->  laptop

#pragma once

// ------------------------------------------------------------------
// 1. CRSF INPUT  (from the BetaFPV TX's debug / CRSF passthrough port)
// ------------------------------------------------------------------
//
// The ESP32-C3 has two hardware UARTs.  UART0 is the USB-CDC console (no
// physical pins), so CRSF uses UART1 on GPIOs you pick below.
//
// Logic level: the ESP32-C3 GPIOs are 3.3 V.  Most CRSF/ELRS serial ports are
// 3.3 V, but some TX debug ports are 5 V.  If yours is 5 V, put a 3.3 V logic
// level converter on the TX->C3 line — do NOT wire 5 V straight to a C3 pin.
//
// Wire only what you use:
//     TX debug "RX"/data-out  -->  C3 GPIO (CRSF_RX_PIN)
//     C3 GPIO (CRSF_TX_PIN)   -->  TX debug "TX"   (only needed for telemetry/
//                                    handshake; a CRSF-only RX link can leave it
//                                    unconnected — set to -1 to disable the TX pin)

#define CRSF_RX_PIN  8     // ESP32-C3 GPIO8  <- from TX CRSF output
#define CRSF_TX_PIN  9     // ESP32-C3 GPIO9  -> to TX (set -1 to disable)
#define CRSF_BAUD    420000UL   // ELRS default.  Try 115200 / 460800 if unsure.

// CRSF header layout — which byte holds the payload length.  Two encodings exist
// in the wild; try 0 first, and if the serial log shows CRC keeps failing, flip
// to 1.  (See the 1 Hz DEBUG_CRSF summary to decide.)
//   0 = "struct"  (ExpressLRS): length = byte0 & 0x7F, type = byte1   "22 16 00 00"
//   1 = "direct"                : length = byte1 & 0x7F, type = byte2  "22 20 16 00"
#define CRSF_LAYOUT  0

// ------------------------------------------------------------------
// 2. OUTPUT MODE
// ------------------------------------------------------------------
//
//  OUTPUT_MODE_BLE_HID  == 1  ->  present a BLE HID Game Pad (this build's goal)
//  OUTPUT_MODE_DATA     == 1  ->  (reserved) stream raw channels over a GATT
//                                  characteristic for a host-side bridge.  Not
//                                  implemented in v1 — the HID path is what we
//                                  try first.  Left here so the firmware's output
//                                  stage stays swappable.

#define OUTPUT_MODE_BLE_HID  1
#define OUTPUT_MODE_DATA     0

// ------------------------------------------------------------------
// 3. BLE ADVERTISING
// ------------------------------------------------------------------

#define BLE_DEVICE_NAME  "RC-TX Gamepad"
#define BLE_MANUFACTURER "BetaFPV"

// ------------------------------------------------------------------
// 4. STATUS LED  (optional)
// ------------------------------------------------------------------
//
// Onboard LED on most C3 boards is GPIO10; some boards put it elsewhere or have
// none.  Set to -1 to disable.  Behaviour:
//     solid        = connected + fresh CRSF input
//     fast blink   = connected but CRSF input is stale
//     slow blink   = not paired / not connected

#define STATUS_LED_PIN  10

// ------------------------------------------------------------------
// 5. TIMING / SAFETY
// ------------------------------------------------------------------

// BLE notify is rate-limited; ELRS channel data is ~50 Hz.  10 ms = 100 Hz,
// which is comfortably inside BLE limits and smooth for a sim.
#define HID_UPDATE_MS  10

// If no valid CRSF frame arrives for this long, the input is considered lost.
#define INPUT_LOSS_MS  500     // ~25 missed frames at 50 Hz

// On input loss:
//     0 = hold last values (no jump; good for sims — default)
//     1 = neutralize sticks to centre + release all buttons (flight-safe habit)
#define SAFE_ON_LOSS  0

// ------------------------------------------------------------------
// 6. CHANNEL RESCALE
// ------------------------------------------------------------------
//
// CRSF RC_CHANNELS_PACKED (frame type 0x16) carries 16 x int16 values.  ELRS
// packs them into a ~10-bit range:  min ~172, centre ~992, max ~1811.  These
// get mapped onto the HID axis range [-32767 .. 32767] with centre at 0.
//
// If your TX reports a different range, watch the values in the serial monitor
// (DEBUG_CHANNELS below) and adjust CH_MIN / CH_MAX / CH_CENTER / CH_HALF.

#define CH_MIN    172
#define CH_MAX    1811
#define CH_CENTER 992
#define CH_HALF   819          // (CH_MAX - CH_MIN) / 2

// ------------------------------------------------------------------
// 7. MAPPING
// ------------------------------------------------------------------
//
// HID axes are exposed as a 4-stick gamepad:
//     AXIS_X  (0)  left stick  horizontal
//     AXIS_Y  (1)  left stick  vertical
//     AXIS_Z  (2)  right stick horizontal
//     AXIS_RZ (3)  right stick vertical
//
// Each axis maps to one CRSF channel (1-indexed: CH1=1 ... CH16=16).
// Standard Mode 2:  CH1=roll(A), CH2=pitch(E), CH3=throttle(T), CH4=yaw(R).
//
// Default below = a natural quadcopter mapping.  Swap channel numbers to taste.

#define AXIS_X_CH   1    // roll
#define AXIS_Y_CH   2    // pitch
#define AXIS_Z_CH   3    // throttle
#define AXIS_RZ_CH  4    // yaw

// 1 = that axis reads backwards (mirror it); 0 = normal.
#define AXIS_X_INVERT  0
#define AXIS_Y_INVERT  1   // most sticks read pitch inverted; flip if it's wrong
#define AXIS_Z_INVERT  0
#define AXIS_RZ_INVERT 0

// AUX buttons.  11 HID buttons are exposed (bits 0..10).  Each entry is the
// CRSF channel (1..16) whose *high* position presses that button, or 0 to leave
// it unused.  A 3-position switch reads ~100/1000/1900; "high" = pressed,
// "low" = released, "mid" = released.  Flip the logic by inverting if a switch
// should arm on its low position.
//
//   bit 0..3  ->  AETR (channels 5..8)
//   bit 4..6  ->  spare switches
//   bit 7..10 ->  spare
static const uint8_t BTN_CH[11] = {
    5, 6, 7, 8, 9, 10, 0, 0, 0, 0, 0
};

// A channel value above this counts as "high" (button pressed).  1500 sits
// between a centred 1000 and a full-high 1811/2000.
#define BTN_THRESHOLD 1500

// ------------------------------------------------------------------
// 8. DEBUG
// ------------------------------------------------------------------

// 1 = print every parsed channel set on the USB serial console (for wiring).
#define DEBUG_CHANNELS 0

// 1 = print a 1 Hz summary of the CRSF link on the USB serial console:
//   "crsf frames=.. crcok=.. fail=.. type=0x.. len=.."
// Use this to confirm the link and to pick CRSF_LAYOUT (if type=0x16 but
// crcok stays 0, flip CRSF_LAYOUT).
#define DEBUG_CRSF 0
