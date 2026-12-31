// The updater (ROADMAP_V2.md F1, F2): the Device page's Firmware fold, the
// upload that writes the idle slot, the state the page polls while the cube
// restarts, the release notice's switch, and the script behind them.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses. The decisions are in
// CoreUpdate.h; what happens after the restart is UpdateGuard's.

#include "Connectivity.h"
#include "ConnectivityPages.h"
#include "DiagnosticLog.h"
#include "FirmwareInfo.h"
#include "UpdateGuard.h"

#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <string.h>

namespace {

// GitHub's answer for the newest release, asked by the owner's browser when
// the notice is on, and never by the cube (ROADMAP_V2.md F2). The API sends
// CORS headers, so a page served over plain http on the LAN can read it.
constexpr char RELEASES_LATEST_API[] =
    "https://api.github.com/repos/jameswatts1990/pomocube/releases/latest";

// What each code the upload ends with says to the owner. One place, so the
// page's script and the JSON cannot drift apart; the script only shows it.
const char* updateMessage(const char* code) {
  if (!strcmp(code, "done")) {
    return "Written and checked. The cube is restarting into the new firmware; "
           "this page reloads when it answers.";
  }
  if (!strcmp(code, "signin")) return "This browser is no longer signed in. Reload the page and sign in.";
  if (!strcmp(code, "expired")) {
    return "Nothing was written. This page is too old, or the cube's Device page "
           "was opened in another browser since. Reload it and try again.";
  }
  if (!strcmp(code, "pin")) return "Nothing was written. That PIN did not match.";
  if (!strcmp(code, "pinwait")) {
    return "Nothing was written. After several wrong PINs the cube waits before "
           "it checks another. Try again in a minute.";
  }
  if (!strcmp(code, "session")) {
    return "Nothing was written. A session is open on the cube: end it first, "
           "so the restart does not cut it short.";
  }
  if (!strcmp(code, "battery")) {
    return "Nothing was written. The battery is too low to update on its own. "
           "Plug the cube in and try again.";
  }
  if (!strcmp(code, "batteryunknown")) {
    return "Nothing was written. The cube has not read its battery yet since it "
           "started. Try again in a few seconds.";
  }
  if (!strcmp(code, "memory")) {
    return "Nothing was written. The cube is short of memory just now. Restart "
           "it, then try again.";
  }
  if (!strcmp(code, "confirming")) {
    return "Nothing was written. The last update is still confirming itself, and "
           "until it does the other slot is the way back. Try again in a few minutes.";
  }
  if (!strcmp(code, "busy")) return "Nothing was written. Another update is being written now.";
  if (!strcmp(code, "tooshort")) return "Nothing was written. The file is empty or cut short.";
  if (!strcmp(code, "notimage")) {
    return "Nothing was written. That is not a firmware file. Choose the file "
           "ending -app.bin from the release.";
  }
  if (!strcmp(code, "full")) {
    return "Nothing was written. That is the full image, which starts with the "
           "bootloader and is for the browser installer. Choose the file ending "
           "-app.bin from the same release.";
  }
  if (!strcmp(code, "chip")) {
    return "Nothing was written. That firmware is built for another chip, not "
           "this cube's ESP32-S3.";
  }
  if (!strcmp(code, "size")) {
    return "Nothing was written. The file is not the size of a Pomocube firmware: "
           "too small, or larger than the slot it would go in.";
  }
  if (!strcmp(code, "check")) {
    return "The file arrived but failed the cube's check of the whole image, so "
           "it was not set to start. The cube stays on this firmware. Download "
           "the file again and retry.";
  }
  if (!strcmp(code, "aborted")) {
    return "The upload stopped part way. Nothing was set to start; the cube "
           "stays on this firmware.";
  }
  return "The cube could not write the file. Nothing was set to start; it stays "
         "on this firmware.";
}

int updateStatusFor(const char* code) {
  if (!strcmp(code, "done")) return 200;
  if (!strcmp(code, "signin")) return 401;
  if (!strcmp(code, "expired") || !strcmp(code, "pin")) return 403;
  if (!strcmp(code, "pinwait")) return 429;
  if (!strcmp(code, "session") || !strcmp(code, "battery") ||
      !strcmp(code, "batteryunknown") || !strcmp(code, "confirming") ||
      !strcmp(code, "busy")) {
    return 409;
  }
  if (!strcmp(code, "memory")) return 503;
  if (!strcmp(code, "write") || !strcmp(code, "begin")) return 500;
  return 400;
}

const char* refusalCode(UpdateRefusal refusal) {
  switch (refusal) {
    case UpdateRefusal::SessionOpen: return "session";
    case UpdateRefusal::BatteryLow: return "battery";
    case UpdateRefusal::BatteryUnknown: return "batteryunknown";
    case UpdateRefusal::LowMemory: return "memory";
    case UpdateRefusal::Confirming: return "confirming";
    case UpdateRefusal::Busy: return "busy";
    case UpdateRefusal::None: break;
  }
  return nullptr;
}

const char* imageCode(UpdateImageCheck check) {
  switch (check) {
    case UpdateImageCheck::TooShort: return "tooshort";
    case UpdateImageCheck::NotAnImage: return "notimage";
    case UpdateImageCheck::FullImage: return "full";
    case UpdateImageCheck::WrongChip: return "chip";
    case UpdateImageCheck::WrongSize: return "size";
    case UpdateImageCheck::Ok: break;
  }
  return nullptr;
}

const char* stateName(uint8_t state) {
  switch (static_cast<UpdateState>(state)) {
    case UpdateState::Pending: return "pending";
    case UpdateState::Confirmed: return "confirmed";
    case UpdateState::RolledBack: return "rolledback";
    case UpdateState::KeptAcrossSchema: return "kept";
    case UpdateState::None: break;
  }
  return "none";
}

// The upload, the wait through the restart and the release notice. Served
// from flash on its own cached route, like the stylesheet, rather than
// pasted into the Device page, which is the largest page the cube sends.
// The image check repeats CoreUpdate.h's checkUpdateImage() so a wrong file
// is named before a byte is sent; the cube checks again whatever the browser
// says. The version comparison repeats compareReleaseVersions().
const char UPDATE_SCRIPT[] PROGMEM = R"JS((function(){
var f=document.getElementById('upd-form');
if(f){
var s=document.getElementById('upd-status'),b=document.getElementById('upd-bar'),
go=document.getElementById('upd-go'),fi=document.getElementById('upd-file'),
pi=document.getElementById('upd-pin');
var FULL='That is the full image, which starts with the bootloader and is for the browser installer. Choose the file ending -app.bin from the same release.';
function say(t,bad){s.textContent=t;s.className=bad?'error':'muted';}
function wait(){var n=0;setTimeout(function poll(){n++;
fetch('/update/state',{cache:'no-store'}).then(function(r){if(!r.ok)throw 0;return r.json();})
.then(function(){location.href='/status?update=after#update';})
.catch(function(){if(n<40){setTimeout(poll,3000);}else{say('The cube has not answered for two minutes. If its glass shows the clock, reload this page; if it stays dark, see Help, Updates.',1);}});},6000);}
function send(file){
var x=new XMLHttpRequest(),fd=new FormData();fd.append('image',file,file.name);
x.open('POST','/update');
x.setRequestHeader('X-Pomo-Update-Token',f.getAttribute('data-t'));
x.setRequestHeader('X-Pomo-Update-Pin',pi.value);
x.setRequestHeader('X-Pomo-Update-Size',String(file.size));
go.disabled=true;b.hidden=false;b.value=0;
say('Sending the file. The glass holds still until it has arrived.');
x.upload.onprogress=function(e){if(e.lengthComputable)b.value=Math.round(e.loaded*100/e.total);};
x.upload.onload=function(){say('Arrived. The cube is checking the whole image.');};
x.onload=function(){var r={};try{r=JSON.parse(x.responseText);}catch(e){}
if(x.status===200&&r.ok){b.value=100;say(r.message);wait();}
else{go.disabled=false;b.hidden=true;say(r.message||'The cube did not answer the upload. Nothing was set to start.',1);}};
x.onerror=function(){go.disabled=false;b.hidden=true;say('The connection dropped before the cube answered. Reload this page to see whether anything changed.',1);};
x.send(fd);}
f.addEventListener('submit',function(e){e.preventDefault();
var file=fi.files[0];if(!file)return;
if(/-full\.bin$/i.test(file.name)){say(FULL,1);return;}
var rd=new FileReader();
rd.onload=function(){var d=new Uint8Array(rd.result);
if(d.length<36||d[0]!==0xE9){say('That is not a firmware file. Choose the file ending -app.bin from the release.',1);return;}
if((d.length>=0x8002&&d[0x8000]===0xAA&&d[0x8001]===0x50)||!(d[32]===0x32&&d[33]===0x54&&d[34]===0xCD&&d[35]===0xAB)){say(FULL,1);return;}
if(!confirm('Install '+file.name+'? The cube restarts into it.'))return;
send(file);};
rd.readAsArrayBuffer(file.slice(0,0x8002));});
}
var n=document.getElementById('release-notice');
if(!n)return;
function parse(t){var m=/^v?(\d+)\.(\d+)\.(\d+)(-.*)?$/.exec(t||'');
return m?[+m[1],+m[2],+m[3],m[4]?0:1]:null;}
function newer(a,b){var x=parse(a),y=parse(b);if(!x||!y)return false;
for(var i=0;i<4;i++){if(x[i]!==y[i])return x[i]>y[i];}return false;}
function show(r){var cur=n.getAttribute('data-current');n.textContent='';
if(!r){n.textContent='Could not reach GitHub to look for a newer release. The cube itself never asks.';n.hidden=false;return;}
if(newer(r.tag,cur)){n.className='cal-live ready';
n.appendChild(document.createTextNode('Pomocube '+r.tag.replace(/^v/,'')+' is out; this cube runs '+cur+'. '));
var a=document.createElement('a');a.href=r.url;a.target='_blank';a.rel='noopener';
a.textContent='See the release';n.appendChild(a);
n.appendChild(document.createTextNode(', then install its -app.bin below.'));}
else{n.textContent='This cube runs '+cur+', the newest release.';}
n.hidden=false;}
var k='pomo-release',c=null;
try{c=JSON.parse(localStorage.getItem(k));}catch(e){}
if(c&&Date.now()-c.at<6*3600*1000&&c.tag){show(c);return;}
fetch(n.getAttribute('data-api'),{cache:'no-store',credentials:'omit',headers:{Accept:'application/vnd.github+json'}})
.then(function(r){if(!r.ok)throw 0;return r.json();})
.then(function(j){if(!j||typeof j.tag_name!=='string'||typeof j.html_url!=='string'||j.html_url.indexOf('https://github.com/')!==0)throw 0;
var r={at:Date.now(),tag:j.tag_name,url:j.html_url};
try{localStorage.setItem(k,JSON.stringify(r));}catch(e){}show(r);})
.catch(function(){show(null);});
})();
)JS";

}  // namespace

