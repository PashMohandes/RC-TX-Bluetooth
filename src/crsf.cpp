#include "crsf.h"
#include "config.h"

uint8_t CrsfParser::crcTable[256];
bool    CrsfParser::tableReady = false;

void CrsfParser::begin() {
    if (!tableReady) {
        // CRSF CRC8, exactly as ExpressLRS computes it:
        //   LSB-first, polynomial 0x8C (the reflected form of 0xD5),
        //   init 0x00, no xorout.  A wrong poly means NO frame ever passes.
        for (int i = 0; i < 256; i++) {
            uint8_t crc = (uint8_t)i;
            for (int j = 0; j < 8; j++) {
                crc = (crc & 1) ? (uint8_t)(crc >> 1) ^ 0x8C : (uint8_t)(crc >> 1);
            }
            crcTable[i] = crc;
        }
        tableReady = true;
    }
}

void CrsfParser::reset() {
    state = S_SYNC;
}

static inline uint8_t crcStep(uint8_t crc, uint8_t b) {
    return crcTable[crc ^ b];
}

// The CRSF header is 4 bytes, sent little-endian:
//   byte 0 : 0x22  (sync marker)
//   byte 1 : length byte  (low 7 bits)  +  type bit 0  (high bit)
//   byte 2 : upper bits of the 9-bit type
//   byte 3 : 0x00
//
// There are two encodings in the wild, so CRSF_LAYOUT (config.h) selects which
// byte holds the length:
//   CRSF_LAYOUT 0 ("struct", ExpressLRS crsf_header_t):
//       length = byte0 & 0x7F ,  type = byte1 | (byte0 & 0x80)   -> "22 16 00 00"
//   CRSF_LAYOUT 1 ("direct"):
//       length = byte1 & 0x7F ,  type = byte2                    -> "22 20 16 00"
// The CRC8 covers all 4 header bytes plus the payload (NOT the CRC byte).
bool CrsfParser::feed(uint8_t b, CrsfChannels* out) {
    switch (state) {
    case S_SYNC:
        if (b == 0x22) {
            h0  = b;
            crc = crcStep(0, b);   // fold the sync byte into the CRC
            state = S_H1;
        }
        return false;

    case S_H1:
        h1 = b;
        crc = crcStep(crc, b);
        state = S_H2;
        return false;

    case S_H2:
        h2 = b;
        crc = crcStep(crc, b);
        state = S_H3;
        return false;

    case S_H3:
        h3 = b;
        crc = crcStep(crc, b);
        when_header_done();        // decode length/type, prime the payload
        return false;

    case S_PAYLOAD:
        payload[pidx++] = b;
        crc = crcStep(crc, b);
        if (pidx == len) {
            state = S_CRC;
        }
        return false;

    case S_CRC: {
        framesSeen++;
        bool good = (crc == b);
        if (!good) {
            crcFails++;
        }
        dbgCrcOk = good;
        state = S_SYNC;

        if (!good) return false;
        if (type != CRSF_FRAMETYPE_RC_CHANNELS_PACKED || len < 32) {
            return false;   // good CRC, but not the frame we want
        }

        // 16 channels, little-endian int16, from the first 32 payload bytes.
        for (int i = 0; i < 16; i++) {
            out->v[i] = (int16_t)((uint16_t)payload[2 * i] |
                                  ((uint16_t)payload[2 * i + 1] << 8));
        }
        out->valid = true;
        channelsSeen++;
        return true;
    }
    }
    return false;
}

// Decode length/type from the 4 header bytes per the chosen layout, then prime
// the payload read.  Kept out of the switch so the #if stays readable.
void CrsfParser::when_header_done() {
#if CRSF_LAYOUT == 1
    len  = h1 & 0x7F;
    type = h2;
#else
    len  = h0 & 0x7F;                 // 0x22 -> 34 for a channel frame
    type = (uint8_t)(h1 | (h0 & 0x80));
#endif
    dbgH1 = h1;
    dbgH2 = h2;
    dbgH3 = h3;
    dbgLen = len;
    dbgType = type;

    if (len > sizeof(payload)) {      // absurd length -> not a real frame
        state = S_SYNC;
        return;
    }
    pidx = 0;
    state = (len == 0) ? S_CRC : S_PAYLOAD;
}
