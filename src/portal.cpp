#include "app.h"
#include "diagnostics.h"
#include "portal_policy.h"
#include "config_auth.h"
#include "device_services.h"
#include <MD5Builder.h>

namespace {
constexpr const char* REALM = "MPUW1801";
char csrf[33] = {};
plug::PortalSessions sessions;
plug::PortalSessions configSessions;
uint8_t configSalt[16]={},configHash[32]={};
int configAuthState=-1;
char serialLine[112] = {};
size_t serialLength = 0;
bool serialOverflow = false, maintenance = false;
uint32_t maintenanceAt = 0;
String htmlEscape(const char* value) {
    String out;
    for (;*value;++value) {
        switch (*value) { case '&':out+=F("&amp;");break; case '<':out+=F("&lt;");break;
            case '>':out+=F("&gt;");break; case '"':out+=F("&quot;");break; case '\'':out+=F("&#39;");break; default:out+=*value; }
    }
    return out;
}
void privateHeaders() {
    server.keepAlive(false); // Every request must pass the intake guard, including subsequent requests.
    server.client().setTimeout(5000);
    server.sendHeader("Cache-Control","no-store"); server.sendHeader("X-Content-Type-Options","nosniff"); server.sendHeader("X-Frame-Options","DENY");
}
void reply(int code, const char* message) { privateHeaders(); server.send(code,"text/plain",message); }
bool onAP() { return network.apActive && server.client().localIP()==WiFi.softAPIP(); }
void redirect(const char* location) {
    privateHeaders(); server.sendHeader("Location",location); server.send(303,"text/plain","");
}
bool requireAP() {
    privateHeaders();
    if(!onAP()) { reply(403,"Use the active protected setup AP."); return false; }
    if(!store.identityValid) { reply(503,"Recovery identity unavailable; local serial recovery required."); return false; }
    return true;
}
bool canonicalHost() { return server.hostHeader()=="192.168.4.1" || server.hostHeader()=="192.168.4.1:80"; }
plug::PortalSession* currentSession() {
    char token[33];
    if(!plug::sessionCookie(server.header("Cookie").c_str(),token)) return nullptr;
    return sessions.find(token,onAP(),network.apActive,network.apGeneration,millis());
}
plug::PortalSession* configSession();
const char* requestToken() { const auto* admin=configSession(); if(admin) return admin->csrf; const auto* session=currentSession(); return session?session->csrf:csrf; }
void randomToken(char (&token)[33]) {
    uint8_t bytes[16]; ESP.random(bytes,sizeof(bytes));
    for(unsigned i=0;i<sizeof(bytes);++i) snprintf(token+2*i,3,"%02x",bytes[i]);
}
void clearCookie() { server.sendHeader("Set-Cookie","mpuw_session=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict"); }
bool authorized(bool mutation=false, bool apOnly=false) {
    privateHeaders();
    if(apOnly && !requireAP()) return false;
    if (!store.identityValid) { reply(503,"Recovery identity unavailable; local serial recovery required."); return false; }
    const auto* session=currentSession();
    if(apOnly && (!canonicalHost() || !session)) {
        if(server.method()==HTTP_GET) redirect("http://192.168.4.1/login");
        else reply(403,"Sign in through http://192.168.4.1/login before submitting changes.");
        return false;
    }
    if(!session) {
        // Scripted management keeps Digest support. Browser setup routes never issue a challenge.
        MD5Builder md5; md5.begin(); md5.add(String("admin:")+REALM+":"+store.recoveryKey); md5.calculate();
        if(!server.authenticateDigest("admin",md5.toString())) {
            server.requestAuthentication(DIGEST_AUTH,REALM,"Authentication required."); return false;
        }
    }
    const char* token=requestToken();
    if (mutation && server.arg("csrf")!=token && server.header("X-CSRF-Token")!=token) { reply(403,"Invalid CSRF token."); return false; }
    if (mutation && (otaBusy || rebootPending)) { reply(409,"Update or reboot in progress."); return false; }
    return true;
}
String hiddenToken(const char* token=nullptr) { return String(F("<input type='hidden' name='csrf' value='"))+(token?token:requestToken())+"'>"; }
plug::PortalSession* configSession() {
    char token[33]; if(!plug::sessionCookie(server.header("Cookie").c_str(),token,"mpuw_config")) return nullptr;
    return configSessions.find(token,true,true,0,millis());
}
bool configurationAuthorized() {
    if(!configSession()) {
        if(server.method()==HTTP_GET) redirect("/configure/login");
        else reply(403,"Sign in to configuration first.");
        return false;
    }
    return true;
}
bool validAdminPassword(const String& value) {
    return plug::validField(value.c_str(),value.length(),128,false) && value.length()>=8 && plug::printable(value.c_str());
}
String adminPasswordForm() {
    String form=F("<h2>Change admin password</h2><p>Username: <strong>admin</strong> (fixed). Use 8-128 printable ASCII characters. All configuration sessions will be signed out after saving.</p><form method='post' action='/configure/password'>");
    form+=hiddenToken();
    form+=F("<label>Current admin password</label><input name='current_password' type='password' minlength='8' maxlength='128' autocomplete='current-password' required><label>New admin password</label><input name='new_password' type='password' minlength='8' maxlength='128' autocomplete='new-password' required><label>Confirm new admin password</label><input name='confirm_password' type='password' minlength='8' maxlength='128' autocomplete='new-password' required><button>Change admin password</button></form>");
    return form;
}
int rotateAdminPassword(const String& current,const String& replacement,String& error) {
    uint8_t salt[16],hash[32]; deriveConfigPassword(current.c_str(),configSalt,hash);
    uint8_t difference=0; for(unsigned i=0;i<32;++i) difference|=hash[i]^configHash[i];
    if(difference) { error="Incorrect current admin password."; return 403; }
    if(replacement==current) { error="Choose a different admin password."; return 400; }
    ESP.random(salt,16); deriveConfigPassword(replacement.c_str(),salt,hash);
    if(!store.saveWebAuth(salt,hash,true)) { error="Password was not saved. Your current password and session remain valid."; return 503; }
    memcpy(configSalt,salt,16); memcpy(configHash,hash,32); configSessions.clear(); sessions.clear();
    diagnostic("[config-auth] Admin password changed; browser sessions invalidated."); return 200;
}
void changeAdminPassword() {
    privateHeaders();
    if(!configurationAuthorized()) return;
    if(server.arg("csrf")!=requestToken()) { reply(403,"Invalid CSRF token."); return; }
    if(configAuthState!=1) { reply(503,"Configuration authentication storage is unavailable."); return; }
    if(otaBusy || rebootPending || network.busy()) { reply(409,"Device operation in progress."); return; }
    if(!configSessions.attempt(millis())) { reply(429,"Wait one second before retrying."); return; }
    const String current=server.arg("current_password"),replacement=server.arg("new_password"),confirmation=server.arg("confirm_password");
    if(!validAdminPassword(current) || !validAdminPassword(replacement) || !validAdminPassword(confirmation)) {
        reply(400,"Use passwords of 8-128 printable ASCII characters."); return;
    }
    if(replacement!=confirmation) { reply(400,"New passwords do not match."); return; }
    String error; const int status=rotateAdminPassword(current,replacement,error);
    if(status!=200) { reply(status,error.c_str()); return; }
    server.sendHeader("Set-Cookie","mpuw_config=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
    diagnostic("[config-auth] Admin password changed; browser sessions invalidated.");
    server.send(200,"text/html",F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'></head><body><p>Admin password changed successfully. All configuration sessions have been signed out.</p><a href='/configure/login'>Sign in with your new password</a></body></html>"));
}
String powerDelayForm() {
    String form=F("<p><a href='/schedules'>Schedules and time settings</a> | <a href='/configure/api-keys'>API keys</a></p><h2>Startup power-on delay</h2><form method='post' action='/configure/power-delay'>"); form+=hiddenToken();
    form+=F("<label>Power-on delay (seconds)</label><input name='startup_delay_seconds' type='number' min='1' max='4294967' step='1' required value='");
    form+=power.settings().delaySeconds;
    form+=F("'><p>After boot, turn ON after this delay only if the last saved user power state was ON. A saved OFF state stays OFF. Manual controls cancel the countdown. Changes apply at the next boot; an active countdown keeps its original duration.</p><button>Save power-on delay</button></form>");
    return form;
}
void savePowerDelay() {
    privateHeaders();
    if(!configurationAuthorized()) return;
    if(server.arg("csrf")!=requestToken()) { reply(403,"Invalid CSRF token."); return; }
    if(otaBusy || rebootPending || network.busy()) { reply(409,"Device operation in progress."); return; }
    const String value=server.arg("startup_delay_seconds"); uint32_t seconds;
    if(!plug::parsePowerDelay(value.c_str(),value.length(),seconds)) { reply(400,"Use a whole number of seconds from 1 to 4294967."); return; }
    if(!power.saveDelay(seconds)) { reply(503,"Power-on delay was not saved; previous setting remains active."); return; }
    server.send(200,"text/html",F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'></head><body><p>Power-on delay saved for the next boot. Any active countdown keeps its original duration.</p><a href='/configure'>Back to configuration</a></body></html>"));
}
void configLogin() {
    privateHeaders();
    if(configAuthState<0) { reply(503,"Configuration authentication storage is unavailable or damaged. Use local recovery; existing credentials are preserved."); return; }
    if(configSession()) { redirect("/configure"); return; }
    if(server.method()==HTTP_POST) {
        if(server.arg("csrf")!=csrf) { reply(403,"Reload the password page and retry."); return; }
        if(otaBusy || rebootPending || network.busy()) { reply(409,"Device operation in progress."); return; }
        if(!configSessions.attempt(millis())) { reply(429,"Wait one second before retrying."); return; }
        const String password=server.arg("password");
        if(!validAdminPassword(password) ||
            (server.arg("username").length() && server.arg("username")!="admin")) { reply(400,"Use admin and a password of 8-128 printable ASCII characters."); return; }
        uint8_t salt[16],hash[32];
        if(!configAuthState) {
            if(server.arg("confirm_password")!=password) { reply(400,"Passwords do not match."); return; }
            diagnostic("[config-auth] First-use password accepted; deriving verifier (no credentials logged).");
            ESP.random(salt,16); deriveConfigPassword(password.c_str(),salt,hash);
            diagnostic("[config-auth] Verifier ready; persisting authentication record.");
            if(!store.saveWebAuth(salt,hash)) { diagnostic("[config-auth] Password persistence failed; enrollment remains incomplete."); reply(503,"Password was not saved. Reload and retry."); return; }
            memcpy(configSalt,salt,16); memcpy(configHash,hash,32); configAuthState=1;
            diagnostic("[config-auth] Authentication record saved; first-use enrollment complete.");
        } else {
            deriveConfigPassword(password.c_str(),configSalt,hash);
            uint8_t difference=0; for(unsigned i=0;i<32;++i) difference|=hash[i]^configHash[i];
            if(difference) { reply(403,"Incorrect configuration password."); return; }
        }
        char token[33],sessionCSRF[33]; randomToken(token); randomToken(sessionCSRF);
        configSessions.issue(token,sessionCSRF,0,millis());
        server.sendHeader("Set-Cookie",String("mpuw_config=")+token+"; Path=/; Max-Age=600; HttpOnly; SameSite=Strict");
        redirect("/configure"); return;
    }
    String page=F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Configuration access</title></head><body><h1>");
    page+=configAuthState?"Sign in to configuration":"Set a configuration password";
    page+=F("</h1><p>Username: <strong>admin</strong> (fixed)</p><form method='post' action='/configure/login'>"); page+=hiddenToken(csrf);
    page+=F("<p>Password <input name='password' type='password' minlength='8' maxlength='128' required></p>");
    if(!configAuthState) page+=F("<p>Confirm password <input name='confirm_password' type='password' minlength='8' maxlength='128' required></p><p>No configuration password is set yet. Set one to continue.</p>");
    page+=F("<button>Continue</button></form><p><a href='/'>Back to power control</a></p></body></html>");
    server.send(200,"text/html",page);
}
void loginPage(const char* message="",int code=200) {
    if(!requireAP()) return;
    if(!canonicalHost()) { redirect("http://192.168.4.1/login"); return; }
    if(currentSession()) { redirect("http://192.168.4.1/config"); return; }
    String page; page.reserve(1300);
    page=F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>MPUW1801 setup</title></head><body><h1>MPUW1801 setup</h1><p>No portal password is required. This setup network has no Internet access.</p>");
    page+=F("<p>"); page+=message; page+=F("</p><form method='post' action='http://192.168.4.1/login'>"); page+=hiddenToken(csrf);
    page+=F("<button>Open configuration</button></form><p>If this window cannot continue, stay connected to this Wi-Fi and open http://192.168.4.1/login in Safari or Chrome.</p></body></html>");
    server.send(code,"text/html",page);
}
void login() {
    if(!requireAP()) return;
    if(!canonicalHost() || server.arg("csrf")!=csrf) { reply(403,"Reload the login page before signing in."); return; }
    if(otaBusy || rebootPending || network.busy()) { reply(409,"An update or configuration operation is running."); return; }
    if(!sessions.attempt(millis())) { server.sendHeader("Retry-After","1"); loginPage("Please wait one second and retry.",429); return; }
    const String password=server.arg("password");
    if(password.length()) {
        loginPage("Leave the portal password blank.",403); return;
    }
    char token[33],sessionCSRF[33]; randomToken(token); randomToken(sessionCSRF);
    sessions.issue(token,sessionCSRF,network.apGeneration,millis());
    server.sendHeader("Set-Cookie",String("mpuw_session=")+token+"; Path=/; Max-Age=600; HttpOnly; SameSite=Strict");
    redirect("http://192.168.4.1/config");
}
void captiveLanding() {
    if(!onAP()) { reply(404,"Not found."); return; }
    // Never claim Internet connectivity with 204 or Apple's Success response.
    redirect("http://192.168.4.1/wifi");
}
void wifiSetup() {
    if(!configurationAuthorized()) return;
    const bool configure=server.uri()=="/configure";
    privateHeaders();
    if(!configure && !requireAP()) return;
    if(!store.identityValid) { reply(503,"Initialize configuration storage through local recovery first."); return; }
    if(!configure && !canonicalHost()) { redirect("http://192.168.4.1/wifi"); return; }
    if(server.method()==HTTP_POST) {
        if(server.arg("csrf")!=requestToken()) { reply(403,"Reload Wi-Fi setup and retry."); return; }
        if(otaBusy || rebootPending || network.busy()) { reply(409,"A configuration operation is already running."); return; }
        const String ssid=server.arg("ssid"),password=server.arg("wifiPassword");
        if(!plug::validField(ssid.c_str(),ssid.length(),32,false) || !plug::validField(password.c_str(),password.length(),64)) { reply(400,"Invalid Wi-Fi fields."); return; }
        plug::Config candidate=store.config;
        if(configure) {
            String hostname=server.arg("hostname"); hostname.toLowerCase();
            if(!plug::validField(hostname.c_str(),hostname.length(),63,false) || !plug::validHostname(hostname.c_str())) { reply(400,"Use a hostname of 1-63 letters, digits or hyphens, without .local or leading/trailing hyphens."); return; }
            hostname.toCharArray(candidate.hostname,sizeof(candidate.hostname));
            if(server.hasArg("displayName")) {
                const String name=server.arg("displayName");
                if(!plug::validField(name.c_str(),name.length(),64,false) || !plug::validDisplayName(name.c_str())) {reply(400,"Use a display name of 1-64 bytes without control characters.");return;}
                name.toCharArray(candidate.displayName,sizeof(candidate.displayName));
            }
        }
        ssid.toCharArray(candidate.ssid,sizeof(candidate.ssid)); password.toCharArray(candidate.wifiPassword,sizeof(candidate.wifiPassword));
        if(configure && !password.length() && ssid==store.config.ssid && server.arg("open_wifi")!="1")
            memcpy(candidate.wifiPassword,store.config.wifiPassword,sizeof(candidate.wifiPassword));
        if(!plug::validConfig(candidate)) { reply(400,"Use an SSID of 1-32 bytes and an empty password for open Wi-Fi, 8-63 printable characters, or 64 hex digits."); return; }
        if(configure && !strcmp(candidate.ssid,store.config.ssid) && !strcmp(candidate.wifiPassword,store.config.wifiPassword)) {
            const bool changed=strcmp(candidate.hostname,store.config.hostname);
            if(!store.save(candidate)) { reply(503,"Could not save configuration. Existing settings remain in use."); return; }
            if(changed) {
                server.send(200,"text/html",F("<html><body><p>Hostname saved. The device will reboot with power commanded OFF. Open the new hostname followed by .local, or use the device IP address.</p><a href='/'>Back to device</a></body></html>"));
                queueReboot(); return;
            }
            reply(200,"Configuration saved."); return;
        }
        if(configure && !network.startAP(plug::APReason::Manual)) { reply(503,"Could not open setup access for the network change."); return; }
        if(!network.queue(candidate)) { reply(503,"Storage unavailable; initialize it explicitly through advanced setup or serial maintenance."); return; }
    }
    String page; page.reserve(2300);
    page=F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Wi-Fi setup</title><style>body{font-family:Arial,sans-serif;max-width:440px;margin:40px auto;padding:0 16px;background:#f4f4f4}label{display:block;margin-top:20px}input,button{box-sizing:border-box;width:100%;padding:12px;font-size:18px;margin-top:8px}button{background:#1976d2;color:white;border:0;border-radius:8px}</style></head><body><h2>Wi-Fi setup</h2><p>Enter your 2.4 GHz network. Credentials are saved only after a successful connection.</p><p>");
    if(!strcmp(network.result,"queued") || !strcmp(network.result,"connecting")) page+=F("Connecting... Refresh connection status to check the result.");
    else if(!strcmp(network.result,"connection_failed")) page+=F("Connection failed. Check the network name and password. Previous saved settings are unchanged; try again.");
    else if(!strcmp(network.result,"save_failed")) page+=F("Connection succeeded but saving failed. Previous saved settings are unchanged. Enter the credentials again to retry.");
    else if(!strcmp(network.result,"saved")) page+=F("Wi-Fi settings saved successfully.");
    else page+=F("Ready to configure Wi-Fi.");
    page+=F("</p><p>If disconnected during a network change, rejoin MPUW1801-Setup and open http://192.168.4.1/wifi. Allow up to the configured connection timeout (30 seconds by default).</p>");
    if(!network.busy() && !strcmp(network.result,"saved") && WiFi.status()==WL_CONNECTED) {
        page+=F("<p>Connected and saved. Join your home Wi-Fi, then open <a href='http://"); page+=WiFi.localIP().toString();
        page+=F("/'>"); page+=WiFi.localIP().toString(); page+=F("</a>. The setup hotspot closes about 30 seconds after connecting.</p>");
    }
    page+=F("<p><a href='/'>Back to device</a></p><form method='post' action='"); page+=configure?"/configure":"/wifi"; page+=F("'>"); page+=hiddenToken();
    if(configure) {
        page+=F("<label>Display name</label><input name='displayName' maxlength='64' required value='"); page+=htmlEscape(store.config.displayName); page+=F("'>");
        page+=F("<label>Hostname</label><input name='hostname' maxlength='63' required value='"); page+=store.config.hostname;
        page+=F("'><p>Letters, digits and hyphens; omit .local. Hostname changes require a reboot with power commanded OFF.</p>");
    }
    page+=F("<label>Wi-Fi SSID</label><input name='ssid' maxlength='32' autocapitalize='none' spellcheck='false' required value='"); page+=htmlEscape(store.config.ssid);
    page+=F("'><label>Wi-Fi password</label><input name='wifiPassword' type='password' maxlength='64' autocomplete='new-password'>");
    if(configure) page+=F("<p>Leave blank to retain the saved password for the same SSID.</p><label><input name='open_wifi' type='checkbox' value='1'>Use an open network (clear Wi-Fi password)</label>");
    else page+=F("<p>Leave empty only for an open network.</p>");
    page+=F("<button>Save configuration</button></form><p><a href='"); page+=configure?"/configure":"/wifi";
    page+=F("'>Refresh connection status</a></p><p><a href='/login'>Advanced configuration (setup AP)</a></p>");
    page+=powerDelayForm(); page+=adminPasswordForm(); page+=F("</body></html>");
    privateHeaders(); server.send(server.method()==HTTP_POST?202:200,"text/html",page);
}
bool number(const String& input, uint32_t low, uint32_t high, uint32_t& out) {
    if (!input.length() || input.length()>6) return false;
    uint32_t value=0;
    for (unsigned i=0;i<input.length();++i) { if(input[i]<'0'||input[i]>'9') return false; value=value*10+input[i]-'0'; }
    if (value<low || value>high) return false;
    out=value; return true;
}
void configPage() {
    if(store.mounted && !configurationAuthorized()) return;
    if (!authorized(false,true)) return;
    String page; page.reserve(4600);
    page=F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>MPUW1801 setup</title></head><body><h1>MPUW1801 setup</h1>");
    page+=F("<p>Use 2.4 GHz Wi-Fi. Passwords are never displayed. Wi-Fi changes save without rebooting. Hostname or OTA credential changes require a reboot with power commanded OFF.</p><p><a href='/wifi'>Wi-Fi setup and connection progress</a></p>");
    if (!store.mounted) {
        page+=F("<p>Filesystem mount failed. Initialization FORMATS the configuration partition. Use only for a known first installation or deliberate recovery.</p><form method='post' action='/storage/initialize'>");
        page+=hiddenToken(); page+=F("<label>Type INITIALIZE <input name='confirm' required></label><button>Initialize storage</button></form>");
    } else {
        page+=F("<form method='post' action='/config/save'>"); page+=hiddenToken();
        page+=F("<p>SSID <input name='ssid' maxlength='32' required value='"); page+=htmlEscape(store.config.ssid); page+=F("'></p>");
        page+=F("<p>Wi-Fi password <input name='wifi_password' type='password' maxlength='64' autocomplete='new-password'></p><p><label><input type='checkbox' name='keep_wifi' value='1' checked>Keep saved password (same SSID only)</label><label><input type='checkbox' name='open_wifi' value='1'>Open network (clear password)</label></p>");
        page+=F("<p>Hostname <input name='hostname' maxlength='63' required value='"); page+=store.config.hostname; page+=F("'></p>");
        page+=F("<p>New OTA password (blank keeps current) <input name='ota_password' type='password' minlength='8' maxlength='128' autocomplete='new-password'></p><p><label><input type='checkbox' name='disable_ota' value='1'>Disable OTA</label></p>");
        page+=F("<p>Connection timeout (5-300 seconds) <input name='timeout' type='number' min='5' max='300' value='"); page+=store.config.connectTimeout; page+=F("'></p>");
        page+=F("<p><label><input name='automatic_ap' type='checkbox' value='1'"); if (store.config.automaticAP) page+=F(" checked"); page+=F(">Automatic fallback AP</label></p>");
        page+=F("<p>Setup remains available while offline or after a failed attempt, and closes about 30 seconds after a successful connection.</p><button>Test and save</button></form>");
    }
    if(store.mounted) {
        page+=F("<h2>Change recovery AP password</h2><p>Use 12-63 printable ASCII characters; 16 randomly generated letters and digits are recommended. This also changes the management login password. Wi-Fi and OTA credentials are preserved.</p><p><strong>Changing this password will disconnect your current AP session. Record the new password privately, then reconnect to the setup Wi-Fi and sign in with it.</strong></p><form method='post' action='/config/recovery-password'>");
        page+=hiddenToken();
        page+=F("<p>Current recovery password <input name='current_password' type='password' maxlength='63' autocomplete='current-password' required></p><p>New recovery password <input name='new_password' type='password' minlength='12' maxlength='63' autocomplete='new-password' required></p><p>Confirm new password <input name='confirm_password' type='password' minlength='12' maxlength='63' autocomplete='new-password' required></p><button>Save password and reconnect</button></form>");
    }
    if(store.mounted) { page+=powerDelayForm(); page+=adminPasswordForm(); }
    page+=F("<form method='post' action='/logout'>"); page+=hiddenToken(); page+=F("<button>Sign out</button></form><p>The recovery password survives configuration reset. Hold the button after boot for 5 seconds to reopen setup; hold for 15 seconds then release to reset user settings.</p></body></html>");
    server.send(200,"text/html",page);
}
void changeRecoveryPassword() {
    if(!configurationAuthorized()) return;
    if(!authorized(true,true)) return;
    if(network.busy()) { reply(409,"A configuration operation is already running."); return; }
    if(!sessions.attempt(millis())) { reply(429,"Please wait one second and retry."); return; }
    const String current=server.arg("current_password"),replacement=server.arg("new_password"),confirmation=server.arg("confirm_password");
    if(!plug::validField(current.c_str(),current.length(),63,false) || !plug::validField(replacement.c_str(),replacement.length(),63,false) || !plug::validField(confirmation.c_str(),confirmation.length(),63,false)) {
        reply(400,"Invalid password fields; reload setup and retry."); return;
    }
    const auto result=store.rotateRecoveryKey(current.c_str(),replacement.c_str(),confirmation.c_str());
    using R=ConfigStore::Rotation;
    if(result==R::Unauthorized) { reply(403,"Current recovery password is incorrect."); return; }
    if(result==R::Invalid) { reply(400,"Use 12-63 printable ASCII characters; 16 random letters and digits are recommended."); return; }
    if(result==R::Mismatch) { reply(400,"New password and confirmation do not match."); return; }
    if(result==R::Unavailable || result==R::Failed) { reply(503,"Password was not saved. Existing recovery access remains unchanged; retry or use serial recovery."); return; }
    if(result==R::Unchanged) { reply(200,"The password is unchanged; the AP session remains active."); return; }
    sessions.clear(); randomToken(csrf); clearCookie();
    privateHeaders();
    server.send(200,"text/html",F("<!doctype html><html><body><h1>Recovery password saved</h1><p>Your current AP session will disconnect in about one second. Reconnect to MPUW1801-Setup using the new password, then open http://192.168.4.1/login and sign in as admin. You may need to forget the saved setup network first.</p><p>Wi-Fi and OTA credentials were preserved. The new recovery password survives configuration resets.</p></body></html>"));
    network.scheduleRecoveryRestart();
}
void saveConfig() {
    if(!configurationAuthorized()) return;
    if (!authorized(true,true)) return;
    if (network.busy()) { reply(409,"A connection attempt is already running."); return; }
    plug::Config candidate=store.config;
    String ssid=server.arg("ssid"), password=server.arg("wifi_password"), hostname=server.arg("hostname"), otaPassword=server.arg("ota_password");
    hostname.toLowerCase();
    if (!plug::validField(ssid.c_str(),ssid.length(),32,false) || !plug::validField(password.c_str(),password.length(),64) ||
        !plug::validField(hostname.c_str(),hostname.length(),63,false) || !plug::validField(otaPassword.c_str(),otaPassword.length(),128)) {
        reply(400,"Invalid field lengths or embedded NUL."); return;
    }
    ssid.toCharArray(candidate.ssid,sizeof(candidate.ssid)); hostname.toCharArray(candidate.hostname,sizeof(candidate.hostname));
    if (server.arg("open_wifi")=="1") candidate.wifiPassword[0]=0;
    else if (password.length()) password.toCharArray(candidate.wifiPassword,sizeof(candidate.wifiPassword));
    else if (server.arg("keep_wifi")!="1" || ssid!=store.config.ssid || !store.config.configured()) { reply(400,"Enter a password or explicitly select an open network."); return; }
    if (server.arg("disable_ota")=="1") candidate.otaHash[0]=0;
    else if (otaPassword.length()) {
        if (otaPassword.length()<8 || !plug::printable(otaPassword.c_str())) { reply(400,"OTA password must contain 8-128 printable characters."); return; }
        MD5Builder md5; md5.begin(); md5.add(otaPassword); md5.calculate(); md5.toString().toCharArray(candidate.otaHash,sizeof(candidate.otaHash));
    }
    candidate.automaticAP=server.arg("automatic_ap")=="1";
    if (!number(server.arg("timeout"),5,300,candidate.connectTimeout) || (server.arg("ap_lifetime").length() && !number(server.arg("ap_lifetime"),60,3600,candidate.apLifetime)) || !plug::validConfig(candidate)) { reply(400,"Invalid configuration."); return; }
    if (!network.queue(candidate)) { reply(503,"Configuration storage unavailable."); return; }
    privateHeaders(); server.send(202,"text/html",F("<html><body><p>Testing Wi-Fi. Saved settings remain unchanged until the connection succeeds.</p><a href='/config/state'>Check progress</a></body></html>"));
}
}

int changeAdminPasswordService(const String& current,const String& replacement,String& error) {
    if(otaBusy || rebootPending || network.busy()) {error="Device operation in progress.";return 409;}
    if(configAuthState!=1) {error="Configuration authentication storage unavailable.";return 503;}
    if(!configSessions.attempt(millis())) {error="Wait one second before retrying.";return 429;}
    if(!validAdminPassword(current) || !validAdminPassword(replacement)) {error="Use 8-128 printable ASCII password characters.";return 400;}
    return rotateAdminPassword(current,replacement,error);
}
void setMaintenanceWindow() {
    maintenance=true; maintenanceAt=millis();
    diagnostic("[maintenance] Serial initialization window open for 10 minutes. Release the button before continuing. Commands and keys are never echoed.");
}
bool authorizeScheduleRoute(bool mutation) {
    privateHeaders();
    if(!configurationAuthorized()) return false;
    if(!store.mounted || !store.identityValid) { reply(503,"Configuration storage unavailable."); return false; }
    if(mutation && server.arg("csrf")!=requestToken()) { reply(403,"Invalid CSRF token."); return false; }
    if(mutation && (otaBusy || rebootPending || network.busy())) { reply(409,"Device operation in progress."); return false; }
    return true;
}
String scheduleCsrfInput() { return hiddenToken(); }
String scheduleEscape(const char* value) { return htmlEscape(value); }
void handleMaintenance() {
    if (maintenance && plug::elapsed(millis(),maintenanceAt)>=600000) { maintenance=false; diagnostic("[maintenance] Window expired; use another runtime 5-second hold to reopen it."); }
    for (unsigned budget=0;budget<32 && Serial.available();++budget) {
        const char c=Serial.read();
        if (c=='\r') continue;
        if (c=='\n') {
            serialLine[serialLength]=0;
            if (!serialOverflow && maintenance && !otaBusy && !rebootPending && !network.busy()) {
                const bool initialize=strncmp(serialLine,"INITIALIZE ",11)==0;
                const bool recover=strncmp(serialLine,"RECOVER ",8)==0;
                if ((initialize && (!store.mounted || store.pristine())) || recover) {
                    const char* key=serialLine+(recover?8:11);
                    Serial.println(initializeStorage(recover || !store.mounted,key)?"Storage initialized; reboot pending.":"Initialization failed.");
                } else diagnostic("[maintenance] Command refused: initialize only unmounted/pristine storage; existing data is protected.");
            } else diagnostic("[maintenance] Command refused: open the physical runtime maintenance window; OTA, reboot, and Wi-Fi tests must be idle.");
            memset(serialLine,0,sizeof(serialLine)); serialLength=0; serialOverflow=false;
        } else if (serialLength<sizeof(serialLine)-1) serialLine[serialLength++]=c;
        else serialOverflow=true;
    }
}
void setupPortal() {
    configAuthState=store.loadWebAuth(configSalt,configHash);
    randomToken(csrf);
    server.collectHeaders("X-CSRF-Token","Cookie");
    registerScheduleRoutes(); registerApiKeyRoutes(); registerApi();
    server.on("/configure/login",HTTP_GET,configLogin);
    server.on("/configure/login",HTTP_POST,configLogin);
    server.on("/configure/password",HTTP_POST,changeAdminPassword);
    server.on("/configure/power-delay",HTTP_POST,savePowerDelay);
    server.on("/configure/logout",HTTP_POST,[](){
        auto* session=configSession(); if(!session || server.arg("csrf")!=session->csrf) { reply(403,"Invalid session or CSRF token."); return; }
        char token[33]; if(plug::sessionCookie(server.header("Cookie").c_str(),token,"mpuw_config")) configSessions.remove(token);
        server.sendHeader("Set-Cookie","mpuw_config=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict"); redirect("/configure/login");
    });
    server.on("/wifi",HTTP_GET,wifiSetup);
    server.on("/wifi",HTTP_POST,wifiSetup);
    server.on("/configure",HTTP_GET,wifiSetup);
    server.on("/configure",HTTP_POST,wifiSetup);
    server.on("/login",HTTP_GET,[](){loginPage();});
    server.on("/login",HTTP_POST,login);
    server.on("/logout",HTTP_POST,[](){
        if(!authorized(true,true)) return;
        char token[33]; if(plug::sessionCookie(server.header("Cookie").c_str(),token)) sessions.remove(token);
        clearCookie(); redirect("http://192.168.4.1/login");
    });
    const char* probes[]={"/hotspot-detect.html","/library/test/success.html","/generate_204","/gen_204","/connecttest.txt","/ncsi.txt","/redirect","/canonical.html","/success.txt"};
    for(const char* probe:probes) if(plug::captiveProbe(probe)) server.on(probe,HTTP_GET,captiveLanding);
    server.on("/",HTTP_GET,[]() {
        if(onAP()) { captiveLanding(); return; }
        privateHeaders();
        String page=F("<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>MPUW1801</title><style>body{font-family:Arial,sans-serif;max-width:440px;margin:40px auto;padding:0 16px;background:#f4f4f4}button,.button{display:block;box-sizing:border-box;width:100%;padding:16px;margin-top:16px;font-size:20px;text-align:center;border:0;border-radius:8px;background:#1976d2;color:white;text-decoration:none}.power{background:#26783b}</style></head><body><h1>");
        page+=htmlEscape(store.config.displayName); page+=F("</h1><p>Power commanded: <strong id='power'>");
        page+=powerState?"ON":"OFF";
        page+=F("</strong></p><p id='timer' aria-live='polite'>");
        page+=power.active()?"Turning ON in: ":"Configured power-on delay: ";
        page+=power.active()?power.remaining(millis()):power.settings().delaySeconds; page+=F(" seconds</p>");
        page+=F("<form action='/toggle' method='post' id='control'><button class='power' id='switch'>Turn "); page+=powerState?"OFF":"ON";
        page+=F(R"HTML(</button></form><a class='button' href='/configure'>Configure</a><a class='button' href='/schedules'>Schedules</a><p id='message' role='status'></p><p><a href='/status'>Device status</a></p><script>
const timer=document.getElementById('timer'),button=document.getElementById('switch'),message=document.getElementById('message');
function render(s){document.getElementById('power').textContent=s.power.toUpperCase();button.textContent=s.power==='on'?'Turn OFF':'Turn ON';timer.textContent=s.timer_active?'Turning ON in: '+s.timer_remaining_seconds+' seconds':'Configured power-on delay: '+s.startup_delay_seconds+' seconds';}
async function poll(){try{const r=await fetch('/status',{cache:'no-store'});if(!r.ok)throw Error();render(await r.json());}catch(e){timer.textContent='Timer status unavailable. Reconnecting...';}setTimeout(poll,1000);}
document.getElementById('control').onsubmit=async function(e){e.preventDefault();button.disabled=true;try{const r=await fetch('/toggle',{method:'POST'});if(!r.ok)throw Error();render(await r.json());message.textContent='';}catch(e){message.textContent='Could not confirm device state. Refresh before trying again.';}finally{button.disabled=false;}};
poll();</script></body></html>)HTML");
        server.send(200,"text/html",page);
    });
    server.on("/status",HTTP_GET,[](){privateHeaders();server.send(200,"application/json",statusJSON());});
    server.on("/on",HTTP_POST,[](){privateHeaders();setPower(true);server.send(200,"application/json",statusJSON());});
    server.on("/off",HTTP_POST,[](){privateHeaders();setPower(false);server.send(200,"application/json",statusJSON());});
    server.on("/toggle",HTTP_POST,[](){privateHeaders();setPower(!powerState);server.send(200,"application/json",statusJSON());});
    server.on("/config",HTTP_GET,configPage);
    server.on("/config/save",HTTP_POST,saveConfig);
    server.on("/config/recovery-password",HTTP_POST,changeRecoveryPassword);
    server.on("/config/state",HTTP_GET,[](){if(authorized(false,true)) server.send(200,"application/json",String("{\"result\":\"")+network.result+"\",\"status\":"+statusJSON()+"}");});
    server.on("/config/token",HTTP_GET,[](){if(authorized()) server.send(200,"application/json",String("{\"csrf\":\"")+requestToken()+"\"}");});
    server.on("/config/start",HTTP_POST,[](){if(authorized(true)) reply(network.startAP(plug::APReason::Manual)?200:503,"Provisioning start requested.");});
    server.on("/config/stop",HTTP_POST,[](){if(authorized(true)) { if(!network.apActive) reply(200,"Already stopped."); else if(!store.config.configured()||network.busy()) reply(409,"Provisioning is required or a test is running."); else { reply(200,"Provisioning stopping."); network.stopAP(); } }});
    server.on("/reboot",HTTP_POST,[](){if(authorized(true)) { if(network.busy()) reply(409,"Connection test in progress."); else { reply(202,"Reboot queued; waiting for button release."); queueReboot(); } }});
    server.on("/diagnostics",HTTP_GET,[](){if(authorized()) server.send(200,"application/json",String("{\"status\":")+statusJSON()+",\"events\":"+events.json()+"}");});
    server.on("/storage/initialize",HTTP_POST,[](){
        if(!authorized(true,true)) return;
        if(store.mounted || server.arg("confirm")!="INITIALIZE") { reply(409,"Explicit first-install initialization required; mounted storage is protected."); return; }
        reply(initializeStorage(true,store.recoveryKey)?202:500,"Initialization processed; inspect status.");
    });
    server.onNotFound([](){
        privateHeaders();
        if(network.apActive && server.client().localIP()==WiFi.softAPIP() && server.method()==HTTP_GET) {
            captiveLanding();
        } else reply(404,"Not found.");
    });
    server.begin();
}
