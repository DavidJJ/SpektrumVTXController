#include "WebUI.h"
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

static AsyncWebServer server(80);
static bool sRestartPending = false;

void WebUI::begin(VtxConfig* cfg, ConfigStore* store) {
    static bool started = false;
    if (started) return;
    started = true;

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

    server.onNotFound([](AsyncWebServerRequest* req) {
        req->send(404, "text/plain", "Not found");
    });

    server.begin();
}

bool WebUI::restartPending() const { return sRestartPending; }
