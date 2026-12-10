// Schedule UI adapted from ThepHuck/power-on-delay-smart-relay.
// Auth, LittleFS persistence and power safety use MPUW1801 services.
#include "app.h"
namespace {
constexpr const char* DAYS[]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
void flushPage(String& page) {
    server.sendContent(page); page="";
    power.tick(millis(),otaBusy || rebootPending);
    yield();
}
void digits(String& page,unsigned number) { if(number<10) page+='0'; page+=number; }
void option(String& page,unsigned value,unsigned selected,bool padded=true) {
    page+=F("<option value='"); page+=value; page+=value==selected?"' selected>":"'>";
    if(padded) digits(page,value); else page+=value;
    page+=F("</option>");
}
bool numberArg(const char* name,unsigned maximum,unsigned& out) {
    const String text=server.arg(name);
    return plug::parseScheduleNumber(text.c_str(),text.length(),maximum,out);
}
void error(int status,const char* message) { server.send(status,"text/plain",message); }
void redirectSchedules() { server.sendHeader("Location","/schedules"); server.send(303,"text/plain",""); }
void schedulePage() {
    if(!authorizeScheduleRoute(false)) return;
    const auto& saved=scheduler.settings();
    int edit=-1; bool showNew=!saved.count || server.arg("new")=="1";
    if(server.hasArg("edit")) {
        unsigned id;
        if(!numberArg("edit",31,id) || id>=saved.count) { error(404,"Schedule not found."); return; }
        edit=int(id); showNew=false;
    }
    server.setContentLength(CONTENT_LENGTH_UNKNOWN); server.send(200,"text/html; charset=utf-8","");
    String page; page.reserve(3600);
    page=F(R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Schedules</title><style>
body{font-family:Arial,sans-serif;max-width:540px;margin:40px auto;padding:0 16px;background:#f4f4f4}label{display:block;margin-top:16px}input,select{box-sizing:border-box;width:100%;padding:10px;font-size:16px}button,.button{display:inline-block;padding:12px;margin:8px 0;background:#1976d2;color:white;border:0;border-radius:8px;text-decoration:none}article{padding:16px;background:white;margin:16px 0}.days label{display:inline-block;margin:8px}.days input{width:auto}.actions form{display:inline-block}#local-time{font-weight:bold;overflow-wrap:anywhere}</style></head><body><h1>Schedules</h1><p><a href='/configure'>Back to configuration</a> | <a href='/'>Power control</a></p><h2>Time settings</h2><form method='post' action='/schedules/time'>)HTML");
    page+=scheduleCsrfInput();
    page+=F("<label>NTP server</label><input name='ntpServer' maxlength='253' required autocapitalize='none' spellcheck='false' value='"); page+=scheduleEscape(saved.ntpServer);
    page+=F("'><label>NTP sync interval (hours)</label><input name='syncHours' type='number' min='1' max='6' step='1' required value='"); page+=unsigned(saved.syncHours);
    page+=F("'><label>Time zone</label><select name='timeZone' required>"); flushPage(page);
    size_t position=0; char name[49],rule[64];
    while(nextTimeZone(position,name,rule)) {
        page+=F("<option value='"); page+=scheduleEscape(name); page+=!strcmp(name,saved.timeZone)?"' selected>":"'>";
        page+=scheduleEscape(name); page+=F("</option>");
        if(page.length()>=768) flushPage(page);
    }
    page+=F("</select><p>Save to apply the time zone. Daylight saving follows the selected zone's rules.</p><p>The ESP8266 has no battery-backed real-time clock (RTC). Its clock can drift significantly between NTP syncs. After every restart or power loss, schedules wait for a successful NTP sync. Wi-Fi and a reachable NTP server are required to synchronize. After syncing, schedules keep running if Wi-Fi drops.</p><p>Local time (saved time zone):</p><p id='local-time' role='status'>");
    char clock[96]; formatScheduleClock(clock); page+=scheduleEscape(clock);
    page+=F("</p><button>Save time settings</button></form><h2>Reboot schedules</h2><p>Schedules power-cycle the outlet: OFF, then ON after the selected delay. The controller stays running. A scheduled action can turn ON an outlet that was OFF.</p>");
    if(!scheduler.storageHealthy()) page+=F("<p>Schedule storage is unavailable or damaged. Schedules are disabled. A successful protected save replaces the schedule record when storage is writable.</p>");
    flushPage(page);
    for(unsigned i=0;i<saved.count;++i) {
        const auto& entry=saved.entries[i]; page+=F("<article><strong>");
        if(effectiveScheduleDays(entry)==ALL_SCHEDULE_DAYS) page+=F("Every day");
        else for(unsigned day=0;day<7;++day) if(scheduleRunsOnWeekday(entry,int(day))) { page+=DAYS[day]; page+=' '; }
        page+=F(" at "); digits(page,entry.hour); page+=':'; digits(page,entry.minute);
        page+=F("</strong><p>Power on delay: "); page+=unsigned(entry.delaySeconds);
        page+=F(" seconds</p><div class='actions'><a class='button' href='/schedules?edit="); page+=i;
        page+=F("#scheduleForm'>Edit</a> <form method='post' action='/schedules/delete'>"); page+=scheduleCsrfInput();
        page+=F("<input type='hidden' name='id' value='"); page+=i; page+=F("'><button>Delete</button></form></div></article>"); flushPage(page);
    }
    if(edit>=0 || (showNew && saved.count<MAX_REBOOT_SCHEDULES)) {
        const RebootSchedule entry=edit>=0?saved.entries[edit]:RebootSchedule{0,0,5,0};
        page+=F("<form id='scheduleForm' method='post' action='/schedules/save'><h3>"); page+=edit>=0?"Edit schedule":"New schedule";
        page+=F("</h3>"); page+=scheduleCsrfInput(); page+=F("<input type='hidden' name='id' value='");
        if(edit>=0) page+=unsigned(edit); else page+="new";
        page+=F("'><label>Hour (24-hour clock)</label><select name='hour'>");
        for(unsigned i=0;i<24;++i) option(page,i,entry.hour);
        page+=F("</select><label>Minute</label><select name='minute'>"); for(unsigned i=0;i<60;i+=5) option(page,i,entry.minute);
        page+=F("</select><label>Power on delay (seconds)</label><select name='delaySeconds'>");
        for(auto delay:REBOOT_DELAYS) option(page,delay,entry.delaySeconds,false);
        page+=F("</select><fieldset class='days'><legend>Days of week</legend>");
        for(unsigned i=0;i<7;++i) {
            page+=F("<label><input type='checkbox' name='day"); page+=i; page+=F("' value='1'");
            if(entry.weekdays&(1U<<i)) page+=F(" checked");
            page+='>'; page+=DAYS[i]; page+=F("</label>");
        }
        page+=F("<p>Note: Selecting ALL or NONE reboots every day.</p></fieldset><button>Save schedule</button><p><a href='/schedules'>Cancel</a></p></form>");
    } else if(saved.count<MAX_REBOOT_SCHEDULES) page+=F("<p><a class='button' href='/schedules?new=1#scheduleForm'>New schedule</a></p>");
    else page+=F("<p>All 32 schedule slots are in use. Edit or delete one to make room.</p>");
    flushPage(page); // Keep the form and footer in separate bounded allocations.
    page+=F(R"HTML(<p>Settings and schedules survive power loss. Missed times are skipped. Each schedule runs at most once per local calendar day while the controller stays running, including after a backward clock change. Editing retains today's execution guard. Schedules due during an existing countdown, OTA or reboot are skipped. Manual controls cancel a countdown.</p><script>
async function refreshClock(){try{const r=await fetch('/clock',{cache:'no-store',redirect:'manual'});if(r.type==='opaqueredirect'||r.status===303){location.replace('/configure/login');return;}if(!r.ok)throw Error();document.getElementById('local-time').textContent=await r.text();}catch(e){document.getElementById('local-time').textContent='Clock unavailable. Reconnecting...';}setTimeout(refreshClock,1000);}refreshClock();
</script></body></html>)HTML");
    flushPage(page); server.sendContent("");
}
void saveTime() {
    if(!authorizeScheduleRoute(true)) return;
    const String host=server.arg("ntpServer"),zone=server.arg("timeZone"); unsigned hours; char rule[64];
    if(!plug::validField(host.c_str(),host.length(),253,false) || !plug::validField(zone.c_str(),zone.length(),48,false) ||
        !plug::validNtpServer(host.c_str()) || !findTimeZone(zone.c_str(),rule) || !numberArg("syncHours",6,hours) || !hours) {
        error(400,"Use a valid NTP hostname or IPv4 address, 1-6 whole hours, and a listed time zone."); return;
    }
    const int result=scheduler.setTime(host.c_str(),hours,zone.c_str());
    if(result!=200) { error(result,"Time settings were not saved. Storage must be writable and Wi-Fi setup after a configuration reset must be complete."); return; }
    syncScheduleClock(); redirectSchedules();
}
void saveSchedule() {
    if(!authorizeScheduleRoute(true)) return;
    unsigned id=scheduler.settings().count,hour,minute,delay;
    if((server.arg("id")!="new" && (!numberArg("id",31,id) || id>=scheduler.settings().count)) || id>=MAX_REBOOT_SCHEDULES) { error(400,"Schedule not found, or all 32 slots are in use."); return; }
    uint8_t days=0;
    for(unsigned i=0;i<7;++i) {
        char key[8]; snprintf(key,sizeof(key),"day%u",i);
        if(!server.hasArg(key)) continue;
        if(server.arg(key)!="1") { error(400,"Use day-of-week checkboxes."); return; }
        days|=uint8_t(1U<<i);
    }
    if(!numberArg("hour",23,hour) || !numberArg("minute",55,minute) || !numberArg("delaySeconds",60,delay)) { error(400,"Invalid schedule time or delay."); return; }
    RebootSchedule entry={uint8_t(hour),uint8_t(minute),uint8_t(delay),days};
    if(!validRebootSchedule(entry)) { error(400,"Use five-minute steps and a delay of 5, 10, 15, 30 or 60 seconds."); return; }
    const int result=scheduler.put(id,entry);
    if(result>=400) { error(result,result==409?"That time overlaps another schedule on the selected days.":"Schedule was not saved. Check writable storage and complete any pending Wi-Fi reset setup."); return; }
    redirectSchedules();
}
void deleteSchedule() {
    if(!authorizeScheduleRoute(true)) return;
    unsigned id;
    if(!numberArg("id",31,id)) { error(404,"Schedule not found."); return; }
    const int result=scheduler.remove(id);
    if(result!=200) { error(result,"Schedule could not be deleted; previous settings are preserved."); return; }
    redirectSchedules();
}
}
void registerScheduleRoutes() {
    server.on("/schedules",HTTP_GET,schedulePage);
    server.on("/schedules/time",HTTP_POST,saveTime);
    server.on("/schedules/save",HTTP_POST,saveSchedule);
    server.on("/schedules/delete",HTTP_POST,deleteSchedule);
    server.on("/clock",HTTP_GET,[](){ if(!authorizeScheduleRoute(false)) return; char clock[96]; formatScheduleClock(clock); server.send(200,"text/plain",clock); });
}
