#include "api_bindings.h"
#include <ArduinoJson.h>
#include <time.h>

#include "api.h"
#include "api_keys.h"
#include "api_validation.h"
#include "device_services.h"
#include "schedules.h"

namespace {
constexpr uint32_t MAX_API_BODY = 4096;
constexpr uint32_t MAX_API_TIMER_SECONDS = 4294967;
struct ApiRequest {
  String method, path, authorization, contentType, ifMatch, body;
  uint32_t contentLength = 0;
};
WiFiClient* apiClient = nullptr;

const char* statusText(int code) {
  switch (code) {
    case 200: return "OK"; case 201: return "Created"; case 202: return "Accepted";
    case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden";
    case 404: return "Not Found"; case 405: return "Method Not Allowed"; case 408: return "Request Timeout";
    case 409: return "Conflict"; case 411: return "Length Required"; case 412: return "Precondition Failed";
    case 413: return "Content Too Large"; case 415: return "Unsupported Media Type";
    case 428: return "Precondition Required"; case 429: return "Too Many Requests";
    case 431: return "Request Header Fields Too Large"; case 503: return "Service Unavailable";
    default: return "Internal Server Error";
  }
}

void responseHeaders(int status, size_t length, const String& extra = "", bool chunked = false) {
  apiClient->printf("HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\n", status, statusText(status));
  apiClient->print(F("Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n"));
  if (chunked) apiClient->print(F("Transfer-Encoding: chunked\r\n"));
  else apiClient->printf("Content-Length: %u\r\n", static_cast<unsigned int>(length));
  if (status == 401) apiClient->print(F("WWW-Authenticate: Bearer realm=\"MPUW1801\"\r\n"));
  if (status == 429) apiClient->print(F("Retry-After: 1\r\n"));
  if (status == 503) apiClient->print(F("Retry-After: 5\r\n"));
  apiClient->print(extra);
  apiClient->print(F("\r\n"));
}

void jsonResponse(int status, const JsonDocument& document, const String& extra = "") {
  if (document.overflowed()) {
    const char* fallback = "{\"error\":{\"code\":\"out_of_memory\",\"message\":\"Response allocation failed.\"}}";
    responseHeaders(500, strlen(fallback)); apiClient->print(fallback); return;
  }
  String body;
  const size_t size = measureJson(document);
  if (!body.reserve(size + 1)) {
    const char* fallback = "{\"error\":{\"code\":\"out_of_memory\",\"message\":\"Response allocation failed.\"}}";
    responseHeaders(500, strlen(fallback)); apiClient->print(fallback); return;
  }
  serializeJson(document, body);
  responseHeaders(status, body.length(), extra);
  apiClient->print(body);
}

void errorResponse(int status, const String& code, const String& message, const String& extra = "") {
  DynamicJsonDocument output(768);
  output["error"]["code"] = code; output["error"]["message"] = message;
  jsonResponse(status, output, extra);
}

void serviceResponse(int status, const String& error) {
  errorResponse(status, status == 409 ? "conflict" : status == 404 ? "not_found" :
    status == 500 ? "storage_failed" : status == 503 ? "not_ready" :
    status == 429 ? "rate_limited" : status == 403 ? "forbidden" : "invalid_request", error);
}

void pump() { serviceControlTasks(); updateApiKeys(); yield(); }

bool readLine(WiFiClient& client, String& line, uint32_t startedAt) {
  line = "";
  while (millis() - startedAt < 5000UL && client.connected()) {
    if (!client.available()) { pump(); continue; }
    const char c = client.read();
    if (c == '\n') {
      if (!line.endsWith("\r")) { errorResponse(400, F("invalid_headers"), F("Headers must use CRLF line endings.")); return false; }
      line.remove(line.length() - 1); return true;
    }
    if (!c) { errorResponse(400, F("invalid_headers"), F("Invalid header byte.")); return false; }
    if (line.length() >= 512) { errorResponse(431, F("headers_too_large"), F("A header line exceeds 512 bytes.")); return false; }
    line += c;
  }
  errorResponse(408, F("request_timeout"), F("Request headers timed out.")); return false;
}

// Handle API requests before ESP8266WebServer buffers their bodies. Both headers
// and JSON have fixed limits; unauthenticated bodies are never buffered.
bool readRequest(WiFiClient& client, ApiRequest& request,uint32_t startedAt) {
  unsigned int headerBytes = 0;
  bool hasLength = false, hasAuthorization = false, hasType = false, hasMatch = false;
  while (true) {
    String line;
    if (!readLine(client, line, startedAt)) return false;
    headerBytes += line.length() + 2;
    if (headerBytes > 2048) { errorResponse(431, F("headers_too_large"), F("Headers exceed 2048 bytes.")); return false; }
    if (!line.length()) break;
    const int colon = line.indexOf(':');
    if (colon <= 0) { errorResponse(400, F("invalid_headers"), F("Malformed header.")); return false; }
    String name = line.substring(0, colon), value = line.substring(colon + 1);
    name.toLowerCase(); value.trim();
    for (unsigned int i = 0; i < name.length(); ++i) {
      const char c = name[i];
      if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) {
        errorResponse(400, F("invalid_headers"), F("Invalid header name.")); return false;
      }
    }
    bool duplicate = false;
    if (name == "content-length") {
      duplicate = hasLength; hasLength = true;
      uint32_t length;
      if (!parseApiUnsigned(value.c_str(), UINT32_MAX, length)) { errorResponse(400, F("invalid_headers"), F("Invalid Content-Length.")); return false; }
      if (length > MAX_API_BODY) { errorResponse(413, F("body_too_large"), F("JSON bodies are limited to 4096 bytes.")); return false; }
      request.contentLength = length;
    } else if (name == "authorization") { duplicate = hasAuthorization; hasAuthorization = true; request.authorization = value; }
    else if (name == "content-type") { duplicate = hasType; hasType = true; request.contentType = value; }
    else if (name == "if-match") { duplicate = hasMatch; hasMatch = true; request.ifMatch = value; }
    else if (name == "transfer-encoding" || name == "expect") {
      errorResponse(400, F("unsupported_framing"), F("Use Content-Length without Transfer-Encoding or Expect.")); return false;
    }
    if (duplicate) { errorResponse(400, F("duplicate_header"), F("Duplicate authentication, framing or precondition header.")); return false; }
  }
  const int authentication = authenticateApiKey(request.authorization);
  if (authentication != 200) {
    errorResponse(authentication, authentication == 503 ? "clock_unavailable" : "unauthorized",
      authentication == 503 ? "This expiring key requires NTP time. Wait for synchronization." : "A valid API bearer key is required.");
    return false;
  }
  const bool writing = request.method == "POST" || request.method == "PUT" || request.method == "PATCH";
  if (writing && !hasLength) { errorResponse(411, F("length_required"), F("Send Content-Length with the JSON body.")); return false; }
  if (writing) {
    String type = request.contentType;
    const int separator = type.indexOf(';'); if (separator >= 0) type = type.substring(0, separator);
    type.trim(); type.toLowerCase();
    if (type != "application/json") { errorResponse(415, F("unsupported_media_type"), F("Use Content-Type: application/json.")); return false; }
  } else if (request.contentLength) { errorResponse(400, F("unexpected_body"), F("This method does not accept a body.")); return false; }
  if (!request.body.reserve(request.contentLength + 1)) { errorResponse(503, F("out_of_memory"), F("Request allocation failed.")); return false; }
  while (request.body.length() < request.contentLength && millis() - startedAt < 10000UL && client.connected()) {
    unsigned int available = client.available();
    while (available-- && request.body.length() < request.contentLength) request.body += static_cast<char>(client.read());
    pump();
  }
  if (request.body.length() != request.contentLength) { errorResponse(408, F("request_timeout"), F("Request body timed out.")); return false; }
  return true;
}

