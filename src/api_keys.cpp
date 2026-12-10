#include "app.h"
#include "api_key_storage.h"
#include <bearssl/bearssl_hash.h>
#include <time.h>

#include "api_keys.h"
#include "schedules.h"

namespace {
String escapeApiHtml(const String& value) { return scheduleEscape(value.c_str()); }

StoredApiKeys keys = {};
uint64_t trustedMilliseconds = 0;
uint32_t lastSecurityTick = 0;
bool expirationSavePending = false;
uint32_t lastExpirationSave = 0;

bool persistKeys(StoredApiKeys& proposed) {
  if (!store.saveApiKeyStorage(proposed)) return false;
  keys = proposed; expirationSavePending = false; return true;
}
bool constantTimeEqual(const uint8_t* a,const uint8_t* b,size_t n) {
  uint8_t difference=0; for(size_t i=0;i<n;++i) difference|=a[i]^b[i]; return !difference;
}
bool validLabel(const String& label) {
  if (!label.length() || label.length() > 32) return false;
  for (unsigned int i = 0; i < label.length(); ++i) {
    if (static_cast<uint8_t>(label[i]) < 32 || label[i] == 127) return false;
  }
  return true;
}

void randomHex(char* output, size_t byteCount) {
  uint8_t bytes[32];
  ESP.random(bytes, byteCount);
  constexpr char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < byteCount; ++i) {
    output[2 * i] = hex[bytes[i] >> 4]; output[2 * i + 1] = hex[bytes[i] & 15];
  }
  output[2 * byteCount] = '\0';
}

bool hexString(const String& text, unsigned int length) {
  if (text.length() != length) return false;
  for (unsigned int i = 0; i < length; ++i) {
    if (!((text[i] >= '0' && text[i] <= '9') || (text[i] >= 'a' && text[i] <= 'f'))) return false;
  }
  return true;
}

void hashToken(const String& token, uint8_t* digest) {
  br_sha256_context context;
  br_sha256_init(&context);
  br_sha256_update(&context, token.c_str(), token.length());
  br_sha256_out(&context, digest);
}

String timestamp(uint64_t epoch, bool utc) {
  const time_t value = static_cast<time_t>(epoch);
  struct tm result;
  if (utc) gmtime_r(&value, &result); else localtime_r(&value, &result);
  char formatted[80];
  strftime(formatted, sizeof(formatted), utc ? "%Y-%m-%dT%H:%M:%SZ" : "%Y-%m-%d %H:%M:%S %Z", &result);
  return formatted;
}

const char* modeName(ApiKeyExpiration mode) {
  return mode == ApiKeyExpiration::Days ? "days" : mode == ApiKeyExpiration::Date ? "date" : "none";
}

const char* keyStatus(const StoredApiKey& key, uint64_t now) {
  if (apiKeyExpired(key.expiresAt, key.expired, now)) return "expired";
  return key.expiresAt && !now ? "clock_unavailable" : "active";
}
} // namespace

uint64_t apiSecurityTime() {
  if (!scheduler.clockSynced()) return 0;
  const uint32_t tick = millis();
  const time_t raw=time(nullptr);
  if(raw<1704067200) return 0;
  const uint64_t wall = static_cast<uint64_t>(raw) * 1000;
  if (trustedMilliseconds) trustedMilliseconds += static_cast<uint32_t>(tick - lastSecurityTick);
  if (wall > trustedMilliseconds) trustedMilliseconds = wall;
  lastSecurityTick = tick;
  return trustedMilliseconds / 1000;
}

void loadApiKeys() {
  if (store.loadApiKeyStorage(keys)<0) keys=StoredApiKeys();
  trustedMilliseconds=0; lastSecurityTick=millis(); expirationSavePending=false;
}

void updateApiKeys() {
  const uint64_t now = apiSecurityTime();
  for (StoredApiKey& key : keys.entries) {
    if (key.id[0] && !key.expired && apiKeyExpired(key.expiresAt, false, now)) {
      key.expired = 1;
      expirationSavePending = true;
      lastExpirationSave = millis() - 60000UL;
    }
  }
  if (expirationSavePending && millis() - lastExpirationSave >= 60000UL) {
    lastExpirationSave = millis();
    StoredApiKeys proposed = keys;
    persistKeys(proposed); // Keep expired flags in RAM even if flash is temporarily unavailable.
  }
}

int authenticateApiKey(const String& authorization) {
  if (!authorization.substring(0, 7).equalsIgnoreCase("Bearer ")) return 401;
  const String token = authorization.substring(7);
  if (token.length() != 68 || !token.startsWith("esp_") || !hexString(token.substring(4), 64)) return 401;
  updateApiKeys();
  uint8_t digest[32];
  hashToken(token, digest);
  const uint64_t now = apiSecurityTime();
  for (const StoredApiKey& key : keys.entries) {
    if (!key.id[0] || !constantTimeEqual(key.digest, digest, sizeof(digest))) continue;
    if (apiKeyExpired(key.expiresAt, key.expired, now)) return 401;
    return apiKeyUsable(key.expiresAt, key.expired, now) ? 200 : 503;
  }
  return 401;
}

