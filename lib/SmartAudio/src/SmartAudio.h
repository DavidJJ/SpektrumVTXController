#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxProtocol.h"

#define SA_CMD_GET_SETTINGS    0x03
#define SA_CMD_SET_POWER       0x05
#define SA_CMD_SET_CHANNEL     0x07
#define SA_CMD_SET_FREQ        0x09
#define SA_CMD_SET_MODE        0x0B
#define SA_RESPONSE_TIMEOUT_MS 120   // matches Betaflight SMARTAUDIO_CMD_TIMEOUT

// Get Settings response codes (Betaflight: request_cmd >> 1, V2 adds 0x08)
#define SA_RSP_GET_SETTINGS_V1  0x01
#define SA_RSP_GET_SETTINGS_V2  0x09
#define SA_RSP_GET_SETTINGS_V21 0x11

// Set-command ack response codes (VTX echoes request_cmd >> 1 on V2+)
#define SA_RSP_SET_POWER   0x02
#define SA_RSP_SET_CHANNEL 0x03
#define SA_RSP_SET_FREQ    0x04
#define SA_RSP_SET_MODE    0x05

// Get Settings operation-mode bits (TBS spec rev 09, "Operation Mode Response")
#define SA_MODE_GET_FREQ_BY_FREQ 0x01
#define SA_MODE_GET_PITMODE      0x02

// Set Mode bits (TBS spec rev 09, "Set Mode")
#define SA_MODE_CLR_PITMODE  0x04
#define SA_MODE_SET_UNLOCK   0x08   // leaving this clear LOCKS the VTX

#define SA_POWER_DBM_FLAG    0x80   // V2.1: set power in dBm

#define SA_NUM_CHANNELS 40

// Internal SA response struct — not part of the public protocol interface
struct SaSettings {
    uint8_t  saVersion;
    uint8_t  channel;
    uint8_t  powerIndex;
    uint8_t  opMode;
    uint16_t freqMhz;
    uint8_t  powerDbm;
};

class SmartAudio : public VtxProtocol {
public:
    void begin() override;
    bool getSettings(VtxStatus& out) override;
    bool setChannel(uint8_t band, uint8_t channel) override;
    bool setFrequency(uint16_t freqMhz, uint8_t band, uint8_t channel) override;
    bool setPower(uint16_t powerValue) override;
    bool setPitMode(bool enable) override;
    bool isNativeChannel(uint8_t band, uint8_t channel, uint16_t freqMhz) const override;

    static uint8_t   crc8dvb(const uint8_t* data, size_t data_len, uint8_t crc_seed = 0);
    static size_t    buildSetFreqFrame(uint8_t* frame, size_t frame_capacity, uint16_t freqMhz);
    static size_t    buildSetPowerFrame(uint8_t* frame, size_t frame_capacity, uint8_t powerByte);
    static size_t    buildSetChannelFrame(uint8_t* frame, size_t frame_capacity, uint8_t saChannelByte);
    static size_t    buildSetModeFrame(uint8_t* frame, size_t frame_capacity, uint8_t mode);
    static size_t    buildGetSettingsFrame(uint8_t* frame, size_t frame_capacity);
    static bool      parseSettingsBuffer(const uint8_t* response_buf, size_t response_len, SaSettings& out);
    // Scans raw RX bytes for a valid reply to request `requestCmd` (an SA_CMD_*
    // value), skipping our own echoed command and any noise. For Get Settings
    // the parsed settings land in `out`; set-command acks leave it untouched.
    static bool      findReply(const uint8_t* rx, size_t rx_len, uint8_t requestCmd, SaSettings& out);
    static VtxStatus toVtxStatus(const SaSettings& sa); // public for unit tests
    // SA channel-table index (0-39) for a Spektrum band/channel, or -1.
    static int       saChannelIndex(uint8_t band, uint8_t channel);
    // SA channel-table index for `freqMhz`, or -1 if absent. When the given
    // Spektrum band/channel sits at that frequency it wins over other entries
    // with the same frequency (F8 and R7 are both 5880 MHz).
    static int       channelForFreq(uint16_t freqMhz,
                                    uint8_t band = VTX_NO_CHANNEL, uint8_t channel = VTX_NO_CHANNEL);

private:
    uint8_t _saVersion = 0;  // cached from last successful Get Settings response
    bool transact(const uint8_t* frame, size_t len, SaSettings& out);
};
