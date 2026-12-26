#include "VtxRequests.h"
#include <string.h>

void VtxRequests::begin(VtxProtocol* vtx, const char* protocolName) {
    _state = VtxState{};
    _state.powerLevel    = _cfg.powerLevel;
    _state.vtxPowerLevel = VtxController::NO_POWER_LEVEL;
    command(_cfg.band, _cfg.channel);
    strncpy(_state.vtxProtocol, protocolName ? protocolName : "", sizeof(_state.vtxProtocol) - 1);
    _ctl.begin(vtx);
}

void VtxRequests::setReceiver(RxType type, bool linked) {
    _state.rxType     = static_cast<uint8_t>(type);
    _state.srxlActive = linked;
}

VtxRequests::Outcome VtxRequests::onReceiver(const VtxPacket& pkt) {
    if (_haveLastRx && pkt.band == _lastRx.band && pkt.channel == _lastRx.channel &&
        pkt.power == _lastRx.power && pkt.pit == _lastRx.pit) {
        return Outcome::REPEAT;
    }
    _lastRx     = pkt;
    _haveLastRx = true;

    const bool channelOk = _ctl.requestChannel(pkt.band, pkt.channel);
    if (channelOk) command(pkt.band, pkt.channel);
    if (_ctl.requestPowerLevel(pkt.power)) _state.powerLevel = pkt.power;
    _ctl.requestPitMode(pkt.pit);
    return channelOk ? Outcome::APPLIED : Outcome::CHANNEL_REJECTED;
}

void VtxRequests::onWeb(const VtxCmd& cmd) {
    _ctl.requestChannel(cmd.band, cmd.channel);
    _ctl.requestPowerLevel(cmd.powerLevel);
    command(cmd.band, cmd.channel);
    _state.powerLevel = cmd.powerLevel;
    _state.reqSeq     = cmd.seq;
    if (_state.rxType == static_cast<uint8_t>(RxType::SATELLITE)) _haveLastRx = false;
}

void VtxRequests::tick(uint32_t now) {
    _ctl.tick(now);
    refresh(now);
}

VtxTelemetry VtxRequests::telemetry() const {
    VtxTelemetry t;
    t.band    = _state.srxlBand;
    t.channel = _state.srxlChannel;
    t.pit     = _state.pitMode ? 1 : 0;
    t.power   = _state.powerLevel;
    t.powerMw = _cfg.powerMw(_state.powerLevel);
    return t;
}

void VtxRequests::command(uint8_t band, uint8_t channel) {
    _state.srxlBand    = band;
    _state.srxlChannel = channel;
    _state.activeFreqMhz = (band < VTX_NUM_BANDS && channel < VTX_NUM_CHANNELS)
                         ? _cfg.freqTable[band][channel] : 0;
}

// Copies the request and what the VTX last reported into the state
void VtxRequests::refresh(uint32_t now) {
    _state.vtxLinked = _ctl.linked(now);
    _state.vtxSync   = static_cast<uint8_t>(_ctl.sync());
    const VtxController::Request& req = _ctl.request();
    _state.reqFreqMhz    = req.hasFreq ? req.freqMhz : 0;
    _state.reqBand       = req.band;
    _state.reqChannel    = req.channel;
    _state.reqPowerValue = req.powerValue;
    _state.reqHasPower   = req.hasPower;
    if (!_ctl.hasStatus()) return;
    const VtxStatus& v = _ctl.status();
    _state.vtxSettingsValid   = true;
    _state.vtxProtocolVersion = v.protocolVersion;
    _state.vtxFreqMhz         = v.freqMhz;
    _state.vtxBand            = v.band;
    _state.vtxChannel         = v.channel;
    _state.vtxPowerValue      = v.powerValue;
    _state.vtxPowerLevel      = _ctl.powerLevelFor(v.powerValue);
    _state.vtxPowerDbm        = v.powerDbm;
    _state.vtxPitMode         = v.pitMode;
    _state.pitMode            = v.pitMode;
}