int createApiKey(const String& label, ApiKeyExpiration mode, unsigned int days,
                 const String& date, String& token, String& id, String& error) {
  token = ""; id = "";
  if (!plug::validField(label.c_str(),label.length(),32,false) || !validLabel(label)) { error = F("Key labels must contain 1-32 bytes without control characters."); return 400; }
  unsigned int slot = MAX_API_KEYS;
  for (unsigned int i = 0; i < MAX_API_KEYS; ++i) if (!keys.entries[i].id[0]) { slot = i; break; }
  if (slot == MAX_API_KEYS) { error = F("All five key slots are in use. Revoke a key to make room."); return 409; }
  const uint64_t now = apiSecurityTime();
  uint64_t deadline = 0;
  if (mode != ApiKeyExpiration::None && !now) {
    error = F("Wait for a successful NTP sync before creating an expiring key."); return 503;
  }
  if (mode == ApiKeyExpiration::Days) {
    if (!validApiKeyDays(days)) { error = F("Expiration days must be a whole number from 1 to 30."); return 400; }
    deadline = now + static_cast<uint64_t>(days) * 86400;
  } else if (mode == ApiKeyExpiration::Date) {
    int year, month, day;
    if (date.length()!=10 || !parseApiDate(date.c_str(), year, month, day)) { error = F("Use a valid expiration date in YYYY-MM-DD format."); return 400; }
    struct tm midnight = {};
    midnight.tm_year = year - 1900; midnight.tm_mon = month - 1;
    midnight.tm_mday = day + 1; midnight.tm_isdst = -1;
    const time_t end = mktime(&midnight);
    if (end < 0 || static_cast<uint64_t>(end) <= now) { error = F("The selected expiration date has already ended."); return 400; }
    deadline = static_cast<uint64_t>(end);
  } else if (mode != ApiKeyExpiration::None) { error = F("Invalid expiration mode."); return 400; }
  StoredApiKeys proposed = keys;
  StoredApiKey& entry = proposed.entries[slot];
  entry = {};
  bool duplicate;
  do {
    randomHex(entry.id, 8); duplicate = false;
    for (const StoredApiKey& existing : keys.entries) if (String(existing.id) == entry.id) duplicate = true;
  } while (duplicate);
  label.toCharArray(entry.label, sizeof(entry.label));
  char secret[69] = "esp_";
  randomHex(secret + 4, 32);
  hashToken(secret, entry.digest);
  entry.createdAt = now; entry.expiresAt = deadline; entry.mode = mode;
  if (mode == ApiKeyExpiration::Date) {
    date.toCharArray(entry.expirationDate, sizeof(entry.expirationDate));
    strncpy(entry.expirationZone, scheduler.settings().timeZone, sizeof(entry.expirationZone) - 1);
  }
  const String newId = entry.id;
  if (!persistKeys(proposed)) { memset(secret, 0, sizeof(secret)); error = F("Could not save the key to flash."); return 500; }
  token = secret; id = newId;
  memset(secret, 0, sizeof(secret));
  return 201;
}

int revokeApiKey(const String& id, String& error) {
  for (unsigned int i = 0; i < MAX_API_KEYS; ++i) {
    if (!keys.entries[i].id[0] || id != keys.entries[i].id) continue;
    StoredApiKeys proposed = keys;
    proposed.entries[i] = {};
    if (!persistKeys(proposed)) { error = F("Could not revoke the key in flash."); return 500; }
    return 200;
  }
  error = F("API key not found."); return 404;
}

void apiKeysJson(JsonArray output) {
  updateApiKeys();
  const uint64_t now = apiSecurityTime();
  for (const StoredApiKey& key : keys.entries) {
    if (!key.id[0]) continue;
    JsonObject row = output.createNestedObject();
    row["id"] = key.id; row["label"] = key.label;
    row["expirationMode"] = modeName(key.mode);
    row["status"] = keyStatus(key, now);
    if (key.createdAt) row["createdAt"] = timestamp(key.createdAt, true); else row["createdAt"] = nullptr;
    if (key.expiresAt) row["expiresAt"] = timestamp(key.expiresAt, true); else row["expiresAt"] = nullptr;
    if (key.mode == ApiKeyExpiration::Date) { row["expiresOn"] = key.expirationDate; row["expirationTimeZone"] = key.expirationZone; }
  }
}