bool allowedFields(JsonObjectConst object, std::initializer_list<const char*> allowed) {
  for (JsonPairConst field : object) {
    if (strlen(field.key().c_str()) != field.key().size()) {
      errorResponse(400, F("invalid_request"), F("Field names cannot contain NUL characters.")); return false;
    }
    bool known = false;
    for (const char* name : allowed) if (strcmp(field.key().c_str(), name) == 0) known = true;
    if (!known) { errorResponse(400, F("unknown_field"), String(F("Unknown field: ")) + field.key().c_str()); return false; }
  }
  return true;
}

bool stringField(JsonVariantConst field, String& value) {
  if (!field.is<const char*>()) return false;
  const JsonString text = field.as<JsonString>();
  value = text.c_str();
  return value.length() == text.size(); // Reject embedded NULs, including escaped ones.
}

bool uintField(JsonVariantConst field, uint32_t maximum, uint32_t& value) {
  if (!field.is<uint32_t>()) return false;
  value = field.as<uint32_t>(); return value <= maximum;
}

void relayJson(JsonObject output) {
  updateTimer();
  output["on"] = powerState; output["timerActive"] = power.active();
  output["secondsRemaining"] = secondsRemaining();
}

void timeJson(JsonObject output) {
  const ScheduleSettings& settings = getScheduleSettings();
  output["ntpServer"] = settings.ntpServer; output["syncHours"] = settings.syncHours;
  output["timeZone"] = settings.timeZone; output["synced"] = scheduleClockSynced();
  if (scheduleClockSynced()) {
    const time_t now = time(nullptr); struct tm local; localtime_r(&now, &local);
    char formatted[80]; strftime(formatted, sizeof(formatted), "%Y-%m-%dT%H:%M:%S%z", &local);
    output["localTime"] = String(formatted); output["unixTime"] = static_cast<int64_t>(now);
  } else { output["localTime"] = nullptr; output["unixTime"] = nullptr; }
}

