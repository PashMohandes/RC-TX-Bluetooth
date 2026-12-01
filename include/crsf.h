// crsf.h — streaming Crossfire Serial (CRSF) parser.
//
// Feed one UART byte at a time; emit a 16-channel frame whenever a complete,
// CRC-valid RC_CHANNELS_PACKED (type 0x16) frame arrives.  Self-resynchronising:
// any frame that fails its CRC is discarded and the stream resyncs on the next
// 0x22 sync byte.

#pragma once

#include <cstdint>

// The frame type we want: 16 packed RC channels (32 payload bytes).
enum : uint8_t { CRSF_FRAMETYPE_RC_CHANNELS_PACKED = 0x16 };

// 16 packed RC channels, each a 16-bit value (~172..1811, centre ~992).
struct CrsfChannels {
    int16_t v[16];
    bool    valid;
};

class CrsfParser {
public:
    void begin();       // build the CRC table (call once)
    void reset();       // drop any half-read frame

    // Feed one byte.  Returns true and fills *out when a good 0x16 frame
    // completes.  Returns false for every other byte / partial frame.
    bool feed(uint8_t b, CrsfChannels* out);

    // ---- debug fields (read from main when DEBUG_CRSF is on) ----
    // After the most recent frame attempt:
    uint8_t  dbgH1 = 0, dbgH2 = 0, dbgH3 = 0;  // the 3 header bytes after 0x22
    uint8_t  dbgLen = 0;                        // decoded payload length
    uint8_t  dbgType = 0;                       // decoded frame type
    bool     dbgCrcOk = false;                  // did the last frame CRC match?
    uint32_t framesSeen = 0;                    // frames that reached a CRC check
    uint32_t channelsSeen = 0;                  // 0x16 frames accepted
    uint32_t crcFails = 0;                      // frames that failed CRC

private:
    // Decode length/type from the 4 header bytes per CRSF_LAYOUT, then prime
    // the payload read.  (Kept out of feed()'s switch so the #if stays clean.)
    void when_header_done();

    static uint8_t crcTable[256];
    static bool    tableReady;

    enum State { S_SYNC, S_H1, S_H2, S_H3, S_PAYLOAD, S_CRC };
    State  state = S_SYNC;
    uint8_t len  = 0;
    uint8_t type = 0;
    uint8_t h0 = 0, h1 = 0, h2 = 0, h3 = 0;
    uint8_t crc  = 0;
    uint8_t pidx = 0;
    uint8_t payload[64];   // max payload we accept
};