// --------------------------------------------------------------- The token
void Connectivity::issueUpdateToken() {
  for (uint8_t i = 0; i < 2; ++i) {
    snprintf(updateToken_ + i * 8, 9, "%08lX", static_cast<unsigned long>(esp_random()));
  }
  updateTokenAt_ = loopNow_;
  updateTokenSlot_ = matchSession(server_.header("Cookie"));
}

// --------------------------------------------------------- The Device fold
void Connectivity::appendUpdateFold(String& body) {
  const DeviceConfig& c = config_->data();
  const UpdateRecord& record = Updates.record();
  const String arg = server_.arg("update");
  body += "<h2>Firmware</h2>";
  // Present only when the notice is on, so with it off the script finds no
  // element and nothing is asked of GitHub.
  if (c.ext.updateNotice) {
    body += "<p id='release-notice' class='muted' role='status' hidden data-current='";
    body += POMO_FIRMWARE_VERSION;
    body += "' data-api='";
    body += RELEASES_LATEST_API;
    body += "'></p>";
  }
  {
    String state = "Version ";
    state += POMO_FIRMWARE_VERSION;
    if (Updates.confirming()) state += ", confirming itself";
    const bool rolledBack = record.state == static_cast<uint8_t>(UpdateState::RolledBack);
    foldStart(body, "update", "Firmware update", state,
              arg.length() > 0 || rolledBack || Updates.confirming());
  }
  if (arg == "notice") {
    body += "<p class='cal-live ready' role='status'>";
    body += c.ext.updateNotice ? "The release notice is on." : "The release notice is off.";
    body += "</p>";
  }
  switch (static_cast<UpdateState>(record.state)) {
    case UpdateState::Pending:
      if (Updates.confirming()) {
        body += "<p class='cal-live' role='status'>This firmware is new and is "
                "confirming itself. It keeps itself once it has read its settings "
                "and reached the network, normally within a minute; if it cannot "
                "reach any network in five minutes it goes back to ";
        body += htmlEscape(String(record.fromVersion));
        body += " by itself. Until then the cube does not sleep or take another "
                "update.</p>";
      }
      break;
    case UpdateState::Confirmed:
      if (record.fromVersion[0] && record.toVersion[0]) {
        body += "<p class='cal-live ready' role='status'>Updated from ";
        body += htmlEscape(String(record.fromVersion));
        body += " to ";
        body += htmlEscape(String(record.toVersion));
        body += ". It started, read its settings and reached the network, so it "
                "is kept.</p>";
      }
      break;
    case UpdateState::KeptAcrossSchema:
      body += "<p class='cal-live' role='status'>Updated from ";
      body += htmlEscape(String(record.fromVersion));
      body += " to ";
      body += htmlEscape(String(record.toVersion));
      body += ". It stores settings in a new format, so it was kept at once: "
              "going back would start the older firmware on settings it cannot "
              "read. The cube started first-time setup.</p>";
      break;
    case UpdateState::RolledBack:
      body += "<p class='error' role='alert'>The last update did not confirm "
              "itself, so the cube went back to ";
      body += POMO_FIRMWARE_VERSION;
      body += " by itself. Settings and history are as they were. Download the "
              "file again and retry; if it goes back a second time, copy the "
              "diagnostic report into a bug report.</p>";
      break;
    case UpdateState::None:
      break;
  }

  body += "<p class='muted'>Install a newer release without a cable. Download the "
          "file ending <b>-app.bin</b> from the <a href='";
  body += POMO_RELEASES_URL;
  body += "' target='_blank' rel='noopener'>release page</a> and choose it here. "
          "The cube writes it beside the firmware it runs, checks the whole image, "
          "and restarts into it. Settings, history, Wi-Fi and sign-ins are kept. "
          "If the new firmware cannot start, read its settings and reach the "
          "network, the cube goes back to this one by itself.</p>"
          "<p class='muted'>Firmware files are not signed: the cube checks that a "
          "file is whole, not who made it. Install only files from the release "
          "page.</p>";
  const BatteryReading& cell = hardware_->battery();
  const UpdateRefusal now =
      updateRefusal(remoteGlass_.sessionActive, cell.valid, cell.percent, cell.charging,
                    ESP.getMaxAllocHeap(), Updates.confirming(), Update.isRunning());
  if (now == UpdateRefusal::SessionOpen || now == UpdateRefusal::BatteryLow) {
    body += "<p class='error'>";
    body += updateMessage(refusalCode(now));
    body += "</p>";
  }
  issueUpdateToken();
  body += "<form id='upd-form' data-t='";
  body += updateToken_;
  body += "'><label>Release file<input type='file' id='upd-file' "
          "accept='.bin,application/octet-stream' required></label>"
          "<label>Device PIN<input id='upd-pin' inputmode='numeric' "
          "pattern='[0-9]{6}' maxlength='6' autocomplete='off' required></label>"
          "<p class='muted'>The PIN again, because this replaces the cube's "
          "firmware. Keep the cube near the router and on power or above ";
  body += String(UPDATE_MIN_BATTERY_PERCENT);
  body += "% battery; the glass holds still while the file arrives.</p>"
          "<button id='upd-go'>Install update</button>"
          "<progress id='upd-bar' max='100' value='0' hidden></progress>"
          "<p id='upd-status' class='muted' role='status'></p></form>";

  body += "<form method='post' action='/update/notice'><h3>Release notice</h3>"
          "<p class='muted'>When on, this page asks GitHub from your browser which "
          "release is newest and says if it is newer than the cube's. The cube "
          "itself never asks; with this off, nothing is asked.</p>"
          "<label><input type='checkbox' name='notice' value='on'";
  if (c.ext.updateNotice) body += " checked";
  body += "> Tell me when a newer release is out</label>"
          "<button class='secondary'>Save</button></form></div></details>"
          "<script src='/update.js?v=";
  body += POMO_FIRMWARE_VERSION;
  body += "' defer></script>";
}

