#include "Srxl2.h"
#include <string.h>

#ifndef UNIT_TEST
#include <Arduino.h>
#include "driver/gpio.h"
#include "hal/gpio_ll.h"
#include "pins.h"
// UART0 is free on ESP32-C3: Serial uses the USB CDC peripheral (not UART0)
static HardwareSerial srxlSerial(0);
static QueueHandle_t  sVtxQueue;  // one slot: the newest VTX command overwrites an unread one
static TaskHandle_t   sTask;
// Guards what loop() and the task share (telemetry snapshot, debug counters).
// Single core: the task outranks loop(), so loop() can never interrupt it
// halfway through an update; only loop()'s side strictly needs the lock.
static portMUX_TYPE   sMux = portMUX_INITIALIZER_UNLOCKED;
#define SRXL2_LOCK()   portENTER_CRITICAL(&sMux)
#define SRXL2_UNLOCK() portEXIT_CRITICAL(&sMux)

#ifdef SRXL2_DEBUG
// Bench diagnostics for a new receiver: once a second, a summary of what came
// in on the wire, plus hex dumps of sample frames. The receiver sends ~90
// frames/s, so each frame type is dumped at most once a second. Received
// handshake and control frames are rare and matter for VTX control, so those
// are always dumped.
// The task only counts and queues dumps; printDebug() prints them from loop(),
// so the task never waits on USB.
static constexpr uint32_t DBG_INTERVAL_MS = 1000;
static constexpr size_t   DBG_SAMPLE_LEN  = 16;
static constexpr size_t   DBG_DUMP_SLOTS  = 8;   // dumps beyond this are dropped

struct DbgCounters {               // reset after every report
    unsigned bytesRx, unsynced, lenErrors, overflows;
    unsigned framesOk, crcFails, vtxFrames, telemTx, handshakeTx;
    unsigned pollsForUs;           // CRC-valid control frames with replyID == us
    unsigned pollsSkipped;         // polls not answered because newer bytes were already buffered
    unsigned satFrames, satVtx;    // satellite frames, and new VTX commands among them
    uint32_t replyLatencyMaxUs;    // worst poll parsed -> telemetry written
    uint8_t  sample[DBG_SAMPLE_LEN];   // last bytes dropped while hunting for sync
    uint8_t  sampleLen;
};
struct DbgDump {
    char    tag[40];
    uint8_t len;
    uint8_t data[SRXL2_MAX_FRAME];
};
static DbgCounters   dbg;
static QueueHandle_t dbgDumps;
static uint32_t      dbgLastReportMs, dbgLastCrcDumpMs, dbgLastTxDumpMs;
static uint32_t      dbgLastDumpMs[256]; // per frame type
static uint32_t      dbgFrameUs;         // when the last frame was parsed

static void dbgPrintHex(const char* tag, const uint8_t* data, size_t len) {
    char hex[SRXL2_MAX_FRAME * 3 + 1];
    size_t n = 0;
    for (size_t i = 0; i < len && n + 4 <= sizeof(hex); i++)
        n += snprintf(&hex[n], sizeof(hex) - n, "%02X ", data[i]);
    hex[n] = '\0';
    log_i("[SRXL2 dbg] %s len=%u: %s", tag, static_cast<unsigned>(len), hex);
}

