#include "Srxl2.h"
#include <string.h>

#ifndef UNIT_TEST
#include <Arduino.h>
#include "driver/gpio.h"
#include "hal/gpio_ll.h"
#include "pins.h"
// UART0 is free on ESP32-C3: Serial uses the USB CDC peripheral (not UART0)
static HardwareSerial srxlSerial(0);

#ifdef SRXL2_DEBUG
// Bench diagnostics for a new receiver: once a second, a summary of what came
// in on the wire, plus hex dumps of sample frames. The receiver sends ~90
// frames/s, so each frame type is dumped at most once a second. Received
// handshake and control frames are rare and matter for VTX control, so those
// are always dumped.
static constexpr uint32_t DBG_INTERVAL_MS = 1000;
static constexpr size_t   DBG_SAMPLE_LEN  = 16;

struct DbgCounters {               // reset after every report
    unsigned bytesRx, unsynced, lenErrors, overflows;
    unsigned framesOk, crcFails, vtxFrames, telemTx, handshakeTx;
    unsigned pollsForUs;           // CRC-valid control frames with replyID == us
    uint32_t replyLatencyMaxUs;    // worst poll parsed -> telemetry written
    uint8_t  sample[DBG_SAMPLE_LEN];   // last bytes dropped while hunting for sync
    uint8_t  sampleLen;
};
static DbgCounters dbg;
static uint32_t    dbgLastReportMs, dbgLastCrcDumpMs, dbgLastTxDumpMs;
static uint32_t    dbgLastDumpMs[256]; // per frame type
static uint32_t    dbgPollUs;          // when the last poll for us was parsed

static void dbgHex(const char* tag, const uint8_t* data, size_t len) {
    char hex[SRXL2_MAX_FRAME * 3 + 1];
    size_t n = 0;
    for (size_t i = 0; i < len && n + 4 <= sizeof(hex); i++)
        n += snprintf(&hex[n], sizeof(hex) - n, "%02X ", data[i]);
    hex[n] = '\0';
    log_i("[SRXL2 dbg] %s len=%u: %s", tag, static_cast<unsigned>(len), hex);
}

static void dbgDropUnsynced(uint8_t b) {
    dbg.unsynced++;
    if (dbg.sampleLen == DBG_SAMPLE_LEN) {
        memmove(dbg.sample, dbg.sample + 1, DBG_SAMPLE_LEN - 1);
        dbg.sampleLen--;
    }
    dbg.sample[dbg.sampleLen++] = b;
}

static void dbgFrame(const uint8_t* frame, size_t len, bool crcOk, bool isVtx) {
    const uint32_t now = millis();
    if (!crcOk) {
        dbg.crcFails++;
        if (now - dbgLastCrcDumpMs >= DBG_INTERVAL_MS) {
            dbgLastCrcDumpMs = now;
            const uint16_t actual = (static_cast<uint16_t>(frame[len - 2]) << 8) | frame[len - 1];
            log_i("[SRXL2 dbg] bad CRC: got %04X, expected %04X", actual, Srxl2::frameCrc(frame, len));
            dbgHex("bad frame", frame, len);
        }
        return;
    }
    dbg.framesOk++;
    if (isVtx) dbg.vtxFrames++;
    const uint8_t type = frame[1];
    // Channel data (control cmd 0x00) is the ~90/s stream, so only the rarer
    // control commands (VTX, forward programming) are always dumped
    const bool always  = type == SRXL_HANDSHAKE_ID ||
                         (type == SRXL2_TYPE_CTRL && frame[3] != SRXL_CTRL_CMD_CHANNEL);
    if (always || now - dbgLastDumpMs[type] >= DBG_INTERVAL_MS) {
        dbgLastDumpMs[type] = now;
        char tag[32];
        snprintf(tag, sizeof(tag), "rx type=%02X%s", type, isVtx ? " (VTX)" : "");
        dbgHex(tag, frame, len);
    }
}

