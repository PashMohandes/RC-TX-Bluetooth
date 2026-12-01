#include "gamepad.h"
#include "config.h"

#include <Arduino.h>
#include <string.h>

#include "NimBLEDevice.h"
#include "NimBLEHIDDevice.h"

// ------------------------------------------------------------------
// HID report descriptor:  Game Pad, 11 buttons + 4 axes.
//
// Field order in the descriptor == field order in the 10-byte report:
//   [buttons: 16 bits] [x:16] [y:16] [z:16] [rz:16]
// The button field is 16 bits (11 used) so the 16-bit axes start on a byte
// boundary — no sub-byte packing for the host to get wrong.
// ------------------------------------------------------------------
static const uint8_t HID_REPORT_DESC[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x05,        //   Usage (Game Pad)
    0xA1, 0x01,        //   Collection (Application)

    // ---- 11 buttons (padded to 16 bits for alignment) ----
    0x05, 0x09,        //     Usage Page (Button)
    0x19, 0x01,        //     Usage Minimum (Button 1)
    0x29, 0x0B,        //     Usage Maximum (Button 11)
    0x15, 0x00,        //     Logical Minimum (0)
    0x25, 0x01,        //     Logical Maximum (1)
    0x95, 0x10,        //     Report Count (16)  <- 16-bit, byte-aligned
    0x75, 0x01,        //     Report Size (1)
    0x81, 0x02,        //     Input (Data, Var, Abs)

    // ---- 4 analog axes ----
    0x05, 0x01,        //     Usage Page (Generic Desktop)
    0x09, 0x30,        //     Usage (X)
    0x09, 0x31,        //     Usage (Y)
    0x09, 0x32,        //     Usage (Z)
    0x09, 0x35,        //     Usage (Rx)
    0x15, 0x81,        //     Logical Minimum (-32767)
    0x26, 0x7F, 0x7F,  //     Logical Maximum (32767)
    0x75, 0x10,        //     Report Size (16)
    0x95, 0x04,        //     Report Count (4)
    0x81, 0x02,        //     Input (Data, Var, Abs)

    0xC0,              //   End Collection
    0xC0               // End Collection
};

// The report buffer the HID characteristic reads from; must outlive the report.
static uint8_t g_reportBuf[10];

static NimBLEHIDDevice  g_hid;
static NimBLEHIDReport* g_report = nullptr;
bool Gamepad::s_connected = false;

namespace {
// Restart advertising when the host goes away.
class ConnCallbacks : public NimBLEServerCallbacks {
public:
    void onConnect(NimBLEServer*) override { s_connected = true; }
    void onDisconnect(NimBLEServer*) override {
        s_connected = false;
        NimBLEDevice::startAdvertising();
    }
};
}  // namespace

void Gamepad::begin() {
    NimBLEDevice::init(BLE_DEVICE_NAME);
    NimBLEDevice::setSecurityAuth(0);   // open pairing; no bonding for a sim

    g_hid.setDeviceName(BLE_DEVICE_NAME);
    g_hid.setManufacturerName(BLE_MANUFACTURER);
    g_hid.setReportDescriptor(HID_REPORT_DESC, sizeof(HID_REPORT_DESC));
    g_hid.setHIDControlPoint(0);        // not used; keep the stack happy

    g_report = g_hid.addReport(HID_REPORT_TYPE_INPUT);
    g_report->setReportBuffer(g_reportBuf, sizeof(g_reportBuf));
    // (no setReportId: a single report with id 0 keeps it 10 bytes, no id prefix)

    NimBLEServer* server = g_hid.startService();
    server->setServerCallbacks(new ConnCallbacks());

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertisingService(server);
    adv->setScanResponse(true);
    adv->setName(BLE_DEVICE_NAME);
    NimBLEDevice::startAdvertising();
}

void Gamepad::onFrame(const CrsfChannels& ch, uint32_t now) {
    s_latest = ch;
    s_haveValid = true;
    s_lastValid = now;
}

int16_t Gamepad::mapAxis(uint8_t crsfChannel, int16_t value, bool invert) const {
    // Map CRSF [CH_MIN..CH_MAX] (centre CH_CENTER) onto HID [-32767..32767].
    int32_t v = ((int32_t)value - CH_CENTER) * 32767L / CH_HALF;
    if (invert) v = -v;
    if (v > 32767)  v =  32767;
    if (v < -32767) v = -32767;
    (void)crsfChannel;
    return (int16_t)v;
}

uint16_t Gamepad::mapButtons(const CrsfChannels& ch) const {
    uint16_t b = 0;
    for (int i = 0; i < 11; i++) {
        uint8_t chIdx = BTN_CH[i];
        if (chIdx != 0 && chIdx <= 16) {
            if (ch.v[chIdx - 1] > BTN_THRESHOLD) b |= (uint16_t)(1u << i);
        }
    }
    return b;
}

Gamepad::Report Gamepad::buildReport(const CrsfChannels& ch, bool neutral) const {
    Report r{};
    if (neutral) return r;   // all zeros: centred sticks, no buttons

    r.x  = mapAxis(AXIS_X_CH,  ch.v[AXIS_X_CH  - 1], AXIS_X_INVERT);
    r.y  = mapAxis(AXIS_Y_CH,  ch.v[AXIS_Y_CH  - 1], AXIS_Y_INVERT);
    r.z  = mapAxis(AXIS_Z_CH,  ch.v[AXIS_Z_CH  - 1], AXIS_Z_INVERT);
    r.rz = mapAxis(AXIS_RZ_CH, ch.v[AXIS_RZ_CH - 1], AXIS_RZ_INVERT);
    r.buttons = mapButtons(ch);
    return r;
}

void Gamepad::sendReport(const Report& r) {
    memcpy(g_reportBuf, &r, sizeof(r));
    g_report->notify();   // no-op until a host has subscribed to the report
}

void Gamepad::tick(uint32_t now) {
    bool stale = s_haveValid && (now - s_lastValid > INPUT_LOSS_MS);

    Report r = buildReport(s_latest, stale && (SAFE_ON_LOSS == 1));

    // Throttle BLE notifies to HID_UPDATE_MS; a steady heartbeat also keeps the
    // sim from thinking the input died.
    if (s_connected && now - s_lastSent >= HID_UPDATE_MS) {
        sendReport(r);
        s_lastSent = now;
    }
    s_lastReport = r;
}
