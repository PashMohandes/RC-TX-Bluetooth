// ============================================================
//  RC-TX Bluetooth  —  main
//  BetaFPV TX (CRSF over UART1)  ->  BLE HID Game Pad  ->  laptop
// ============================================================

#include <Arduino.h>
#include "config.h"
#include "crsf.h"
#include "gamepad.h"

// CRSF on UART1 (UART0 is the USB-CDC console).
static HardwareSerial crsfSerial(1);

CrsfParser g_crsf;
Gamepad    g_pad;

// Tiny status-LED driver (compile-time off when STATUS_LED_PIN == -1).
namespace {
uint32_t s_lastToggle = 0;
bool     s_led = false;

void ledInit() {
#if STATUS_LED_PIN >= 0
    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, LOW);
#endif
}

void ledTick(uint32_t now, bool connected, bool stale) {
#if STATUS_LED_PIN >= 0
    // slow blink = not connected, fast blink = stale, solid = ok
    uint32_t period = connected ? (stale ? 80u : 0u) : 500u;
    if (period == 0) {
        digitalWrite(STATUS_LED_PIN, HIGH);   // solid
        return;
    }
    if (now - s_lastToggle >= period) {
        s_lastToggle = now;
        s_led = !s_led;
        digitalWrite(STATUS_LED_PIN, s_led ? HIGH : LOW);
    }
#endif
}
}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.println(F("RC-TX Bluetooth (BLE HID gamepad)"));

    crsfSerial.setRxBufferSize(1024);
    if (CRSF_TX_PIN >= 0) {
        crsfSerial.begin(CRSF_BAUD, SERIAL_8N1, CRSF_RX_PIN, CRSF_TX_PIN);
    } else {
        crsfSerial.begin(CRSF_BAUD, SERIAL_8N1, CRSF_RX_PIN, (int)-1);
    }
    Serial.printf(F("CRSF on UART1 @ %lu  (RX=GPIO%d)\n"),
                  (unsigned long)CRSF_BAUD, CRSF_RX_PIN);

    g_crsf.begin();
    g_pad.begin();
    ledInit();

    Serial.println(F("Advertising: "));
    Serial.print(F("  "));
    Serial.println(BLE_DEVICE_NAME);
}

void loop() {
    uint32_t now = millis();

    // Drain the CRSF stream, one byte at a time, through the parser.
    while (crsfSerial.available()) {
        uint8_t b = crsfSerial.read();
        CrsfChannels ch;
        if (g_crsf.feed(b, &ch)) {
            g_pad.onFrame(ch, now);
#if DEBUG_CHANNELS
            Serial.print(F("ch "));
            for (int i = 0; i < 16; i++) {
                Serial.print(ch.v[i]);
                Serial.print(F("  "));
            }
            Serial.println();
#endif
        }
    }

#if DEBUG_CRSF
    static uint32_t lastSummary = 0;
    if (now - lastSummary >= 1000) {
        lastSummary = now;
        Serial.printf(F("crsf frames=%lu ch=%lu crcfail=%lu type=0x%02X len=%u\n"),
            (unsigned long)g_crsf.framesSeen,
            (unsigned long)g_crsf.channelsSeen,
            (unsigned long)g_crsf.crcFails,
            g_crsf.dbgType, g_crsf.dbgLen);
    }
#endif

    g_pad.tick(now);
    ledTick(now, g_pad.connected(), g_pad.stale());
    delay(1);
}