void configJson(JsonObject output) {
  output["displayName"] = store.config.displayName; output["mdnsName"] = store.config.hostname;
  output["startupDelaySeconds"] = store.config.startupDelaySeconds;
}

void wifiJson(JsonObject output) {
  output["ssid"] = store.config.ssid; output["connected"] = WiFi.status() == WL_CONNECTED;
  output["ip"] = WiFi.localIP().toString(); output["operationId"] = network.operationId;
  output["operationStatus"] = !strcmp(network.result,"saved_reboot_pending")?"saved":network.result; output["message"] = network.result;
  output["pending"] = network.busy(); output["saveFailed"] = !strcmp(network.result,"save_failed");
}

String scheduleEtag() { return String('"') + String(scheduleChecksum(getScheduleSettings()), HEX) + '"'; }

bool schedulePrecondition(const ApiRequest& request) {
  if (!request.ifMatch.length()) { errorResponse(428, F("precondition_required"), F("Read /schedules and send its ETag in If-Match.")); return false; }
  if (request.ifMatch != scheduleEtag()) { errorResponse(412, F("precondition_failed"), F("Schedules changed. Read them again before writing.")); return false; }
  return true;
}

void scheduleJson(JsonObject output, unsigned int id, const RebootSchedule& entry) {
  output["id"] = id; output["hour"] = entry.hour; output["minute"] = entry.minute;
  output["delaySeconds"] = entry.delaySeconds;
  JsonArray days = output.createNestedArray("days");
  for (unsigned int i = 0; i < 7; ++i) if (entry.weekdays & (1U << i)) days.add(i);
}

void schedulesResponse(int status = 200) {
  // Stream individual rows so a full replacement request and its response do
  // not require two large JSON documents in the ESP-01S heap at the same time.
  responseHeaders(status, 0, String(F("ETag: ")) + scheduleEtag() + F("\r\n"), true);
  auto sendPart = [](const String& body) {
    apiClient->printf("%x\r\n", static_cast<unsigned int>(body.length()));
    apiClient->print(body); apiClient->print(F("\r\n"));
  };
  sendPart("{\"schedules\":[");
  const ScheduleSettings& settings = getScheduleSettings();
  for (unsigned int i = 0; i < settings.count; ++i) {
    DynamicJsonDocument row(512);
    scheduleJson(row.to<JsonObject>(), i, settings.entries[i]);
    String part = i ? "," : "";
    serializeJson(row, part); sendPart(part); pump();
  }
  sendPart("]}"); apiClient->print(F("0\r\n\r\n"));
}

