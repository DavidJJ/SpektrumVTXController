#include "VtxShown.h"

VtxShown vtxShown(const VtxState& s, const VtxConfig& cfg) {
    VtxShown v{};
    v.band = v.channel = VTX_NO_CHANNEL;
    v.powerLevel = 0xFF;
    if (!s.vtxSettingsValid) return v;

    v.valid      = true;
    v.freqMhz    = s.vtxFreqMhz;
    v.powerLevel = s.vtxPowerLevel;
    v.pitMode    = s.vtxPitMode;

    if (s.vtxBand < VTX_NUM_BANDS && s.vtxChannel < VTX_NUM_CHANNELS) {
        v.band    = s.vtxBand;
        v.channel = s.vtxChannel;
    } else if (s.reqFreqMhz == s.vtxFreqMhz && s.reqBand < VTX_NUM_BANDS &&
               s.reqChannel < VTX_NUM_CHANNELS) {
        v.band    = s.reqBand;
        v.channel = s.reqChannel;
    } else {
        for (uint8_t b = 0; b < VTX_NUM_BANDS && v.band == VTX_NO_CHANNEL; b++) {
            for (uint8_t c = 0; c < VTX_NUM_CHANNELS; c++) {
                if (cfg.freqTable[b][c] == s.vtxFreqMhz) {
                    v.band = b; v.channel = c;
                    break;
                }
            }
        }
    }
    return v;
}