String apiKeysConfigHTML(const String& newToken) {
  updateApiKeys();
  String html = F("<section id=\"apiKeys\"><h3>API keys</h3><p>Generate up to five keys for programmatic access. Each key can read and change all settings. Copy a new key when it appears; it is shown only once.</p>");
  if (newToken.length()) {
    html += F("<p role=\"status\">API key created. Copy it now:</p><input aria-label=\"New API key\" type=\"text\" readonly spellcheck=\"false\" value=\"");
    html += escapeApiHtml(newToken);
    html += F("\">");
  }
  const uint64_t now = apiSecurityTime();
  unsigned int count = 0;
  for (const StoredApiKey& key : keys.entries) {
    if (!key.id[0]) continue;
    ++count;
    html += F("<article><p><strong>"); html += escapeApiHtml(key.label);
    html += F("</strong><br>Key ID: <code>"); html += key.id;
    html += F("</code><br>Status: "); html += keyStatus(key, now);
    html += F("<br>Expires: ");
    html += key.expiresAt ? escapeApiHtml(timestamp(key.expiresAt, false)) + F(" (exclusive)") : String(F("No expiration"));
    html += F("</p><form action=\"/configure/api-keys/revoke\" method=\"post\">");
    html += scheduleCsrfInput();
    html += F("<input type=\"hidden\" name=\"id\" value=\""); html += key.id;
    html += F("\"><button type=\"submit\">Revoke</button></form></article>");
  }
  if (count < MAX_API_KEYS) {
    html += F("<form action=\"/configure/api-keys\" method=\"post\">"); html += scheduleCsrfInput();
    html += F(R"HTML(<label for="api-label">Key name</label><input id="api-label" name="label" maxlength="32" required>
<label for="api-expiration">Expiration</label><select id="api-expiration" name="expirationMode" style="width:100%;padding:12px;font-size:18px">
<option value="none">No expiration</option><option value="days">Number of days</option><option value="date">Expiration date</option></select>
<div id="api-days-field" hidden><label for="api-days">Days (1-30)</label><input id="api-days" name="days" type="number" min="1" max="30" step="1" value="1" disabled></div>
<div id="api-date-field" hidden><label for="api-date">Expiration date</label><input id="api-date" name="date" type="date" disabled></div>
<p class="help">Days are 24-hour periods from creation. A date remains valid through 23:59 and expires at 00:00 the following day in the saved time zone. Expiring keys require NTP time after every controller restart. No-expiration keys work offline.</p>
<button type="submit">Generate API key</button></form>
<script>
document.getElementById('api-expiration').addEventListener('change',function(){
  for(const mode of ['days','date']){
    const selected=this.value===mode;
    document.getElementById('api-'+mode+'-field').hidden=!selected;
    const input=document.getElementById('api-'+mode);input.disabled=!selected;input.required=selected;
  }
});
</script>)HTML");
  } else html += F("<p>All five slots are in use. Revoke a key to generate another.</p>");
  html += F("<p class=\"help\">Send keys in the Authorization: Bearer header to /api/v1 endpoints. Revoking a key takes effect immediately.</p></section>");
  return html;
}

String apiKeyPage(const String& message,const String& token) {
  String html=F("<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'><title>API keys</title></head><body><h1>API keys</h1><p><a href='/configure'>Back to configuration</a></p><p>");
  html+=escapeApiHtml(message.c_str()); html+=F("</p>"); html+=apiKeysConfigHTML(token); html+=F("</body></html>"); return html;
}
void registerApiKeyRoutes() {
  server.on("/configure/api-keys",HTTP_GET,[](){if(authorizeScheduleRoute(false)) server.send(200,"text/html; charset=utf-8",apiKeyPage("",""));});
  server.on("/configure/api-keys",HTTP_POST,handleCreateApiKey);
  server.on("/configure/api-keys/revoke",HTTP_POST,handleRevokeApiKey);
}
void handleCreateApiKey() {
  if(!authorizeScheduleRoute(true)) return;
  const String mode = server.arg("expirationMode");
  ApiKeyExpiration expiration;
  unsigned int days = 0;
  String error, token, id;
  int status = 400;
  bool valid = true;
  if (mode == "none") expiration = ApiKeyExpiration::None;
  else if (mode == "date") expiration = ApiKeyExpiration::Date;
  else if (mode == "days") {
    expiration = ApiKeyExpiration::Days;
    const String input = server.arg("days");
    valid = input.length() > 0 && input.length() <= 2;
    for (unsigned int i = 0; valid && i < input.length(); ++i) {
      if (input[i] < '0' || input[i] > '9') valid = false;
      else days = days * 10 + input[i] - '0';
    }
    valid = valid && validApiKeyDays(days);
  } else valid = false;
  if (valid) status = createApiKey(server.arg("label"), expiration, days, server.arg("date"), token, id, error);
  else error = F("Select an expiration mode and, for days, a whole number from 1 to 30.");
  server.send(status, "text/html; charset=utf-8", apiKeyPage(error, token));
}

void handleRevokeApiKey() {
  if(!authorizeScheduleRoute(true)) return;
  String error;
  const int status = revokeApiKey(server.arg("id"), error);
  if (status == 200) { server.sendHeader("Location","/configure/api-keys"); server.send(303,"text/plain",""); }
  else server.send(status, "text/html; charset=utf-8", apiKeyPage(error, ""));
}