bool parseSchedule(JsonVariantConst value, RebootSchedule& entry) {
  if (!value.is<JsonObjectConst>()) { errorResponse(400, F("invalid_schedule"), F("A schedule must be an object.")); return false; }
  const JsonObjectConst object = value.as<JsonObjectConst>();
  if (!allowedFields(object, {"hour", "minute", "delaySeconds", "days"})) return false;
  uint32_t hour, minute, delay;
  if (!uintField(object["hour"], 23, hour) || !uintField(object["minute"], 55, minute) ||
      !uintField(object["delaySeconds"], 60, delay) || !object["days"].is<JsonArrayConst>()) {
    errorResponse(400, F("invalid_schedule"), F("Provide integer hour, minute, delaySeconds and a days array.")); return false;
  }
  const JsonArrayConst days = object["days"].as<JsonArrayConst>();
  if (days.size() > 7) { errorResponse(400, F("invalid_days"), F("Use at most seven distinct day numbers, Sunday=0 through Saturday=6.")); return false; }
  uint8_t mask = 0;
  for (JsonVariantConst day : days) {
    uint32_t number;
    if (!uintField(day, 6, number) || (mask & (1U << number))) { errorResponse(400, F("invalid_days"), F("Use distinct day numbers, Sunday=0 through Saturday=6.")); return false; }
    mask |= 1U << number;
  }
  entry = {static_cast<uint8_t>(hour), static_cast<uint8_t>(minute), static_cast<uint8_t>(delay), mask};
  if (!validRebootSchedule(entry)) { errorResponse(400, F("invalid_schedule"), F("Minutes must use five-minute steps; delays are 5, 10, 15, 30 or 60 seconds.")); return false; }
  return true;
}

void chunk(const String& body) {
  apiClient->printf("%x\r\n", static_cast<unsigned int>(body.length()));
  apiClient->print(body); apiClient->print(F("\r\n"));
}

