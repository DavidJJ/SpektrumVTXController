#include "SpektrumSat.h"
#include <string.h>

uint32_t SpektrumSat::vtxWord(const uint8_t* frame) {
    return (static_cast<uint32_t>(frame[12]) << 24) | (static_cast<uint32_t>(frame[13]) << 16) |
           (static_cast<uint32_t>(frame[14]) <<  8) |  static_cast<uint32_t>(frame[15]);
}

bool SpektrumSat::parseVtx(const uint8_t* frame, VtxPacket* out) {
    const uint32_t word = vtxWord(frame);
    if ((word & VTX_MARKER_MASK) != VTX_MARKER) return false;
    // Only phase-0 frames carry it (bit 15 of the first servo word), as
    // Betaflight checks; in 1024 mode channel IDs 0-6 keep that bit clear too
    if (frame[2] & 0x80) return false;
    out->band    = (word >> 21) & 0x07;
    out->channel = (word >> 16) & 0x0F;
    out->pit     = (word >>  4) & 0x01;
    out->power   =  word        & 0x07;
    return true;
}

void SatFramer::closeBurst() {
    if (_len == SpektrumSat::FRAME_LEN && !_overrun) {
        memcpy(_ready, _buf, sizeof(_ready));
        _hasReady = true;
    }
    _len     = 0;
    _overrun = false;
}

void SatFramer::feed(uint8_t b, uint32_t nowUs) {
    if ((_len || _overrun) && nowUs - _lastUs >= GAP_US) closeBurst();
    _lastUs = nowUs;
    if (_len < SpektrumSat::FRAME_LEN) _buf[_len++] = b;
    else                               _overrun = true;
}

bool SatFramer::poll(uint32_t nowUs, uint8_t* out) {
    if ((_len || _overrun) && nowUs - _lastUs >= GAP_US) closeBurst();
    if (!_hasReady) return false;
    memcpy(out, _ready, sizeof(_ready));
    _hasReady = false;
    return true;
}

bool SatVtxFilter::isNew(uint32_t word, uint32_t nowMs) {
    const bool repeat = _have && word == _word && nowMs - _lastMs < REPEAT_MS;
    _word   = word;
    _lastMs = nowMs;
    _have   = true;
    return !repeat;
}
