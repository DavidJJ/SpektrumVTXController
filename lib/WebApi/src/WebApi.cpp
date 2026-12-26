#include "WebApi.h"
#include <stdio.h>
#include <string.h>

static WebApi::Result reply(int status, const char* body) {
    WebApi::Result r;
    r.status = status;
    snprintf(r.body, sizeof(r.body), "%s", body);
    return r;
}

WebApi::Result WebApi::postVtx(const JsonDocument& body) {
    const uint8_t band  = body["band"]       | _cfg.band;
    const uint8_t ch    = body["channel"]    | _cfg.channel;
    const uint8_t power = body["powerLevel"] | _cfg.powerLevel;

    if (band >= VTX_NUM_BANDS || ch >= VTX_NUM_CHANNELS || power > WEB_MAX_POWER_LEVEL) {
        return reply(400, "{\"error\":\"out of range\"}");
    }
    if (_cfg.freqTable[band][ch] == 0) {
        return reply(400, "{\"error\":\"no frequency set for this channel\"}");
    }

    _cfg.band       = band;
    _cfg.channel    = ch;
    _cfg.powerLevel = power;

    _seq = (_seq == 0xFFFF) ? 1 : _seq + 1;  // 0 means "no request" in VtxState.reqSeq
    Result r;
    r.save      = true;
    r.hasVtxCmd = true;
    r.vtxCmd    = VtxCmd{band, ch, power, _seq};
    snprintf(r.body, sizeof(r.body), "{\"ok\":true,\"seq\":%u}", _seq);
    return r;
}

WebApi::Result WebApi::postConfig(const JsonDocument& body) {
    char oldProtocol[sizeof(_cfg.protocol)];
    char oldReceiver[sizeof(_cfg.receiver)];
    memcpy(oldProtocol, _cfg.protocol, sizeof(oldProtocol));
    memcpy(oldReceiver, _cfg.receiver, sizeof(oldReceiver));

    _cfg.fromJson(body);

    const bool bootChoiceChanged = strcmp(oldProtocol, _cfg.protocol) != 0 ||
                                   strcmp(oldReceiver, _cfg.receiver) != 0;
    const bool restart = (body["restart"] | false) || bootChoiceChanged;
    Result r = reply(200, restart ? "{\"ok\":true,\"restart\":true}" : "{\"ok\":true}");
    r.save    = true;
    r.restart = restart;
    return r;
}