// Unprompted handshakes go out every 50ms while no master answers, so they
// are counted and sampled like received frames rather than dumped each time.
static void dbgTx(const uint8_t* frame, size_t len) {
    if (frame[1] == SRXL_TELEM_ID) {
        dbg.telemTx++;
        const uint32_t latency = micros() - dbgPollUs;
        if (latency > dbg.replyLatencyMaxUs) dbg.replyLatencyMaxUs = latency;
        return;
    }
    dbg.handshakeTx++;
    const uint32_t now = millis();
    if (frame[4] != SRXL_UNPROMPTED_DEST || now - dbgLastTxDumpMs >= DBG_INTERVAL_MS) {
        dbgLastTxDumpMs = now;
        dbgHex("tx", frame, len);
    }
}

static void dbgReport(Srxl2::State state, uint8_t masterId) {
    static const char* const STATE_NAMES[] = {"startup", "announce", "listen", "running"};
    const uint32_t now = millis();
    if (now - dbgLastReportMs < DBG_INTERVAL_MS) return;
    dbgLastReportMs = now;
    log_i("[SRXL2 dbg] 1s: state=%s master=%02X bytes=%u frames=%u vtx=%u badCRC=%u unsynced=%u lenErr=%u overflow=%u hsTx=%u telemTx=%u polls=%u replyMaxUs=%u",
          STATE_NAMES[state & 3], masterId, dbg.bytesRx, dbg.framesOk, dbg.vtxFrames, dbg.crcFails,
          dbg.unsynced, dbg.lenErrors, dbg.overflows, dbg.handshakeTx, dbg.telemTx,
          dbg.pollsForUs, static_cast<unsigned>(dbg.replyLatencyMaxUs));
    // Bytes that never line up with 0xA6 usually mean the port is not SRXL2
    // (wrong baud, inverted signal, or a different protocol).
    if (dbg.unsynced && dbg.sampleLen) dbgHex("unsynced sample", dbg.sample, dbg.sampleLen);
    dbg = {};
}
#define DBG(...) do { __VA_ARGS__; } while (0)
#else
#define DBG(...) do {} while (0)
#endif
#endif

// CRC-16/XMODEM (poly 0x1021, seed 0), as in Spektrum's reference srxlCrc16()
uint16_t Srxl2::crc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int j = 0; j < 8; j++) {
            if (crc & 0x8000) crc = (crc << 1) ^ 0x1021;
            else              crc <<= 1;
        }
    }
    return crc;
}

// The CRC covers the whole frame, sync byte included, up to the CRC itself
uint16_t Srxl2::frameCrc(const uint8_t* frame, size_t len) {
    return crc16(frame, len - 2);
}

bool Srxl2::crcValid(const uint8_t* frame, size_t len) {
    if (len < 5 || frame[2] != len) return false;
    const uint16_t actual = (static_cast<uint16_t>(frame[len - 2]) << 8) | frame[len - 1];
    return frameCrc(frame, len) == actual;
}

bool Srxl2::findVtxInPayload(const uint8_t* payload, size_t len, VtxPacket* out) {
    for (size_t i = 0; i + 5 < len; i++) {
        if (payload[i] == TELE_DEVICE_VTX) {
            out->band    = payload[i + 2];
            out->channel = payload[i + 3];
            out->pit     = payload[i + 4];
            out->power   = payload[i + 5];
            return true;
        }
    }
    return false;
}

bool Srxl2::parseFrame(const uint8_t* frame, size_t len, VtxPacket* out) {
    if (frame[0] != SRXL2_SYNC || !crcValid(frame, len)) return false;
    return parseVtx(frame, len, out);
}

bool Srxl2::parseVtx(const uint8_t* frame, size_t len, VtxPacket* out) {
    if (frame[1] == SRXL2_TYPE_CHANNEL) {
        return findVtxInPayload(&frame[3], len - 5, out);
    }
    if (frame[1] == SRXL2_TYPE_CTRL) {
        if (len < 12) return false;
        if (frame[3] != SRXL_CTRL_CMD_VTX) return false;
        out->band    = frame[5];
        out->channel = frame[6];
        out->pit     = frame[7];
        out->power   = frame[8];
        return true;
    }
    return false;
}

uint8_t Srxl2::replyIdOf(const uint8_t* frame, size_t len) {
    if (len < 5 || frame[1] != SRXL2_TYPE_CTRL) return 0;
    return frame[4];
}

