#include "WebUI.h"
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include "Hostname.h"

static AsyncWebServer    server(80);
static AsyncEventSource  sEvents("/api/events");
static bool              sRestartPending = false;
static const VtxState*  sVtxState = nullptr;

static volatile bool  sVtxCmdPending = false;
static VtxCmd         sVtxCmd        = {};
static uint16_t       sVtxSeq        = 0;

// Collects a POST body that may arrive in several chunks (one per TCP
// segment) and parses it once the last chunk is in. Returns true only then;
// on any error it has already sent the response. The request frees
// _tempObject itself.
static bool readJsonBody(AsyncWebServerRequest* req, uint8_t* data, size_t len,
                         size_t index, size_t total, JsonDocument& doc) {
    static constexpr size_t MAX_BODY = 4096;
    if (total > MAX_BODY) {
        if (index == 0) req->send(413, "application/json", "{\"error\":\"body too large\"}");
        return false;
    }
    if (index == 0) {
        req->_tempObject = malloc(total);
        if (!req->_tempObject) {
            req->send(500, "application/json", "{\"error\":\"out of memory\"}");
            return false;
        }
    }
    if (!req->_tempObject) return false;
    memcpy(static_cast<uint8_t*>(req->_tempObject) + index, data, len);
    if (index + len < total) return false;
    if (deserializeJson(doc, static_cast<const char*>(req->_tempObject), total)) {
        req->send(400, "application/json", "{\"error\":\"invalid JSON\"}");
        return false;
    }
    return true;
}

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
    doc["rxType"]             = s.rxType == 1 ? "srxl2" : s.rxType == 2 ? "satellite" : "";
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

    // ── GET /api/export[?wifi=1] — config as a downloadable file ─────
    // Not under /api/config: a route also matches every "<uri>/…" path, so
    // GET /api/config would answer /api/config/export first.
    // Wi-Fi fields are filtered here, so a default export never sends them.
    server.on("/api/export", HTTP_GET, [cfg](AsyncWebServerRequest* req) {
        const bool includeWifi = req->hasParam("wifi") &&
                                 req->getParam("wifi")->value() == "1";
        JsonDocument doc;
        cfg->toExportJson(doc, includeWifi);
        String body;
        serializeJsonPretty(doc, body);
        AsyncWebServerResponse* res = req->beginResponse(200, "application/json", body);
        res->addHeader("Content-Disposition",
                       "attachment; filename=\"spektrum-vtx-config.json\"");
        req->send(res);
    });

    // ── POST /api/config — saves all non-VTX settings ────────────────
    // Caller sets "restart":true when WiFi settings changed. A protocol or
    // receiver change restarts too: both are only chosen at boot.
    server.on("/api/config", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [cfg, store](AsyncWebServerRequest* req, uint8_t* data,
                     size_t len, size_t index, size_t total) {
            JsonDocument doc;
            if (!readJsonBody(req, data, len, index, total, doc)) return;
            char oldProtocol[sizeof(cfg->protocol)];
            char oldReceiver[sizeof(cfg->receiver)];
            strncpy(oldProtocol, cfg->protocol, sizeof(oldProtocol));
            strncpy(oldReceiver, cfg->receiver, sizeof(oldReceiver));
            cfg->fromJson(doc);
            store->save(*cfg);
            const bool protocolChanged = strcmp(oldProtocol, cfg->protocol) != 0 ||
                                         strcmp(oldReceiver, cfg->receiver) != 0;
            const bool restart = (doc["restart"] | false) || protocolChanged;
            if (restart) sRestartPending = true;
            req->send(200, "application/json",
                      restart ? "{\"ok\":true,\"restart\":true}" : "{\"ok\":true}");
        }
    );

    // ── POST /api/vtx — applies VTX settings immediately (no reboot) ─
    server.on("/api/vtx", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [cfg, store](AsyncWebServerRequest* req, uint8_t* data,
                     size_t len, size_t index, size_t total) {
            JsonDocument doc;
            if (!readJsonBody(req, data, len, index, total, doc)) return;

            const uint8_t band  = doc["band"]       | cfg->band;
            const uint8_t ch    = doc["channel"]     | cfg->channel;
            const uint8_t power = doc["powerLevel"]  | cfg->powerLevel;

            if (band >= VTX_NUM_BANDS || ch >= VTX_NUM_CHANNELS || power > 6) {
                req->send(400, "application/json", "{\"error\":\"out of range\"}");
                return;
            }
            if (cfg->freqTable[band][ch] == 0) {
                req->send(400, "application/json",
                          "{\"error\":\"no frequency set for this channel\"}");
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
    // Asynchronous: the first call starts a scan and returns 202; the page
    // polls until it gets 200 with the results. A blocking scan would stall
    // the web server's network task (which has a watchdog) for seconds.
    server.on("/api/scan", HTTP_GET, [](AsyncWebServerRequest* req) {
        static wifi_mode_t modeBeforeScan = WIFI_MODE_NULL;
        const int16_t n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING) {
            req->send(202, "application/json", "{\"scanning\":true}");
            return;
        }
        if (n == WIFI_SCAN_FAILED) {
            // AP_STA lets the radio scan while the hotspot stays up
            modeBeforeScan = WiFi.getMode();
            if (modeBeforeScan == WIFI_AP) WiFi.mode(WIFI_AP_STA);
            if (WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) {
                if (modeBeforeScan == WIFI_AP) WiFi.mode(WIFI_AP);
                req->send(500, "application/json", "{\"error\":\"scan failed to start\"}");
                return;
            }
            req->send(202, "application/json", "{\"scanning\":true}");
            return;
        }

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
        if (modeBeforeScan == WIFI_AP) WiFi.mode(WIFI_AP);
        modeBeforeScan = WIFI_MODE_NULL;

        String body;
        serializeJson(doc, body);
        req->send(200, "application/json", body);
    });

    // ── GET /api/wifi — current connection, for the WiFi tab ─────────
    server.on("/api/wifi", HTTP_GET, [cfg](AsyncWebServerRequest* req) {
        JsonDocument doc;
        // Same rule WiFiMgr used to start mDNS; a renamed hotspot only takes
        // effect after the restart that saving it triggers
        char hostname[HOSTNAME_MAX_LEN + 1];
        hostnameFromSsid(cfg->apSsid, hostname);
        doc["hostname"]  = hostname;
        const bool sta = (WiFi.getMode() & WIFI_STA) && WiFi.status() == WL_CONNECTED;
        doc["mode"]      = sta ? "client" : "ap";
        doc["connected"] = sta;
        if (sta) {
            doc["ssid"]    = WiFi.SSID();
            doc["ip"]      = WiFi.localIP().toString();
            doc["gateway"] = WiFi.gatewayIP().toString();
            doc["rssi"]    = WiFi.RSSI();
        } else {
            doc["ssid"]    = WiFi.softAPSSID();
            doc["ip"]      = WiFi.softAPIP().toString();
        }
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

void WebUI::closeClients() {
    sEvents.close();
}

bool WebUI::restartPending() const { return sRestartPending; }

bool WebUI::pollVtxCmd(VtxCmd& out) {
    if (!sVtxCmdPending) return false;
    out = sVtxCmd;
    sVtxCmdPending = false;
    return true;
}