// Task side: queue a dump for loop() to print, never blocking
static void dbgHex(const char* tag, const uint8_t* data, size_t len) {
    DbgDump d;
    strncpy(d.tag, tag, sizeof(d.tag) - 1);
    d.tag[sizeof(d.tag) - 1] = '\0';
    d.len = len < sizeof(d.data) ? len : sizeof(d.data);
    memcpy(d.data, data, d.len);
    xQueueSend(dbgDumps, &d, 0);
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
    dbgFrameUs = micros();
    if (!crcOk) {
        dbg.crcFails++;
        if (now - dbgLastCrcDumpMs >= DBG_INTERVAL_MS) {
            dbgLastCrcDumpMs = now;
            const uint16_t actual = (static_cast<uint16_t>(frame[len - 2]) << 8) | frame[len - 1];
            char tag[40];
            snprintf(tag, sizeof(tag), "bad CRC %04X, expected %04X", actual, Srxl2::frameCrc(frame, len));
            dbgHex(tag, frame, len);
        }
        return;
    }
    dbg.framesOk++;
    if (isVtx) dbg.vtxFrames++;
    if (Srxl2::replyIdOf(frame, len) == SRXL_MY_DEVICE_ID) dbg.pollsForUs++;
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
        const uint32_t latency = micros() - dbgFrameUs;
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
#define DBG(...) do { __VA_ARGS__; } while (0)
#else
#define DBG(...) do {} while (0)
#endif
#else
#define SRXL2_LOCK()   do {} while (0)
#define SRXL2_UNLOCK() do {} while (0)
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

size_t Srxl2::buildTelemetryReply(uint8_t* frame, size_t frameSize, uint8_t masterId,
                                  const VtxTelemetry& t) {
    const uint8_t dest = masterId ? masterId : SRXL_BROADCAST_ID;
    return buildTelemetryFrame(frame, frameSize, dest, t.band, t.channel, t.pit, t.power, t.powerMw);
}

void Srxl2::setTelemetry(const VtxTelemetry& t) {
    SRXL2_LOCK();
    _telem = t;
    SRXL2_UNLOCK();
}

VtxTelemetry Srxl2::telemetry() const {
    SRXL2_LOCK();
    const VtxTelemetry t = _telem;
    SRXL2_UNLOCK();
    return t;
}

// The master's ID survives a reset, as the reference keeps pMasterRcvr:
// telemetry to 0xFF would make the master re-handshake the whole bus
void Srxl2::resetLink(uint32_t now) {
    _state    = STARTUP;
    _lastRxMs = now;
    _lastTxMs = now - ANNOUNCE_MS; // first announcement goes out without waiting
}

Srxl2::Action Srxl2::onFrame(const uint8_t* frame, size_t len, uint32_t now) {
    _lastRxMs = now;
    Action action;
    if (frame[1] == SRXL_HANDSHAKE_ID && len >= 14) {
        const uint8_t src  = frame[3];
        const uint8_t dest = frame[4];
        if (dest == SRXL_BROADCAST_ID) {
            // Master closing the handshake round: the bus is up
            _masterId = src;
            _state    = RUNNING;
        } else if (dest == SRXL_MY_DEVICE_ID) {
            // While announcing, the master's handshake answers ours; otherwise reply
            if (_state != ANNOUNCE) action = {Action::HANDSHAKE, src};
            _state = LISTEN;
        } else {
            _state = LISTEN; // another device's handshake round
        }
        return action;
    }
    if (_state != RUNNING) _state = RUNNING;
    if (replyIdOf(frame, len) == SRXL_MY_DEVICE_ID) action.kind = Action::TELEMETRY;
    return action;
}

int16_t Srxl2::handshakeDue(uint32_t now) {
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
static constexpr uint32_t ECHO_TIMEOUT_MS = 10;

void Srxl2::sendFrame(const uint8_t* frame, size_t len) {
    DBG(dbgTx(frame, len));
    srxlSerial.write(frame, len);
    srxlSerial.flush();
    // Discard loopback echo — TX and RX share the same pin in half-duplex mode.
    // readBytes() waits inside the UART driver (up to ECHO_TIMEOUT_MS) until
    // all len bytes are in, so the task blocks instead of spinning.
    uint8_t echo[SRXL2_MAX_FRAME];
    srxlSerial.readBytes(echo, len);
}

void Srxl2::sendHandshake(uint8_t destId) {
    uint8_t frame[14];
    const uint32_t uid = static_cast<uint32_t>(ESP.getEfuseMac());
    const size_t len = buildHandshakeFrame(frame, sizeof(frame), uid, destId);
    sendFrame(frame, len);
}

void Srxl2::sendTelemetry() {
    uint8_t frame[22];
    const size_t len = buildTelemetryReply(frame, sizeof(frame), _masterId, telemetry());
    sendFrame(frame, len);
}

void Srxl2::begin(RxMode mode) {
    _detect.begin(mode, millis());
    srxlSerial.begin(115200, SERIAL_8N1, PIN_SRXL2_RX, PIN_SRXL2_TX);
    // TX is bridged to RX and the receiver's single wire, so it may only pull
    // low; a push-pull TX idling high would fight the receiver's replies.
    // Only the pad's open-drain bit is set so the UART routing stays intact.
    gpio_ll_od_enable(&GPIO, PIN_SRXL2_TX);
    gpio_pullup_en(static_cast<gpio_num_t>(PIN_SRXL2_RX));
    srxlSerial.setTimeout(ECHO_TIMEOUT_MS);
    resetLink(millis());
    sVtxQueue = xQueueCreate(1, sizeof(VtxPacket));
    DBG(dbgDumps = xQueueCreate(DBG_DUMP_SLOTS, sizeof(DbgDump)));
    // Single core, so no pinning
    xTaskCreate(taskEntry, "srxl2", TASK_STACK, this, TASK_PRIORITY, &sTask);
}

bool Srxl2::takeVtxCommand(VtxPacket& out) {
    return sVtxQueue && xQueueReceive(sVtxQueue, &out, 0) == pdTRUE;
}

void Srxl2::taskEntry(void* self) {
    static_cast<Srxl2*>(self)->run();
}

void Srxl2::run() {
    uint8_t satFrame[SpektrumSat::FRAME_LEN];
    for (;;) {
        // Until RxDetect settles, every byte goes to both parsers
        const uint32_t nowUs = micros();
        while (srxlSerial.available()) {
            const uint8_t b = srxlSerial.read();
            if (_detect.wantsSat())   _satFramer.feed(b, nowUs);
            if (_detect.wantsSrxl2()) processByte(b);
        }
        if (_detect.wantsSat() && _satFramer.poll(micros(), satFrame)) processSatFrame(satFrame);
        // handshakeDue() keeps the link timers running even while we must
        // stay silent; only the send is held back
        const uint32_t now = millis();
        if (_detect.wantsSrxl2()) {
            const int16_t hs = handshakeDue(now);
            if (hs != NO_HANDSHAKE && _detect.mayTransmit(now)) sendHandshake(static_cast<uint8_t>(hs));
        }
        // Always block. On one core a priority-12 task that spins starves
        // everything below it. 1 ms is ~11 bytes at 115200 baud.
        vTaskDelay(1);
    }
}

void Srxl2::processByte(uint8_t b) {
    DBG(dbg.bytesRx++);
    if (_bufLen == 0 && b != SRXL2_SYNC) {
        DBG(dbgDropUnsynced(b));
        return;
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
        processBuffer();
        _bufLen = 0;
    }
}

void Srxl2::processBuffer() {
    const bool crcOk = crcValid(_buf, _bufLen);
    bool isVtx = false;
    Action action;
    if (crcOk) {
        _detect.onSrxl2Frame();
        action = onFrame(_buf, _bufLen, millis());
        VtxPacket pkt;
        isVtx = parseVtx(_buf, _bufLen, &pkt);
        if (isVtx) xQueueOverwrite(sVtxQueue, &pkt);
    }
    DBG(dbgFrame(_buf, _bufLen, crcOk, isVtx));
    if (action.kind == Action::NONE) return;
    // Only a reply to the newest frame is on time. If more bytes are already
    // waiting (the task was pre-empted), the master has moved on: a reply now
    // would collide, and sendFrame() would swallow those bytes as our echo.
    if (srxlSerial.available()) {
        DBG(if (action.kind == Action::TELEMETRY) dbg.pollsSkipped++);
        return;
    }
    if (!_detect.mayTransmit(millis())) return;
    if (action.kind == Action::TELEMETRY) sendTelemetry();
    else                                  sendHandshake(action.dest);
}

void Srxl2::processSatFrame(const uint8_t* frame) {
    // A 16-byte SRXL2 frame (e.g. a handshake reply) is not a satellite frame
    if (frame[0] == SRXL2_SYNC && crcValid(frame, SpektrumSat::FRAME_LEN)) return;
    const uint32_t now = millis();
    _detect.onSatFrame(now);
    if (_detect.type() != RxType::SATELLITE) return;
    DBG(dbg.satFrames++);
    VtxPacket pkt;
    if (!SpektrumSat::parseVtx(frame, &pkt)) return;
    if (!_satVtx.isNew(SpektrumSat::vtxWord(frame), now)) return;
    xQueueOverwrite(sVtxQueue, &pkt);
    DBG(dbg.satVtx++; dbgHex("sat VTX", frame, SpektrumSat::FRAME_LEN));
}

void Srxl2::printDebug() {
#ifdef SRXL2_DEBUG
    static const char* const STATE_NAMES[] = {"startup", "announce", "listen", "running"};
    static const char* const RX_NAMES[]    = {"detecting", "srxl2", "satellite"};
    DbgDump d;
    while (xQueueReceive(dbgDumps, &d, 0) == pdTRUE) dbgPrintHex(d.tag, d.data, d.len);
    const uint32_t now = millis();
    if (now - dbgLastReportMs < DBG_INTERVAL_MS) return;
    dbgLastReportMs = now;
    SRXL2_LOCK();
    const DbgCounters c = dbg;
    dbg = {};
    SRXL2_UNLOCK();
    log_i("[SRXL2 dbg] 1s: rx=%s state=%s master=%02X bytes=%u frames=%u vtx=%u badCRC=%u unsynced=%u lenErr=%u overflow=%u hsTx=%u telemTx=%u polls=%u skipped=%u replyMaxUs=%u satFrames=%u satVtx=%u stackFree=%u",
          RX_NAMES[static_cast<uint8_t>(rxType()) % 3], STATE_NAMES[state() & 3], _masterId,
          c.bytesRx, c.framesOk, c.vtxFrames, c.crcFails,
          c.unsynced, c.lenErrors, c.overflows, c.handshakeTx, c.telemTx, c.pollsForUs,
          c.pollsSkipped, static_cast<unsigned>(c.replyLatencyMaxUs), c.satFrames, c.satVtx,
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(sTask)));
    // Bytes that never line up with 0xA6 usually mean the port is not SRXL2
    // (wrong baud, inverted signal, or a different protocol).
    if (c.unsynced && c.sampleLen) dbgPrintHex("unsynced sample", c.sample, c.sampleLen);
#endif
}
#endif