size_t Srxl2::buildHandshakeFrame(uint8_t* frame, size_t frameSize, uint32_t uid,
                                  uint8_t destId) {
    if (frameSize < 14) return 0;
    frame[0]  = SRXL2_SYNC;
    frame[1]  = SRXL_HANDSHAKE_ID;
    frame[2]  = 14;
    frame[3]  = SRXL_MY_DEVICE_ID;  // srcDevID
    frame[4]  = destId;              // master's ID, or 0x00 when unprompted
    frame[5]  = 10;                  // priority
    frame[6]  = 0;                   // baudSupported: 115200 only
    frame[7]  = 0;                   // info: SRXL_DEVINFO_NO_RF
    // uid is little-endian, as the reference library's packed struct puts it
    frame[8]  =  uid        & 0xFF;
    frame[9]  = (uid >>  8) & 0xFF;
    frame[10] = (uid >> 16) & 0xFF;
    frame[11] = (uid >> 24) & 0xFF;
    const uint16_t crc = frameCrc(frame, 14);
    frame[12] = crc >> 8;
    frame[13] = crc & 0xFF;
    return 14;
}

size_t Srxl2::buildTelemetryFrame(uint8_t* frame, size_t frameSize, uint8_t destId,
                                   uint8_t band, uint8_t channel, uint8_t pit,
                                   uint8_t power, uint16_t powerDec) {
    if (frameSize < 22) return 0;
    memset(frame, 0, 22);
    frame[0]  = SRXL2_SYNC;
    frame[1]  = SRXL_TELEM_ID;
    frame[2]  = 22;
    frame[3]  = destId;
    frame[4]  = TELE_DEVICE_VTX; // sensorID = 0x0D
    frame[5]  = 0x00;             // secondaryID
    frame[6]  = band;
    frame[7]  = channel;
    frame[8]  = pit;
    frame[9]  = power;
    // powerDec is little-endian, as Betaflight's srxlFrameVTX() writes it;
    // big-endian 25 mW reads back as 6400 and the transmitter shows "---"
    frame[10] = powerDec & 0xFF;
    frame[11] = powerDec >> 8;
    frame[12] = 0;                // region: USA
    memset(&frame[13], 0xFF, 7);  // unused, filled like Betaflight
    const uint16_t crc = frameCrc(frame, 22);
    frame[20] = crc >> 8;
    frame[21] = crc & 0xFF;
    return 22;
}

// The master's ID survives a reset, as the reference keeps pMasterRcvr:
// telemetry to 0xFF would make the master re-handshake the whole bus
void Srxl2::resetLink(uint32_t now) {
    _state        = STARTUP;
    _replyTo      = NO_HANDSHAKE;
    _telemPending = false;
    _lastRxMs     = now;
    _lastTxMs     = now - ANNOUNCE_MS; // first announcement goes out without waiting
}

void Srxl2::onFrame(const uint8_t* frame, size_t len, uint32_t now) {
    _lastRxMs = now;
    // Only the newest frame can still be answered. Older ones were buffered
    // while the loop was busy, and replying now would collide with the master
    _telemPending = false;
    _replyTo      = NO_HANDSHAKE;
    if (frame[1] == SRXL_HANDSHAKE_ID && len >= 14) {
        const uint8_t src  = frame[3];
        const uint8_t dest = frame[4];
        if (dest == SRXL_BROADCAST_ID) {
            // Master closing the handshake round: the bus is up
            _masterId = src;
            _state    = RUNNING;
        } else if (dest == SRXL_MY_DEVICE_ID) {
            // While announcing, the master's handshake answers ours; otherwise reply
            if (_state != ANNOUNCE) _replyTo = src;
            _state = LISTEN;
        } else {
            _state = LISTEN; // another device's handshake round
        }
        return;
    }
    if (_state != RUNNING) _state = RUNNING;
    _telemPending = (replyIdOf(frame, len) == SRXL_MY_DEVICE_ID);
}

int16_t Srxl2::handshakeDue(uint32_t now) {
    if (_replyTo != NO_HANDSHAKE) {
        const int16_t dest = _replyTo;
        _replyTo = NO_HANDSHAKE;
        return dest;
    }
    const uint32_t quiet = now - _lastRxMs;
    switch (_state) {
    case STARTUP:
        if (quiet < STARTUP_MS) break;
        _state = ANNOUNCE;
        // fall through
    case ANNOUNCE:
        if (now - _lastTxMs >= ANNOUNCE_MS) {
            _lastTxMs = now;
            return SRXL_UNPROMPTED_DEST;
        }
        break;
    case LISTEN:
        if (quiet >= LISTEN_MS) resetLink(now);
        break;
    case RUNNING:
        if (quiet >= RX_TIMEOUT_MS) resetLink(now);
        break;
    }
    return NO_HANDSHAKE;
}

