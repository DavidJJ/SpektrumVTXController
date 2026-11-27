#include "WebUI.h"
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <WiFi.h>

static AsyncWebServer    server(80);
static AsyncEventSource  sEvents("/api/events");
static bool              sRestartPending = false;
static const VtxState*  sVtxState = nullptr;

static volatile bool  sVtxCmdPending = false;
static VtxCmd         sVtxCmd        = {};
static uint16_t       sVtxSeq        = 0;

static String serializeState(const VtxState& s) {
    JsonDocument doc;
    doc["vtxLinked"]          = s.vtxLinked;
    doc["vtxSettingsValid"]   = s.vtxSettingsValid;
    doc["vtxProtocol"]        = s.vtxProtocol;
    doc["vtxProtocolVersion"] = s.vtxProtocolVersion;
    doc["vtxFreqMhz"]         = s.vtxFreqMhz;
    doc["vtxBand"]            = s.vtxBand;
    doc["vtxChannel"]         = s.vtxChannel;
    doc["vtxPowerValue"]      = s.vtxPowerValue;
    doc["vtxPowerLevel"]      = s.vtxPowerLevel;
    doc["vtxPowerDbm"]        = s.vtxPowerDbm;
    doc["vtxPitMode"]         = s.vtxPitMode;
    doc["vtxSync"]            = s.vtxSync;
    doc["reqSeq"]             = s.reqSeq;
    doc["reqFreqMhz"]         = s.reqFreqMhz;
    doc["reqBand"]            = s.reqBand;
    doc["reqChannel"]         = s.reqChannel;
    if (s.reqHasPower) doc["reqPowerValue"] = s.reqPowerValue;
    doc["srxlActive"]         = s.srxlActive;
    String body;
    serializeJson(doc, body);
    return body;
}

void WebUI::begin(VtxConfig* cfg, ConfigStore* store, const VtxState* state) {
    static bool started = false;
    if (started) return;
    started = true;

    sVtxState = state;

    server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");

    // ── GET /api/config ──────────────────────────────────────────────
    server.on("/api/config", HTTP_GET, [cfg](AsyncWebServerRequest* req) {
        JsonDocument doc;
        cfg->toJson(doc);
        String body;
        serializeJson(doc, body);
        req->send(200, "application/json", body);
    });

    // ── POST /api/config — saves all non-VTX settings ────────────────
    // Caller sets "restart":true when WiFi settings changed.
    server.on("/api/config", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [cfg, store](AsyncWebServerRequest* req, uint8_t* data,
                     size_t len, size_t index, size_t total) {
            if (index + len < total) {
                req->send(400, "application/json", "{\"error\":\"chunked body unsupported\"}");
                return;
            }
            JsonDocument doc;
            if (deserializeJson(doc, data, len)) {
                req->send(400, "application/json", "{\"error\":\"invalid JSON\"}");
                return;
            }
            const bool wantRestart = doc["restart"] | false;
            cfg->fromJson(doc);
            store->save(*cfg);
            if (wantRestart) sRestartPending = true;
            req->send(200, "application/json", "{\"ok\":true}");
        }
    );

    // ── POST /api/vtx — applies VTX settings immediately (no reboot) ─
    server.on("/api/vtx", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [cfg, store](AsyncWebServerRequest* req, uint8_t* data,
                     size_t len, size_t index, size_t total) {
            if (index + len < total) {
                req->send(400, "application/json", "{\"error\":\"chunked body unsupported\"}");
                return;
            }
            JsonDocument doc;
            if (deserializeJson(doc, data, len)) {
                req->send(400, "application/json", "{\"error\":\"invalid JSON\"}");
                return;
            }

            const uint8_t band  = doc["band"]       | cfg->band;
            const uint8_t ch    = doc["channel"]     | cfg->channel;
            const uint8_t power = doc["powerLevel"]  | cfg->powerLevel;

            if (band >= VTX_NUM_BANDS || ch >= VTX_NUM_CHANNELS || power > 6) {
                req->send(400, "application/json", "{\"error\":\"out of range\"}");
                return;
            }

            cfg->band       = band;
            cfg->channel    = ch;
            cfg->powerLevel = power;
            store->save(*cfg);

            // The seq lets the page wait for the VTX's answer to *this*
            // request instead of re-deriving the expected values itself.
            sVtxSeq = (sVtxSeq == 0xFFFF) ? 1 : sVtxSeq + 1;
            sVtxCmd = {band, ch, power, sVtxSeq};
            sVtxCmdPending = true;

            char body[32];
            snprintf(body, sizeof(body), "{\"ok\":true,\"seq\":%u}", sVtxSeq);
            req->send(200, "application/json", body);
        }
    );

    // ── GET /api/scan — WiFi network scan ────────────────────────────
    server.on("/api/scan", HTTP_GET, [](AsyncWebServerRequest* req) {
        // AP_STA allows scanning while AP is running
        const wifi_mode_t prevMode = WiFi.getMode();
        if (prevMode == WIFI_AP) WiFi.mode(WIFI_AP_STA);

        const int n = WiFi.scanNetworks(false, false);

        if (prevMode == WIFI_AP) WiFi.mode(WIFI_AP);

        JsonDocument doc;
        JsonArray arr = doc.to<JsonArray>();

        for (int i = 0; i < n && i < 20; i++) {
            JsonObject net = arr.add<JsonObject>();
            net["ssid"]  = WiFi.SSID(i);
            net["rssi"]  = WiFi.RSSI(i);
            net["secure"] = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);

            const char* auth = "Open";
            switch (WiFi.encryptionType(i)) {
                case WIFI_AUTH_WEP:           auth = "WEP";     break;
                case WIFI_AUTH_WPA_PSK:       auth = "WPA";     break;
                case WIFI_AUTH_WPA2_PSK:      auth = "WPA2";    break;
                case WIFI_AUTH_WPA_WPA2_PSK:  auth = "WPA2";    break;
                case WIFI_AUTH_WPA3_PSK:      auth = "WPA3";    break;
                case WIFI_AUTH_WPA2_WPA3_PSK: auth = "WPA2/3";  break;
                default: break;
            }
            net["authMode"] = auth;
        }
        WiFi.scanDelete();

        String body;
        serializeJson(doc, body);
        req->send(200, "application/json", body);
    });

    // ── SSE ──────────────────────────────────────────────────────────
    sEvents.onConnect([](AsyncEventSourceClient* client) {
        if (sVtxState) {
            client->send(serializeState(*sVtxState).c_str(), "state", millis());
        }
    });
    server.addHandler(&sEvents);

    server.onNotFound([](AsyncWebServerRequest* req) {
        req->send(404, "text/plain", "Not found");
    });

    server.begin();
}

void WebUI::pushState(const VtxState& state) {
    sEvents.send(serializeState(state).c_str(), "state", millis());
}

bool WebUI::restartPending() const { return sRestartPending; }

bool WebUI::pollVtxCmd(VtxCmd& out) {
    if (!sVtxCmdPending) return false;
    out = sVtxCmd;
    sVtxCmdPending = false;
    return true;
}