// ------------------------------------------------------------- The upload
void Connectivity::updateWrite(const uint8_t* data, size_t length) {
  if (!updateBegun_) {
    const size_t want = UPDATE_HEAD_BYTES - updateHeadLen_;
    const size_t take = length < want ? length : want;
    memcpy(updateHead_ + updateHeadLen_, data, take);
    updateHeadLen_ += take;
    data += take;
    length -= take;
    if (updateHeadLen_ < UPDATE_HEAD_BYTES) return;
    const esp_partition_t* idle = esp_ota_get_next_update_partition(nullptr);
    if (!idle) {
      updateCode_ = "begin";
      updateOpen_ = false;
      return;
    }
    if (const char* code =
            imageCode(checkUpdateImage(updateHead_, updateHeadLen_, updateDeclared_, idle->size))) {
      Log.printf("[update] refused the file: %s\n", code);
      updateCode_ = code;
      updateOpen_ = false;
      return;
    }
    updateSlot_ = static_cast<uint8_t>(idle->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN);
    if (!Update.begin(updateDeclared_ ? updateDeclared_ : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      Log.printf("[update] begin failed: %s\n", Update.errorString());
      updateCode_ = "begin";
      updateOpen_ = false;
      return;
    }
    updateBegun_ = true;
    Log.printf("[update] writing %lu bytes to slot %u\n",
               static_cast<unsigned long>(updateDeclared_), static_cast<unsigned>(updateSlot_));
    if (Update.write(updateHead_, updateHeadLen_) != updateHeadLen_) {
      Log.printf("[update] write failed: %s\n", Update.errorString());
      Update.abort();
      updateCode_ = "write";
      updateOpen_ = false;
      return;
    }
  }
  if (length == 0) return;
  if (Update.write(const_cast<uint8_t*>(data), length) != length) {
    Log.printf("[update] write failed: %s\n", Update.errorString());
    updateCode_ = Update.getError() == UPDATE_ERROR_SPACE ? "size" : "write";
    Update.abort();
    updateOpen_ = false;
  }
}

void Connectivity::handleUpdateUpload() {
  HTTPUpload& upload = server_.upload();
  if (upload.status == UPLOAD_FILE_START) {
    updateOpen_ = false;
    updateBegun_ = false;
    updateHeadLen_ = 0;
    updateSlot_ = 0xFF;
    updateCode_ = nullptr;
    // Everything that decides whether to write is settled here, before the
    // first byte: the session, the token this browser was given, the PIN,
    // and the state of the cube. countsAsActivity is false, as for imports.
    if (!authenticated(false)) {
      updateCode_ = "signin";
      return;
    }
    const String token = server_.header("X-Pomo-Update-Token");
    const bool issued = updateToken_[0] != '\0';
    if (!issued || elapsedMs(loopNow_, updateTokenAt_, UPDATE_TOKEN_MS) ||
        token.length() != strlen(updateToken_) || token != updateToken_ ||
        matchSession(server_.header("Cookie")) != updateTokenSlot_) {
      updateCode_ = "expired";
      return;
    }
    // The sign-in form's back-off guards this PIN as well, so the upload is
    // no way round it.
    pinFailures_ = pinFailuresAfterQuiet(pinFailures_, loopNow_ - pinLastFailureAt_);
    if (pinWaitRemainingMs(pinFailures_, loopNow_ - pinLastFailureAt_) > 0) {
      updateCode_ = "pinwait";
      return;
    }
    const String pin = server_.header("X-Pomo-Update-Pin");
    if (pin.length() > 16 || !pinEquals(pin.c_str(), config_->data().devicePin)) {
      if (pinFailures_ < UINT16_MAX) ++pinFailures_;
      pinLastFailureAt_ = loopNow_;
      Log.printf("[security] wrong PIN for an update (%u in a row)\n",
                 static_cast<unsigned>(pinFailures_));
      updateCode_ = "pin";
      return;
    }
    pinFailures_ = 0;
    const BatteryReading& cell = hardware_->battery();
    const UpdateRefusal refusal =
        updateRefusal(remoteGlass_.sessionActive, cell.valid, cell.percent, cell.charging,
                      ESP.getMaxAllocHeap(), Updates.confirming(), Update.isRunning());
    if (const char* code = refusalCode(refusal)) {
      Log.printf("[update] refused: %s\n", code);
      updateCode_ = code;
      return;
    }
    // Spent once it opens a write: a second upload needs the page again.
    updateToken_[0] = '\0';
    updateTokenSlot_ = -1;
    const long declared = server_.header("X-Pomo-Update-Size").toInt();
    updateDeclared_ = declared > 0 ? static_cast<uint32_t>(declared) : 0;
    updateOpen_ = true;
    Log.println("[update] upload accepted");
    return;
  }
  if (!updateOpen_) return;  // Refused: the bytes are read and dropped.
  if (upload.status == UPLOAD_FILE_WRITE) {
    // The whole upload is one turn of the web server, and the loop watchdog
    // (LOOP_WATCHDOG_MS) would otherwise see a minute of it as a hang.
    feedLoopWDT();
    updateWrite(upload.buf, upload.currentSize);
  } else if (upload.status == UPLOAD_FILE_END) {
    feedLoopWDT();
    updateOpen_ = false;
    if (!updateBegun_) {
      updateCode_ = "tooshort";
      return;
    }
    // With the size known, end() also refuses a file that stopped short of
    // it. esp_ota_set_boot_partition(), inside end(), reads the whole image
    // back and checks its checksum and SHA-256 before the slot can boot.
    const bool ended = updateDeclared_ ? Update.end() : Update.end(true);
    if (!ended) {
      const uint8_t error = Update.getError();
      Log.printf("[update] end failed: %s\n", Update.errorString());
      updateCode_ = (error == UPDATE_ERROR_ACTIVATE || error == UPDATE_ERROR_READ)
                        ? "check"
                    : error == UPDATE_ERROR_ABORT ? "aborted"
                                                  : "write";
      return;
    }
    if (!Updates.recordWritten(updateSlot_)) {
      Log.println("[update] the record could not be stored; continuing");
    }
    Log.printf("[update] slot %u written and set to boot\n",
               static_cast<unsigned>(updateSlot_));
    updateCode_ = "done";
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (updateBegun_) Update.abort();
    updateOpen_ = false;
    updateCode_ = "aborted";
    Log.println("[update] upload aborted");
  }
}

void Connectivity::handleUpdateDone() {
  const char* code = updateCode_ ? updateCode_ : "tooshort";
  if (!strcmp(code, "signin") || !authenticated(false)) code = "signin";
  updateCode_ = nullptr;
  if (!strcmp(code, "done")) {
    // The same deferred restart as the Device page's button: the answer
    // reaches the browser first, and the controller restarts.
    restartRequested_ = true;
    restartRequestedAt_ = millis();
  }
  String json;
  json.reserve(400);
  json += "{\"ok\":";
  json += !strcmp(code, "done") ? "true" : "false";
  json += ",\"code\":\"";
  json += code;
  json += "\",\"message\":\"";
  json += jsonEscape(String(updateMessage(code)));
  json += "\"}";
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(updateStatusFor(code), "application/json", json);
}

// What the page polls through the restart, and what it reads after it.
void Connectivity::handleUpdateState() {
  if (!authenticated(false)) {
    server_.send(401, "application/json", "{\"signin\":true}");
    return;
  }
  const UpdateRecord& record = Updates.record();
  String json;
  json.reserve(200);
  json += "{\"version\":\"";
  json += POMO_FIRMWARE_VERSION;
  json += "\",\"state\":\"";
  json += Updates.confirming() ? "confirming" : stateName(record.state);
  json += "\",\"from\":\"";
  json += jsonEscape(String(record.fromVersion));
  json += "\",\"to\":\"";
  json += jsonEscape(String(record.toVersion));
  json += "\",\"slot\":";
  json += String(Updates.runningSlot());
  json += "}";
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json", json);
}

void Connectivity::handleUpdateNotice() {
  if (!authenticated()) return requireLogin();
  config_->data().ext.updateNotice = server_.arg("notice") == "on";
  config_->save();
  server_.sendHeader("Location", "/status?update=notice#update");
  server_.send(303);
}

// Unauthenticated, as the stylesheet is: fixed text, no owner data. The
// version in the URL keeps the immutable cache from outliving the firmware.
void Connectivity::handleUpdateScript() {
  server_.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  server_.setContentLength(sizeof(UPDATE_SCRIPT) - 1);
  server_.send(200, "text/javascript", "");
  server_.sendContent(UPDATE_SCRIPT, sizeof(UPDATE_SCRIPT) - 1);
}