#ifndef UNIT_TEST
void Srxl2::sendFrame(const uint8_t* frame, size_t len) {
    DBG(dbgTx(frame, len));
    srxlSerial.write(frame, len);
    srxlSerial.flush();
    // Discard loopback echo — TX and RX share the same pin in half-duplex mode
    const uint32_t deadline = millis() + 10;
    size_t consumed = 0;
    while (consumed < len && millis() < deadline) {
        if (srxlSerial.available()) {
            srxlSerial.read();
            consumed++;
        }
    }
}

void Srxl2::sendHandshake(uint8_t destId) {
    uint8_t frame[14];
    const uint32_t uid = static_cast<uint32_t>(ESP.getEfuseMac());
    const size_t len = buildHandshakeFrame(frame, sizeof(frame), uid, destId);
    sendFrame(frame, len);
}

void Srxl2::begin() {
    srxlSerial.begin(115200, SERIAL_8N1, PIN_SRXL2_RX, PIN_SRXL2_TX);
    // TX is bridged to RX and the receiver's single wire, so it may only pull
    // low; a push-pull TX idling high would fight the receiver's replies.
    // Only the pad's open-drain bit is set so the UART routing stays intact.
    gpio_ll_od_enable(&GPIO, PIN_SRXL2_TX);
    gpio_pullup_en(static_cast<gpio_num_t>(PIN_SRXL2_RX));
    resetLink(millis());
}

bool Srxl2::poll(VtxPacket* out) {
    // Drain everything buffered before anything is sent: sendFrame() discards
    // the next len bytes as our echo, so leftover receiver bytes would be lost
    bool gotVtx = false;
    while (srxlSerial.available()) {
        const uint8_t b = srxlSerial.read();
        DBG(dbg.bytesRx++);
        if (_bufLen == 0 && b != SRXL2_SYNC) {
            DBG(dbgDropUnsynced(b));
            continue;
        }
        if (_bufLen < SRXL2_MAX_FRAME) {
            _buf[_bufLen++] = b;
        } else {
            DBG(dbg.overflows++);
            _bufLen = 0; // overflow: discard and resync
        }
        if (_bufLen == 3 && _buf[2] < 5) {
            DBG(dbg.lenErrors++);
            _bufLen = 0; // invalid length: resync
        } else if (_bufLen >= 3 && _bufLen == _buf[2]) {
            if (processBuffer(out)) gotVtx = true; // a later command overwrites *out
            _bufLen = 0;
        }
    }
    // Timeouts are checked only after buffered frames are consumed, so a loop
    // that was busy elsewhere (e.g. waiting on the VTX) doesn't drop the link
    const int16_t hs = handshakeDue(millis());
    if (hs != NO_HANDSHAKE) sendHandshake(static_cast<uint8_t>(hs));
    DBG(dbgReport(_state, _masterId));
    return gotVtx;
}

bool Srxl2::processBuffer(VtxPacket* out) {
    const bool crcOk = crcValid(_buf, _bufLen);
    bool isVtx = false;
    if (crcOk) {
        onFrame(_buf, _bufLen, millis());
        isVtx = parseVtx(_buf, _bufLen, out);
        DBG(if (replyIdOf(_buf, _bufLen) == SRXL_MY_DEVICE_ID) {
            dbg.pollsForUs++;
            dbgPollUs = micros();
        });
    }
    DBG(dbgFrame(_buf, _bufLen, crcOk, isVtx));
    return isVtx;
}

void Srxl2::sendTelemetry(uint8_t band, uint8_t channel, uint8_t pit,
                           uint8_t power, uint16_t powerDec) {
    uint8_t frame[22];
    const uint8_t dest = _masterId ? _masterId : SRXL_BROADCAST_ID; // 0xFF asks for a new handshake
    const size_t len = buildTelemetryFrame(frame, sizeof(frame), dest,
                                           band, channel, pit, power, powerDec);
    sendFrame(frame, len);
    _telemPending = false;
}
#endif