void dispatch(const ApiRequest& request, JsonObjectConst input) {
  const String& path = request.path; const String& method = request.method;
  String error;
  if (method!="GET" && (otaBusy || rebootPending)) { errorResponse(409,F("conflict"),F("Update or reboot in progress.")); return; }
  if (path == "/api/v1" || path == "/api/v1/") {
    if (method != "GET") { errorResponse(405, F("method_not_allowed"), F("Use GET."), "Allow: GET\r\n"); return; }
    DynamicJsonDocument output(768);
    output["version"] = 1; output["maxKeys"] = MAX_API_KEYS; output["maxSchedules"] = MAX_REBOOT_SCHEDULES;
    output["maxRequestBytes"] = MAX_API_BODY; output["authentication"] = "Bearer";
    output["resources"] = "/status, /config, /password, /wifi, /time, /timezones, /schedules, /relay, /timer, /keys";
    jsonResponse(200, output); return;
  }
  if (path == "/api/v1/status") {
    if (method != "GET") { errorResponse(405, F("method_not_allowed"), F("Use GET."), "Allow: GET\r\n"); return; }
    DynamicJsonDocument output(2048);
    relayJson(output.createNestedObject("relay")); timeJson(output.createNestedObject("time"));
    wifiJson(output.createNestedObject("wifi")); output["uptimeSeconds"] = millis() / 1000UL;
    jsonResponse(200, output); return;
  }
  if (path == "/api/v1/config") {
    if (method != "GET" && method != "PATCH") { errorResponse(405, F("method_not_allowed"), F("Use GET or PATCH."), "Allow: GET, PATCH\r\n"); return; }
    if (method == "PATCH") {
      if(network.busy()) { errorResponse(409,F("conflict"),F("Wi-Fi configuration is pending.")); return; }
      if (!input.size() || !allowedFields(input, {"displayName", "mdnsName", "startupDelaySeconds"})) {
        if (!input.size()) errorResponse(400, F("invalid_request"), F("Provide at least one setting."));
        return;
      }
      String name = store.config.displayName, host = store.config.hostname; uint32_t delay = store.config.startupDelaySeconds;
      if ((input.containsKey("displayName") && !stringField(input["displayName"], name)) ||
          (input.containsKey("mdnsName") && !stringField(input["mdnsName"], host)) ||
          (input.containsKey("startupDelaySeconds") && !uintField(input["startupDelaySeconds"], MAX_API_TIMER_SECONDS, delay))) {
        errorResponse(400, F("invalid_request"), F("Use string names and an integer startupDelaySeconds.")); return;
      }
      name.trim(); host.trim(); host.toLowerCase();
      if (!validDisplayName(name) || !validMdnsName(host) || !delay) { errorResponse(400, F("invalid_request"), F("Invalid displayName, mdnsName or startupDelaySeconds.")); return; }
      if (!saveDeviceConfiguration(name, host, delay)) { serviceResponse(500, "Could not save settings to flash."); return; }
    }
    DynamicJsonDocument output(512); configJson(output.to<JsonObject>()); jsonResponse(200, output); return;
  }
  if (path == "/api/v1/password") {
    if (method != "PUT") { errorResponse(405, F("method_not_allowed"), F("Use PUT."), "Allow: PUT\r\n"); return; }
    if (!allowedFields(input, {"currentPassword", "newPassword"})) return;
    String current, replacement;
    if (!stringField(input["currentPassword"], current) || !stringField(input["newPassword"], replacement)) { errorResponse(400, F("invalid_request"), F("Provide currentPassword and newPassword strings.")); return; }
    const int status = changeAdminPasswordService(current, replacement, error);
    if (status != 200) { serviceResponse(status, error); return; }
    DynamicJsonDocument output(256); output["updated"] = true; jsonResponse(200, output); return;
  }
  if (path == "/api/v1/wifi") {
    if (method != "GET" && method != "PUT") { errorResponse(405, F("method_not_allowed"), F("Use GET or PUT."), "Allow: GET, PUT\r\n"); return; }
    int status = 200;
    if (method == "PUT") {
      if (!allowedFields(input, {"ssid", "password"})) return;
      String ssid, password;
      if (!stringField(input["ssid"], ssid) || !stringField(input["password"], password)) { errorResponse(400, F("invalid_request"), F("Provide ssid and password strings. Use an empty password for an open network.")); return; }
      status = queueWifiConfiguration(ssid, password, error);
      if (status != 202) { serviceResponse(status, error); return; }
    }
    DynamicJsonDocument output(1024); wifiJson(output.to<JsonObject>()); jsonResponse(status, output); return;
  }
  if (path == "/api/v1/time") {
    if (method != "GET" && method != "PATCH") { errorResponse(405, F("method_not_allowed"), F("Use GET or PATCH."), "Allow: GET, PATCH\r\n"); return; }
    if (method == "PATCH") {
      if (!input.size() || !allowedFields(input, {"ntpServer", "syncHours", "timeZone"})) {
        if (!input.size()) errorResponse(400, F("invalid_request"), F("Provide at least one time setting."));
        return;
      }
      const ScheduleSettings& settings = getScheduleSettings();
      String host = settings.ntpServer, zone = settings.timeZone; uint32_t hours = settings.syncHours;
      if ((input.containsKey("ntpServer") && !stringField(input["ntpServer"], host)) ||
          (input.containsKey("timeZone") && !stringField(input["timeZone"], zone)) ||
          (input.containsKey("syncHours") && !uintField(input["syncHours"], 6, hours))) {
        errorResponse(400, F("invalid_request"), F("Use string ntpServer/timeZone and an integer syncHours from 1 to 6.")); return;
      }
      host.trim(); const int status = setScheduleTimeSettings(host, hours, zone, error);
      if (status != 200) { serviceResponse(status, error); return; }
    }
    DynamicJsonDocument output(1024); timeJson(output.to<JsonObject>()); jsonResponse(200, output); return;
  }
  if (path == "/api/v1/timezones") {
    if (method != "GET") { errorResponse(405, F("method_not_allowed"), F("Use GET."), "Allow: GET\r\n"); return; }
    responseHeaders(200, 0, "", true); chunk("{\"timeZones\":[");
    bool first = true; String buffer;
    forEachTimeZone([&](const String& zone) {
      if (!first) buffer += ',';
      first = false;
      buffer += '"'; buffer += zone; buffer += '"'; // Database names contain no JSON metacharacters.
      if (buffer.length() >= 768) { chunk(buffer); buffer = ""; }
    });
    buffer += "]}"; chunk(buffer); apiClient->print(F("0\r\n\r\n")); return;
  }
  if (path == "/api/v1/schedules" || path.startsWith("/api/v1/schedules/")) {
    const bool collection = path == "/api/v1/schedules";
    uint32_t id = 0;
    if (!collection && (!parseApiUnsigned(path.substring(18).c_str(), MAX_REBOOT_SCHEDULES - 1, id) || id >= getScheduleSettings().count)) {
      errorResponse(404, F("not_found"), F("Schedule not found.")); return;
    }
    const bool allowed = method == "GET" || method == "PUT" || (collection ? method == "POST" : method == "DELETE");
    if (!allowed) { errorResponse(405, F("method_not_allowed"), F("Unsupported schedule method."), collection ? "Allow: GET, POST, PUT\r\n" : "Allow: GET, PUT, DELETE\r\n"); return; }
    if (method == "GET") {
      if (collection) schedulesResponse();
      else { DynamicJsonDocument output(512); scheduleJson(output.to<JsonObject>(), id, getScheduleSettings().entries[id]); jsonResponse(200, output, String(F("ETag: ")) + scheduleEtag() + F("\r\n")); }
      return;
    }
    if (!schedulePrecondition(request)) return;
    int status;
    if (method == "DELETE") status = removeRebootSchedule(id, error);
    else if (collection && method == "PUT") {
      if (!allowedFields(input, {"schedules"})) return;
      if (!input["schedules"].is<JsonArrayConst>() || input["schedules"].size() > MAX_REBOOT_SCHEDULES) { errorResponse(400, F("invalid_request"), F("Provide a schedules array of at most 32 entries.")); return; }
      RebootSchedule entries[MAX_REBOOT_SCHEDULES] = {}; unsigned int count = 0;
      for (JsonVariantConst entry : input["schedules"].as<JsonArrayConst>()) if (!parseSchedule(entry, entries[count++])) return;
      status = replaceRebootSchedules(entries, count, error);
    } else {
      RebootSchedule entry;
      if (!parseSchedule(input, entry)) return;
      status = putRebootSchedule(collection ? getScheduleSettings().count : id, entry, error);
    }
    if (status >= 400) { serviceResponse(status, error); return; }
    schedulesResponse(status); return;
  }
  if (path == "/api/v1/relay" || path == "/api/v1/timer") {
    const bool relay = path.endsWith("/relay");
    if ((relay && method != "GET" && method != "PUT") || (!relay && method != "POST" && method != "DELETE")) {
      errorResponse(405, F("method_not_allowed"), F("Unsupported control method."), relay ? "Allow: GET, PUT\r\n" : "Allow: POST, DELETE\r\n"); return;
    }
    if (relay && method == "PUT") {
      if (!allowedFields(input, {"on"})) return;
      if (!input["on"].is<bool>()) { errorResponse(400, F("invalid_request"), F("Provide on as a JSON boolean.")); return; }
      setPower(input["on"].as<bool>());
    } else if (!relay && method == "POST") {
      if (!allowedFields(input, {"seconds"})) return;
      uint32_t seconds;
      if (!uintField(input["seconds"], MAX_API_TIMER_SECONDS, seconds) || !seconds) { errorResponse(400, F("invalid_request"), F("seconds must be an integer from 1 to 4294967.")); return; }
      power.restartTimer(seconds,millis(),otaBusy||rebootPending);
    } else if (!relay && method == "DELETE") setPower(powerState);
    DynamicJsonDocument output(256); relayJson(output.to<JsonObject>()); jsonResponse(200, output); return;
  }
  if (path == "/api/v1/keys" || path.startsWith("/api/v1/keys/")) {
    const bool collection = path == "/api/v1/keys";
    if ((collection && method != "GET" && method != "POST") || (!collection && method != "DELETE")) {
      errorResponse(405, F("method_not_allowed"), F("Unsupported key method."), collection ? "Allow: GET, POST\r\n" : "Allow: DELETE\r\n"); return;
    }
    String token, id;
    int status = 200;
    if (!collection) {
      status = revokeApiKey(path.substring(13), error);
      if (status != 200) { serviceResponse(status, error); return; }
    } else if (method == "POST") {
      if (!allowedFields(input, {"label", "expiration"})) return;
      String label, mode, date; uint32_t days = 0; ApiKeyExpiration expiration;
      if (!stringField(input["label"], label) || !input["expiration"].is<JsonObjectConst>()) { errorResponse(400, F("invalid_request"), F("Provide a label and expiration object.")); return; }
      const JsonObjectConst choice = input["expiration"].as<JsonObjectConst>();
      if (!stringField(choice["mode"], mode)) { errorResponse(400, F("invalid_expiration"), F("expiration.mode must be none, days or date.")); return; }
      if (mode == "none") { if (!allowedFields(choice, {"mode"})) return; expiration = ApiKeyExpiration::None; }
      else if (mode == "days") {
        if (!allowedFields(choice, {"mode", "days"})) return;
        if (!uintField(choice["days"], 30, days) || !validApiKeyDays(days)) { errorResponse(400, F("invalid_expiration"), F("days must be an integer from 1 to 30.")); return; }
        expiration = ApiKeyExpiration::Days;
      } else if (mode == "date") {
        if (!allowedFields(choice, {"mode", "date"})) return;
        if (!stringField(choice["date"], date)) { errorResponse(400, F("invalid_expiration"), F("Provide expiration.date as YYYY-MM-DD.")); return; }
        expiration = ApiKeyExpiration::Date;
      } else { errorResponse(400, F("invalid_expiration"), F("expiration.mode must be none, days or date.")); return; }
      status = createApiKey(label, expiration, days, date, token, id, error);
      if (status != 201) { serviceResponse(status, error); return; }
    }
    DynamicJsonDocument output(4096); apiKeysJson(output.createNestedArray("keys"));
    if (token.length()) { output["token"] = token; output["id"] = id; }
    jsonResponse(status, output); return;
  }
  errorResponse(404, F("not_found"), F("Unknown API resource."));
}
} // namespace

