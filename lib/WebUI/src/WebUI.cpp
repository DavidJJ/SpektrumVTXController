#include "WebUI.h"
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

static AsyncWebServer    server(80);
static AsyncEventSource  sEvents("/api/events");
static bool              sRestartPending = false;
static const VtxState*  sVtxState = nullptr;

static String serializeState(const VtxState& s) {
    JsonDocument doc;
    doc["vtxLinked"]        = s.vtxLinked;
    doc["vtxSettingsValid"] = s.vtxSettingsValid;
    doc["vtxSaVersion"]     = s.vtxSaVersion;
    doc["vtxFreqMhz"]       = s.vtxFreqMhz;
    doc["vtxPowerIndex"]    = s.vtxPowerIndex;
    doc["vtxPowerDbm"]      = s.vtxPowerDbm;
    doc["vtxOpMode"]        = s.vtxOpMode;
    doc["srxlActive"]       = s.srxlActive;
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

    server.on("/api/config", HTTP_GET, [cfg](AsyncWebServerRequest* req) {
        JsonDocument doc;
        cfg->toJson(doc);
        String body;
        serializeJson(doc, body);
        req->send(200, "application/json", body);
    });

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
            const DeserializationError err = deserializeJson(doc, data, len);
            if (err) {
                req->send(400, "application/json", "{\"error\":\"invalid JSON\"}");
                return;
            }
            cfg->fromJson(doc);
            store->save(*cfg);
            sRestartPending = true;
            req->send(200, "application/json", "{\"ok\":true}");
        }
    );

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
