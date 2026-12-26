#pragma once
#include <stdint.h>
#include <ArduinoJson.h>
#include "VtxConfig.h"
#include "VtxRequests.h"

// Highest Spektrum power level the web UI may request. Level 7 ("Manual")
// only comes from the receiver; the page offers 0-6.
// tools/mock-server.js and data/index.html mirror this.
constexpr uint8_t WEB_MAX_POWER_LEVEL = 6;

// What the web routes decide, free of the HTTP library so it can be tested.
// lib/WebUI's AsyncWebServer routes parse the body, call one of these, then
// carry out the result: save the config, hand a VTX command to loop(),
// schedule a restart, send the reply.
class WebApi {
public:
    struct Result {
        int      status = 200;
        char     body[64] = "";
        bool     save = false;        // persist the config
        bool     restart = false;     // restart once the reply is out
        bool     hasVtxCmd = false;   // hand vtxCmd to loop()
        VtxCmd   vtxCmd{};
    };

    explicit WebApi(VtxConfig& cfg) : _cfg(cfg) {}

    // POST /api/vtx: band/channel/powerLevel, each defaulting to the saved
    // value. 400 if out of range or the frequency-table slot is empty.
    // Otherwise the config takes the new values and a numbered command goes to
    // loop(); the seq lets the page wait for the VTX's answer to *this* request.
    Result postVtx(const JsonDocument& body);

    // POST /api/config: saves all non-VTX settings. Restarts when the page
    // asks ("restart":true, for Wi-Fi changes) or when the VTX protocol or
    // receiver changed, since both are only chosen at boot.
    Result postConfig(const JsonDocument& body);

    // The SSE "state" event. Field names are pinned by
    // test/fixtures/api-contract.json, which the mock server checks too.
    static void stateJson(const VtxState& s, JsonDocument& doc);

private:
    VtxConfig& _cfg;
    uint16_t   _seq = 0;
};
