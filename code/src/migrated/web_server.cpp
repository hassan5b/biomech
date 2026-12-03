#include "web_server.h"
#include "motion.h"
#include "playback.h"
#include "wifi_config.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <WiFi.h>
#include <string.h>

namespace {
constexpr size_t MAX_MESSAGE = Playback::QUEUE_LIMIT * 12 + 128;
static_assert(MAX_MESSAGE <= WEBSOCKETS_MAX_DATA_SIZE, "Queue exceeds the WebSocket frame limit");
constexpr char ORIGIN[] = "http://192.168.4.1";
const char *mandatoryHeaders[] = {"Origin"};

class LocalSocketServer final : public WebSocketsServer {
public:
  using WebSocketsServer::WebSocketsServer;

  void poll() {
    handleNewClients();
    for (auto &client : _clients) {
      if (!client.tcp || client.status != WSC_HEADER) continue;
      auto &stream = static_cast<Stream &>(*client.tcp);
      // Arduino-ESP32 2.x uses seconds on WiFiClient and milliseconds on Stream.
      // Keep a partial HTTP upgrade from holding up the playback loop.
      if (stream.getTimeout() != HEADER_GAP_MS) {
        client.tcp->setTimeout(1);
        stream.setTimeout(HEADER_GAP_MS);
      }
    }
    WebSocketsServerCore::loop();
  }

private:
  static constexpr unsigned long HEADER_GAP_MS = 25;
};

WebServer http(80);
LocalSocketServer socket(81);
bool networkReady = false;
bool filesystemReady = false;
bool clients[WEBSOCKETS_SERVER_CLIENT_MAX] = {};
int owner = -1;
uint32_t lastStationCheck = 0;
uint32_t publishedRevision = 0;
int publishedOwner = -1;

void serve(const char *path, const char *mime) {
  File asset;
  if (filesystemReady) asset = LittleFS.open(path, "r");
  if (!asset) {
    http.send(503, "text/plain", "Website assets unavailable. Upload the LittleFS image.");
    return;
  }
  http.sendHeader("Cache-Control", "no-store");
  http.streamFile(asset, mime);
}

void runHttp(void *) {
  http.begin();
  for (;;) {
    http.handleClient();
    delay(2);
  }
}

void send(uint8_t client, const JsonDocument &data) {
  char encoded[768];
  if (measureJson(data) >= sizeof(encoded)) return;
  const size_t length = serializeJson(data, encoded);
  socket.sendTXT(client, encoded, length);
}

void writeCharacter(JsonDocument &data, const char *field, uint16_t character) {
  if (character == 0) {
    data[field] = nullptr;
    return;
  }
  char label[4];
  const auto length = TextBraille::writeUtf8(character, label);
  data[field] = JsonString(label, length);
}

void sendStatus(uint8_t client) {
  const auto &current = Playback::snapshot();
  JsonDocument data;
  data["type"] = "status";
  data["connected"] = true;
  data["pca_ready"] = Motion::ready();
  data["serial_busy"] = Motion::busy();
  data["version"] = BRAILLE_WEB_VERSION;
  data["control"] = owner == client;
  data["control_available"] = owner < 0;
  data["playback"] = Playback::stateName(current.state);
  data["current_index"] = current.index;
  data["total_characters"] = current.total;
  data["total_cells"] = current.total;
  writeCharacter(data, "current_character", current.character);
  if (current.character) data["cell_kind"] = TextBraille::kindName(current.cellKind);
  data["dots"] = nullptr;
  if (current.dotsKnown) data["dots"] = current.dots;
  data["playback_error"] = current.error;
  data["queue_limit"] = Playback::QUEUE_LIMIT;
  data["text_byte_limit"] = Playback::INPUT_BYTE_LIMIT;
  data["dwell_ms"] = current.dwellMs;
  data["dwell_min_ms"] = Playback::DWELL_MIN_MS;
  data["dwell_max_ms"] = Playback::DWELL_MAX_MS;
#if BRAILLE_WEB_VERSION == 2
  data["transition_mode"] = Transition::name(current.mode);
  data["transition_ms"] = current.intervalMs;
  data["transition_min_ms"] = Transition::INTERVAL_MIN_MS;
  data["transition_max_ms"] = Transition::INTERVAL_MAX_MS;
  writeCharacter(data, "target_character", current.target.character);
  if (current.target.character) data["target_kind"] = TextBraille::kindName(current.target.kind);
#endif
  send(client, data);
}

void reply(uint8_t client, JsonVariantConst id, JsonString verb, Playback::Result result) {
  JsonDocument data;
  data["type"] = result ? "ack" : "error";
  if (id.is<uint32_t>()) data["id"] = id.as<uint32_t>();
  if (!verb.isNull()) data["command"] = verb;
  if (!result) {
    data["message"] = result.message;
    if (result.position) data["position"] = result.position;
  } else if (!verb.isNull() &&
             (strcmp(verb.c_str(), "validate_text") == 0 || strcmp(verb.c_str(), "queue_text") == 0)) {
    data["cells"] = result.cells;
  }
  send(client, data);
}

Playback::Result execute(uint8_t client, const char *verb, JsonObjectConst request) {
  if (strcmp(verb, "status") == 0) return {};
  if (strcmp(verb, "validate_text") == 0) {
    const auto text = request["text"].as<JsonString>();
    if (text.isNull()) return {"Expected a text string."};
    return Playback::validate(text.c_str(), text.size());
  }
  if (strcmp(verb, "hello") == 0) {
    if (owner < 0) owner = client;
    return {};
  }
  if (owner != client) return {"Another browser has control. Only the controller can send commands."};

  if (strcmp(verb, "queue_text") == 0 || strcmp(verb, "manual_letter") == 0) {
    const bool queue = strcmp(verb, "queue_text") == 0;
    const JsonString text = request[queue ? "text" : "character"].as<JsonString>();
    if (text.isNull()) return {"Expected a text string."};
    return queue ? Playback::queue(text.c_str(), text.size()) : Playback::manual(text.c_str(), text.size());
  }
  if (strcmp(verb, "manual_cell") == 0) {
    if (!request["dots"].is<uint8_t>()) return {"Expected an integer six-dot mask."};
    return Playback::manualCell(request["dots"].as<uint8_t>());
  }
  if (strcmp(verb, "play") == 0) return Playback::play();
  if (strcmp(verb, "pause") == 0) return Playback::pause();
  if (strcmp(verb, "resume") == 0) return Playback::resume();
  if (strcmp(verb, "stop") == 0) return Playback::stop();
  if (strcmp(verb, "clear") == 0) return Playback::clear();
  if (strcmp(verb, "next") == 0) return Playback::next();
  if (strcmp(verb, "set_settings") == 0) {
    if (!request["dwell_ms"].is<uint16_t>()) return {"Dwell time must be an integer in milliseconds."};
    const auto dwell = request["dwell_ms"].as<uint16_t>();
#if BRAILLE_WEB_VERSION == 2
    auto mode = Playback::snapshot().mode;
    auto interval = Playback::snapshot().intervalMs;
    if (!request["transition_mode"].isUnbound()) {
      const auto text = request["transition_mode"].as<JsonString>();
      if (text.isNull() || text.size() != strlen(text.c_str()) || !Transition::parseMode(text.c_str(), mode)) {
        return {"Select direct, forward, or reverse transition mode."};
      }
    }
    if (!request["transition_ms"].isUnbound()) {
      if (!request["transition_ms"].is<uint16_t>()) return {"Transition interval must be an integer in milliseconds."};
      interval = request["transition_ms"].as<uint16_t>();
    }
    return Playback::setTiming(dwell, mode, interval);
#else
    if (!request["transition_mode"].isUnbound() || !request["transition_ms"].isUnbound()) {
      return {"Sweep timing requires V2 firmware."};
    }
    return Playback::setTiming(dwell);
#endif
  }
  return {"Unknown command."};
}

void receive(uint8_t client, const uint8_t *payload, size_t length) {
  if (length == 0 || length > MAX_MESSAGE) {
    reply(client, {}, {}, {"Message exceeds the allowed size or is empty."});
    return;
  }
  JsonDocument data;
  if (deserializeJson(data, payload, length, DeserializationOption::NestingLimit(3)) || !data.is<JsonObject>()) {
    reply(client, {}, {}, {"Expected a JSON command object."});
    return;
  }
  const auto request = data.as<JsonObjectConst>();
  const auto verb = request["type"].as<JsonString>();
  if (verb.isNull() || verb.size() > 24 || verb.size() != strlen(verb.c_str())) {
    reply(client, request["id"], {}, {"Invalid command type."});
    return;
  }
  const auto result = execute(client, verb.c_str(), request);
  // Send the new state before acknowledging, so the next browser command sees it.
  if (strcmp(verb.c_str(), "validate_text") != 0) sendStatus(client);
  reply(client, request["id"], verb, result);
}

void releaseControl() {
  owner = -1;
  Playback::controlLost();
}

void onSocket(uint8_t client, WStype_t type, uint8_t *payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED:
      if (length != 3 || memcmp(payload, "/ws", 3) != 0) {
        socket.disconnect(client);
        return;
      }
      clients[client] = true;
      sendStatus(client);
      break;
    case WStype_DISCONNECTED:
      clients[client] = false;
      if (owner == client) releaseControl();
      break;
    case WStype_TEXT:
      receive(client, payload, length);
      break;
    case WStype_BIN:
    case WStype_FRAGMENT_TEXT_START:
    case WStype_FRAGMENT_BIN_START:
      reply(client, {}, {}, {"Send a single JSON text frame."});
      socket.disconnect(client);
      break;
    default:
      break;
  }
}
} // namespace

