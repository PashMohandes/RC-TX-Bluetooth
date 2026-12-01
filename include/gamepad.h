// gamepad.h — presents the RC channels as a BLE HID Game Pad.

#pragma once

#include <cstdint>
#include "crsf.h"

class Gamepad {
public:
    // Bring up BLE + HID advertising.  Call once from setup().
    void begin();

    // Store a freshly parsed channel frame.  Called from the main loop whenever
    // the CRSF parser emits one.  `now` is millis().
    void onFrame(const CrsfChannels& ch, uint32_t now);

    // Called every loop iteration: checks input staleness, maps channels to a
    // report, and (throttled) notifies the connected host.  `now` is millis().
    void tick(uint32_t now);

    bool connected() const { return s_connected; }

    // True once we have had at least one valid frame and it is now older than
    // INPUT_LOSS_MS.  Used by the status LED.
    bool stale() const {
        return s_haveValid && (millis() - s_lastValid > INPUT_LOSS_MS);
    }

private:
    // 10-byte, byte-aligned HID report:
    //   buttons : 16 bits (2 bytes, 11 used)  -> starts the report
    //   x,y,z,rz: 4 x 16-bit signed axes       -> byte-aligned after the buttons
    // Byte-alignment avoids the sub-byte HID packing ambiguity on the host.
    struct __attribute__((packed)) Report {
        uint16_t buttons;
        int16_t  x;
        int16_t  y;
        int16_t  z;
        int16_t  rz;
    };
    static_assert(sizeof(Report) == 10, "report must be 10 bytes");

    void sendReport(const Report& r);
    Report buildReport(const CrsfChannels& ch, bool neutral) const;
    int16_t mapAxis(uint8_t crsfChannel, int16_t value, bool invert) const;
    uint16_t mapButtons(const CrsfChannels& ch) const;

    // latest parsed channels + bookkeeping
    CrsfChannels s_latest{0, false};
    bool    s_haveValid = false;
    uint32_t s_lastValid = 0;
    uint32_t s_lastSent  = 0;
    Report   s_lastReport{};
    static bool s_connected;
};