// A prefix contains only request-line bytes consumed while classifying the socket.
// Reads beyond it go directly to TCP; unauthenticated bodies are never copied.
namespace {
class ApiPrefixClient : public WiFiClient {
  const uint8_t* prefix; size_t length,position=0;
public:
  ApiPrefixClient(const WiFiClient& socket,const uint8_t* data,size_t size):WiFiClient(socket),prefix(data),length(size) {}
  int available() override { return int(length-position)+WiFiClient::available(); }
  int read() override { return position<length?prefix[position++]:WiFiClient::read(); }
};
}
void registerApi() {} // Socket routing is installed by BoundedWiFiServer.
void handleApiClient(WiFiClient& socket,const uint8_t* prefix,size_t length,uint32_t acceptedAt) {
  ApiPrefixClient client(socket,prefix,length); client.setTimeout(5000); apiClient=&client;
  ApiRequest request; String first;
  bool valid=readLine(client,first,acceptedAt);
  if(valid) {
    const int separator=first.indexOf(' '),end=first.indexOf(' ',separator+1);
    if(separator<=0 || end<=separator+1 || (first.substring(end+1)!="HTTP/1.1" && first.substring(end+1)!="HTTP/1.0")) {
      errorResponse(400,F("invalid_headers"),F("Use an HTTP origin-form request line.")); valid=false;
    } else {
      request.method=first.substring(0,separator); request.path=first.substring(separator+1,end);
      const int query=request.path.indexOf('?'); if(query>=0) request.path=request.path.substring(0,query);
      valid=readRequest(client,request,acceptedAt);
    }
  }
  if(valid) {
    // Native 64-bit test slots are larger than ESP8266's 32-bit JSON slots.
    const size_t capacity=request.body.length()?std::min<size_t>(JSON_OBJECT_SIZE(1)+JSON_ARRAY_SIZE(32)+32*(JSON_OBJECT_SIZE(4)+JSON_ARRAY_SIZE(7))+512,std::max<size_t>(512,request.body.length()*4*sizeof(void*)/sizeof(uint32_t))):0;
    DynamicJsonDocument input(capacity);
    if(request.body.length()) {
      const bool envelope=apiJsonObjectEnvelope(request.body.c_str(),request.body.length()) && !apiJsonNullEscape(request.body.c_str(),request.body.length());
      const DeserializationError result=deserializeJson(input,request.body.begin(),request.body.length(),DeserializationOption::NestingLimit(5));
      if(result || !input.is<JsonObject>() || !envelope) {
        errorResponse(result==DeserializationError::NoMemory?503:400,result==DeserializationError::NoMemory?"out_of_memory":"invalid_json",F("Send one JSON object with at most five nesting levels.")); valid=false;
      }
    } else if(request.method=="POST" || request.method=="PUT" || request.method=="PATCH") {errorResponse(400,F("invalid_json"),F("A JSON object body is required."));valid=false;}
    if(valid) {
      const int auth=authenticateApiKey(request.authorization);
      if(auth!=200) errorResponse(auth,auth==503?"clock_unavailable":"unauthorized",F("The API key is no longer usable."));
      else dispatch(request,input.as<JsonObjectConst>());
    }
  }
  client.flush(1000); client.stop(); apiClient=nullptr;
}