namespace LocalWeb {
void begin() {
  filesystemReady = LittleFS.begin(false);
  if (!filesystemReady) Serial.println("LittleFS unavailable. Upload the filesystem image.");
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(LocalWiFi::SSID, LocalWiFi::PASSWORD)) {
    Serial.println("Could not start the local Wi-Fi access point.");
    return;
  }
  http.on("/", HTTP_GET, [] { serve("/index.html", "text/html; charset=utf-8"); });
  http.on("/style.css", HTTP_GET, [] { serve("/style.css", "text/css; charset=utf-8"); });
  http.on("/app.js", HTTP_GET, [] { serve("/app.js", "text/javascript; charset=utf-8"); });
  if (xTaskCreate(runHttp, "braille-http", 6144, nullptr, 1, nullptr) != pdPASS) {
    Serial.println("Could not start the HTTP server.");
    return;
  }

  socket.begin();
  socket.onValidateHttpHeader([](String name, String value) {
    return !name.equalsIgnoreCase("Origin") || value == ORIGIN;
  }, mandatoryHeaders, 1);
  socket.onEvent(onSocket);
  socket.enableHeartbeat(1500, 750, 1);
  networkReady = true;
  Serial.printf("Local web interface: %s | http://%s\n", LocalWiFi::SSID, WiFi.softAPIP().toString().c_str());
}

void poll() {
  if (!networkReady) return;
  const uint32_t now = millis();
  if (owner >= 0 && now - lastStationCheck >= 100) {
    lastStationCheck = now;
    if (WiFi.softAPgetStationNum() == 0) {
      const uint8_t client = owner;
      releaseControl();
      socket.disconnect(client);
    }
  }
  socket.poll();
  Playback::poll();
  const auto revision = Playback::snapshot().revision;
  if (revision == publishedRevision && owner == publishedOwner) return;
  publishedRevision = revision;
  publishedOwner = owner;
  for (uint8_t i = 0; i < WEBSOCKETS_SERVER_CLIENT_MAX; ++i) {
    if (clients[i]) sendStatus(i);
  }
}
} // namespace LocalWeb
