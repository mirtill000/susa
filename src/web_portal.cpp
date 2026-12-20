// -----------------------------------------------------------------------------
//  web_portal.cpp
// -----------------------------------------------------------------------------
#include "web_portal.h"

#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>

#include "assistant.h"
#include "audio_sfx.h"
#include "calendar.h"
#include "clock_service.h"
#include "config.h"
#include "diary.h"
#include "intents.h"
#include "pet_state.h"
#include "progress.h"
#include "settings.h"
#include "weather.h"

namespace portal {
namespace {

WebServer* gServer = nullptr;
DNSServer* gDns = nullptr;
TaskHandle_t gTask = nullptr;

volatile bool gAp = false;
volatile bool gReqAp = false;
volatile bool gStaUp = false;
volatile int gOta = -1;
bool gServerStarted = false;
bool gStaServicesStarted = false;
uint32_t gLeaveApAtMs = 0;
String gApSsid, gApPass;
SemaphoreHandle_t gStrMutex = nullptr;

// ---- HTML ---------------------------------------------------------------------------
const char kHead[] PROGMEM = R"HTML(<!doctype html><html lang="it"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>CavieBuddy</title>
<style>
body{font-family:system-ui,sans-serif;background:#16121f;color:#f3eefc;margin:0;padding:16px;max-width:640px;margin:auto}
h1{font-size:1.5em;margin:.2em 0}h2{font-size:1.1em;margin-top:1.6em;color:#c9b6ff}
.card{background:#231c33;border-radius:14px;padding:14px;margin:10px 0}
label{display:block;margin:.6em 0 .2em;font-size:.9em;color:#bfb3d9}
input,select{width:100%;box-sizing:border-box;padding:9px;border-radius:9px;border:1px solid #4a3d66;background:#120e1a;color:#fff;font-size:1em}
button{background:#9b6bff;color:#fff;border:0;border-radius:10px;padding:11px 16px;font-size:1em;margin-top:12px;cursor:pointer}
.bar{height:12px;border-radius:6px;background:#120e1a;margin:4px 0 10px;overflow:hidden}.bar i{display:block;height:100%}
.row{display:flex;gap:10px}.row>*{flex:1}small{color:#9a8fb3}
.d{border-bottom:1px solid #352a4d;padding:8px 0}.d b{color:#ffb3d1}
.net{border-top:1px solid #352a4d;margin-top:10px;padding-top:4px}.net:first-of-type{border-top:0;margin-top:0}
.del{display:flex;align-items:center;gap:6px;font-size:.85em;color:#bfb3d9;margin-top:6px}.del input{width:auto}
svg{width:100%;height:180px;background:#120e1a;border-radius:10px}
</style></head><body>)HTML";

const char kSetupBody[] PROGMEM = R"HTML(
<h1>🐶 CavieBuddy · configurazione</h1>
<p><small>Compila i campi e premi Salva: l'orologio si collegherà alla tua rete.
I campi segreti lasciati vuoti restano invariati.</small></p>
<form method="post" action="/save">%NETS%%COMMON%
<button>Salva e collega</button></form>
<script>fetch('/scan').then(r=>r.json()).then(l=>{const d=document.getElementById('nets');
l.forEach(n=>{const o=document.createElement('option');o.value=n;d.appendChild(o)})})</script>
</body></html>)HTML";

const char kCommonFields[] PROGMEM = R"HTML(<div class="card">
<label>Chiave API Anthropic (Claude)</label><input name="key" type="password" placeholder="%KEYMASK%">
<label>Chiave speech-to-text (Deepgram, per la chat vocale)</label><input name="stt" type="password" placeholder="%STTMASK%">
<label>Password admin (pannello web e OTA, min. 6 caratteri)</label><input name="admin" type="password" placeholder="%ADMINMASK%" minlength="6">
</div><div class="card">
<label>Nome del cucciolo</label><input name="name" value="%NAME%" maxlength="16">
<div class="row"><div><label>Lingua</label><select name="lang">
<option value="it" %LIT%>Italiano</option><option value="en" %LEN%>English</option><option value="it+en" %LITEN%>Italiano + inglese</option></select></div>
<div><label>Genere</label><select name="gender"><option value="f" %GF%>Femmina</option><option value="m" %GM%>Maschio</option></select></div></div>
</div><div class="card">
<div class="row"><div><label>Nanna dalle</label><input name="nstart" type="time" value="%NSTART%"></div>
<div><label>Sveglia alle</label><input name="nend" type="time" value="%NEND%"></div></div>
<label>Fuso orario (POSIX TZ)</label><input name="tz" value="%TZ%">
<div class="row"><div><label>Promemoria ogni (min, 0=off)</label><input name="remind" type="number" min="0" max="600" value="%REMIND%"></div>
<div><label>Pomodoro lavoro / pausa (min)</label><div class="row"><input name="pwork" type="number" min="5" max="90" value="%PWORK%"><input name="pbreak" type="number" min="1" max="30" value="%PBREAK%"></div></div></div>
</div><div class="card">
<label>Città per il meteo (es. Milano)</label><input name="city" value="%CITY%" maxlength="40">
<label>Link iCal privato del calendario (Google: Impostazioni &gt; il tuo calendario &gt; "Indirizzo segreto in formato iCal")</label>
<input name="ics" type="password" placeholder="%ICSMASK%"><small>Lascia vuoto per non cambiarlo, scrivi <b>-</b> per toglierlo.</small>
<label>Schermo a riposo</label><select name="wface"><option value="1" %WF1%>Quadrante orologio</option><option value="0" %WF0%>Solo luminosità ridotta</option></select>
<label>Aspetto di Pepita</label><select name="pixart"><option value="0" %PX0%>Realistica (luci OLED)</option><option value="1" %PX1%>Pixel art</option></select>
<div class="row"><div><label>Eventi stagionali</label><select name="events"><option value="1" %EV1%>Sì (Natale, Halloween, compleanni...)</option><option value="0" %EV0%>No</option></select></div>
<div><label>Il tuo compleanno (gg/mm)</label><input name="obday" value="%OBDAY%" placeholder="12/05" maxlength="5"></div></div>
</div>)HTML";

const char kPanelBody[] PROGMEM = R"HTML(
<h1 id="title">🐶 CavieBuddy</h1><div id="reply" class="card"></div>
<div class="card" id="stats"></div>
<h2>Andamento (ultimi giorni)</h2><svg id="chart" viewBox="0 0 600 180" preserveAspectRatio="none"></svg>
<small>■ <span style="color:#ff5c9a">felicità</span> ■ <span style="color:#ffd23c">fame</span>
■ <span style="color:#45d26b">energia</span> ■ <span style="color:#4aa8ff">igiene</span></small>
<h2>Agenda</h2><div class="card" id="lists">…</div>
<div class="card"><form id="addf"><div class="row"><select id="al"><option value="0">📝 Nota</option><option value="1">🛒 Spesa</option>
<option value="2">✅ Da fare</option><option value="3">⏰ Promemoria</option></select><input id="aw" type="datetime-local"></div>
<input id="at" placeholder="Testo" maxlength="90"><button>Aggiungi</button> <a href="/api/lists/export" style="color:#c9b6ff">Esporta testo</a></form></div>
<h2>Notifiche dal telefono</h2><div class="card"><small>Invia una richiesta <b>POST</b> a <b>http://%HOST%/api/notify</b>
(utente <b>admin</b> + la tua password) con i campi <b>app</b>, <b>title</b>, <b>text</b> (form o JSON).
Android: Tasker o MacroDroid (evento "Notifica ricevuta" → "Richiesta HTTP"). iPhone: Comandi Rapidi
(Automazione → "Ottieni contenuto dell'URL"). Dettagli nel README.</small></div>
<h2>Ricorda di te</h2><div class="card" id="facts"></div>
<form method="post" action="/forget" onsubmit="return confirm('Cancellare i ricordi?')"><button>Dimentica tutto</button></form>
<h2>Diario</h2><div class="card" id="diary">…</div>
<h2>Impostazioni</h2><form method="post" action="/save">%NETS%%COMMON%
<button>Salva</button></form>
<script>fetch('/scan').then(r=>r.json()).then(l=>{const d=document.getElementById('nets');
l.forEach(n=>{const o=document.createElement('option');o.value=n;d.appendChild(o)})})</script>
<h2>Aggiornamento firmware (OTA)</h2><div class="card"><form method="post" action="/update" enctype="multipart/form-data">
<input type="file" name="fw" accept=".bin"><button>Carica firmware.bin</button></form>
<small>Versione attuale: %FW%</small></div>
<script>
const EV={FEED:'🍖 pappa',PLAY:'🎾 gioco',PET:'💕 coccole',CHECK_IN:'💭 pensiero',BUTTON_PRESS:'👉',WALK:'🌳 passeggiata',BATH:'🛁 bagnetto',VOICE:'🎤 chiacchierata',GAME:'🏆 mini-gioco',POMODORO:'🍅 pomodoro',MORNING:'☀️ buongiorno',TRICK:'🐾 trucco',VET:'🩺 veterinario',WELCOME:'🏠 bentornato',GIFT:'🎁 regalo'};
const bar=(n,v,c)=>`${n} ${v}%<div class="bar"><i style="width:${v}%;background:${c}"></i></div>`;
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
fetch('/api/state').then(r=>r.json()).then(s=>{
document.getElementById('title').textContent=`🐶 ${s.name} · Lv.${s.level} ${s.stage}`;
document.getElementById('reply').innerHTML=`“${esc(s.reply)}”<br><small>${s.xp} XP · prossimo livello a ${s.next_xp} · età ${Math.floor(s.age_min/1440)} giorni</small>`;
document.getElementById('stats').innerHTML=bar('Felicità',s.happiness,'#ff5c9a')+bar('Sazietà',100-s.hunger,'#ffd23c')+bar('Energia',s.energy,'#45d26b')+bar('Igiene',s.hygiene,'#4aa8ff')+
bar('Legame',s.bond,'#9b6bff')+
`<small>🪙 ${s.coins} crocchette · serie ${s.streak} giorni · trucchi ${s.tricks}${s.sick?' · <b style="color:#f46">malata</b>':''}<br>${s.weather?('Meteo: '+esc(s.weather)+' · '):''}Calendario: ${esc(s.calendar)}<br>
Record: ${s.best_catch} palline · riflessi ${s.best_reflex_ms||'-'} ms</small>`;
document.getElementById('facts').innerHTML=s.facts.length?s.facts.map(f=>'♡ '+esc(f)).join('<br>'):'<small>Ancora nulla: parlale di te!</small>';});
const LN=['📝 Note','🛒 Spesa','✅ Da fare','⏰ Promemoria'];
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(b)}).then(loadLists)}
function loadLists(){fetch('/api/lists').then(r=>r.json()).then(d=>{let h='';for(let l=0;l<4;l++){const it=d.items.filter(i=>i.l==l);
h+=`<b>${LN[l]}</b> (${it.filter(i=>!i.d).length})<br>`+it.map(i=>`<div class="d"><label style="display:inline"><input type="checkbox" style="width:auto" ${i.d?'checked':''} onchange="post('/api/lists/toggle',{id:${i.id}})"> ${i.at?'<small>'+new Date(i.at*1000).toLocaleString('it-IT',{dateStyle:'short',timeStyle:'short'})+'</small> ':''}${esc(i.t).replace(/\n/g,', ')}</label> <a href="#" style="color:#f68" onclick="post('/api/lists/delete',{id:${i.id}});return false">✕</a></div>`).join('')+'<br>'}
document.getElementById('lists').innerHTML=h})}
loadLists();
document.getElementById('addf').onsubmit=e=>{e.preventDefault();const t=document.getElementById('at').value.trim();if(!t)return;
post('/api/lists/add',{list:document.getElementById('al').value,text:t,at:document.getElementById('aw').value});document.getElementById('at').value=''};
fetch('/api/diary').then(r=>r.json()).then(l=>{document.getElementById('diary').innerHTML=l.length?l.map(e=>
`<div class="d"><small>${new Date(e.t*1000).toLocaleString('it-IT')} · ${EV[e.ev]||e.ev}${e.ai?'':' · offline'}</small><br>${e.said?'<i>Tu: '+esc(e.said)+'</i><br>':''}<b>${esc(e.reply)}</b></div>`).join(''):'<small>Vuoto</small>'});
fetch('/api/stats').then(r=>r.text()).then(t=>{const rows=t.trim().split('\n').filter(x=>x).map(l=>l.split(',').map(Number)).slice(-288);
if(rows.length<2)return;const svg=document.getElementById('chart');const x=i=>i*600/(rows.length-1),y=v=>175-v*1.7;
[[2,'#ff5c9a',v=>v],[1,'#ffd23c',v=>100-v],[3,'#45d26b',v=>v],[4,'#4aa8ff',v=>v]].forEach(([c,col,f])=>{
const p=document.createElementNS('http://www.w3.org/2000/svg','polyline');p.setAttribute('fill','none');p.setAttribute('stroke',col);p.setAttribute('stroke-width','2');
p.setAttribute('points',rows.map((r,i)=>x(i).toFixed(1)+','+y(f(r[c])).toFixed(1)).join(' '));svg.appendChild(p)})});
</script></body></html>)HTML";

String hm(uint16_t m) {
  char b[6];
  snprintf(b, sizeof(b), "%02u:%02u", m / 60, m % 60);
  return b;
}

uint16_t parseHm(const String& s, uint16_t fallback) {
  int h, m;
  if (sscanf(s.c_str(), "%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return fallback;
  return h * 60 + m;
}

String htmlEsc(const String& s) {
  String o;
  o.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      default: o += c;
    }
  }
  return o;
}

// Card with the known Wi-Fi networks: the main one plus up to 4 more. The watch
// joins the strongest one in range. Empty password = unchanged.
String netsHtml(const Settings& s, bool setup) {
  String ss[kMaxWifi], pp[kMaxWifi];
  const int n = settings::wifiList(s, ss, pp);
  String h = F("<div class=\"card\"><b>Reti Wi-Fi</b><br><small>Puoi salvarne fino a 5 (casa, ufficio, "
               "hotspot del telefono...): l'orologio si collega da solo alla più forte che trova. "
               "Le password lasciate vuote restano invariate.</small><datalist id=\"nets\"></datalist>");
  for (int i = 0; i < kMaxWifi; ++i) {
    const String k = i == 0 ? String() : String(i);
    const bool known = i < n;
    h += "<div class=\"net\"><label>";
    h += i == 0 ? "Rete principale" : "Rete " + String(i + 1);
    h += "</label><input name=\"ssid" + k + "\" list=\"nets\" maxlength=\"32\" value=\"" +
         (known ? htmlEsc(ss[i]) : String()) + "\"";
    if (i == 0 && setup) h += " required";
    h += " placeholder=\"nome della rete\"><input name=\"pass" + k +
         "\" type=\"password\" maxlength=\"64\" style=\"margin-top:6px\" placeholder=\"";
    h += known ? (pp[i].length() ? "password (invariata)" : "rete aperta (nessuna password)") : "password";
    h += "\">";
    if (known && n > 1) h += "<label class=\"del\"><input type=\"checkbox\" name=\"del" + String(i) +
                            "\" value=\"1\"> rimuovi questa rete</label>";
    h += "</div>";
  }
  h += "</div>";
  return h;
}

String fill(String page, const Settings& s) {
  page.replace("%NETS%", netsHtml(s, gAp));
  page.replace("%COMMON%", FPSTR(kCommonFields));
  page.replace("%KEYMASK%", htmlEsc(settings::masked(s.apiKey)));
  page.replace("%STTMASK%", htmlEsc(settings::masked(s.sttKey)));
  page.replace("%ADMINMASK%", s.adminPass.length() ? "(invariata)" : "obbligatoria");
  page.replace("%NAME%", htmlEsc(s.petName));
  page.replace("%LIT%", s.language == "it" ? "selected" : "");
  page.replace("%LEN%", s.language == "en" ? "selected" : "");
  page.replace("%LITEN%", s.language == "it+en" ? "selected" : "");
  page.replace("%GF%", s.gender != "m" ? "selected" : "");
  page.replace("%GM%", s.gender == "m" ? "selected" : "");
  page.replace("%NSTART%", hm(s.nightStart));
  page.replace("%NEND%", hm(s.nightEnd));
  page.replace("%TZ%", htmlEsc(s.tz));
  page.replace("%REMIND%", String(s.reminderMin));
  page.replace("%PWORK%", String(s.pomoWorkMin));
  page.replace("%PBREAK%", String(s.pomoBreakMin));
  page.replace("%FW%", FW_VERSION);
  page.replace("%CITY%", htmlEsc(s.city));
  page.replace("%ICSMASK%", s.icsUrl.length() ? "(impostato)" : "https://calendar.google.com/...basic.ics");
  page.replace("%WF1%", s.watchFace ? "selected" : "");
  page.replace("%WF0%", s.watchFace ? "" : "selected");
  page.replace("%PX0%", s.pixelArt ? "" : "selected");
  page.replace("%PX1%", s.pixelArt ? "selected" : "");
  page.replace("%EV1%", s.events ? "selected" : "");
  page.replace("%EV0%", s.events ? "" : "selected");
  {
    char b[8] = "";
    if (s.ownerBDay) snprintf(b, sizeof(b), "%02u/%02u", s.ownerBDay, s.ownerBMonth);
    page.replace("%OBDAY%", b);
  }
  page.replace("%HOST%", WEB_HOSTNAME ".local");
  return page;
}

// AP mode is protected by WPA2; on the LAN everything needs the admin login.
bool authorized() {
  if (gAp) return true;
  const Settings s = settings::get();
  if (s.adminPass.length() < 6) {
    gServer->send(403, "text/plain",
                  "Pannello disattivato: imposta una password admin dal menu Configura dell'orologio.");
    return false;
  }
  if (!gServer->authenticate("admin", s.adminPass.c_str())) {
    gServer->requestAuthentication(BASIC_AUTH, "CavieBuddy");
    return false;
  }
  return true;
}

void handleRoot() {
  if (!authorized()) return;
  String page = FPSTR(kHead);
  page += gAp ? FPSTR(kSetupBody) : FPSTR(kPanelBody);
  gServer->send(200, "text/html; charset=utf-8", fill(page, settings::get()));
}

void handleSave() {
  if (!authorized()) return;
  Settings s = settings::get();
  auto arg = [](const char* k) {
    String v = gServer->arg(k);
    v.trim();
    return v;
  };
  if (gServer->hasArg("ssid")) {   // Wi-Fi list: rows ssid/pass, ssid1/pass1, ... del0..4
    String oldS[kMaxWifi], oldP[kMaxWifi], ss[kMaxWifi], pp[kMaxWifi];
    const int oldN = settings::wifiList(s, oldS, oldP);
    int n = 0;
    for (int i = 0; i < kMaxWifi; ++i) {
      const String k = i == 0 ? String() : String(i);
      const String id = arg(("ssid" + k).c_str()).substring(0, 32);
      if (id.isEmpty() || gServer->arg("del" + String(i)) == "1") continue;
      String pw = gServer->arg("pass" + k);   // passwords may contain spaces
      if (pw.isEmpty() && i < oldN && oldS[i] == id) pw = oldP[i];   // unchanged
      ss[n] = id;
      pp[n++] = pw;
    }
    if (n > 0) settings::setWifiList(s, ss, pp, n);   // never save an empty list
  }
  if (arg("key").length()) s.apiKey = arg("key");
  if (arg("stt").length()) s.sttKey = arg("stt");
  if (arg("admin").length() >= 6) s.adminPass = gServer->arg("admin");
  if (arg("name").length()) s.petName = arg("name").substring(0, 16);
  if (arg("lang").length()) s.language = arg("lang");
  if (arg("gender").length()) s.gender = arg("gender") == "m" ? "m" : "f";
  if (arg("tz").length()) s.tz = arg("tz");
  s.nightStart = parseHm(arg("nstart"), s.nightStart);
  s.nightEnd = parseHm(arg("nend"), s.nightEnd);
  if (gServer->hasArg("remind")) s.reminderMin = constrain(arg("remind").toInt(), 0, 600);
  if (gServer->hasArg("pwork")) s.pomoWorkMin = constrain(arg("pwork").toInt(), 5, 90);
  if (gServer->hasArg("pbreak")) s.pomoBreakMin = constrain(arg("pbreak").toInt(), 1, 30);
  bool weatherChanged = false, calChanged = false;
  if (gServer->hasArg("city") && arg("city") != s.city) {
    s.city = arg("city").substring(0, 40);
    s.lat = 0;  // geocode the new city
    s.lon = 0;
    weatherChanged = true;
  }
  if (arg("ics") == "-") {
    s.icsUrl = "";
    calChanged = true;
  } else if (arg("ics").length() > 10) {
    s.icsUrl = arg("ics");
    calChanged = true;
  }
  if (gServer->hasArg("wface")) s.watchFace = arg("wface") == "1";
  if (gServer->hasArg("pixart")) s.pixelArt = arg("pixart") == "1";
  if (gServer->hasArg("events")) s.events = arg("events") == "1";
  if (gServer->hasArg("obday")) {
    const String v = arg("obday");
    int d = 0, mo = 0;
    if (v.length() == 0) {
      s.ownerBDay = s.ownerBMonth = 0;
    } else if (sscanf(v.c_str(), "%d/%d", &d, &mo) == 2 && d >= 1 && d <= 31 && mo >= 1 && mo <= 12) {
      s.ownerBDay = (uint8_t)d;
      s.ownerBMonth = (uint8_t)mo;
    }
  }
  settings::save(s);
  if (weatherChanged) weather::requestRefresh();
  if (calChanged) cal::requestRefresh();
  Serial.println(F("[web] settings saved"));

  String page = FPSTR(kHead);
  if (gAp) {
    String ss[kMaxWifi], pp[kMaxWifi];
    const int n = settings::wifiList(s, ss, pp);
    String names;
    for (int i = 0; i < n; ++i) {
      if (i) names += i == n - 1 ? " o " : ", ";
      names += "<b>";
      names += htmlEsc(ss[i]);
      names += "</b>";
    }
    page += "<h1>Fatto! 🐾</h1><p>L'orologio ora si collega a " + names +
            ". Poi apri <b>http://" WEB_HOSTNAME ".local</b> (utente <b>admin</b>).</p>";
    gLeaveApAtMs = millis() + 3000;
  } else {
    page += "<h1>Salvato ✓</h1><p><a href='/' style='color:#c9b6ff'>Torna al pannello</a></p>";
  }
  page += "</body></html>";
  gServer->send(200, "text/html; charset=utf-8", page);
}

void handleState() {
  if (!authorized()) return;
  const PetState p = gPet.snapshot();
  const Settings s = settings::get();
  JsonDocument doc;
  const uint8_t lvl = levelForXp(p.xp);
  doc["name"] = s.petName;
  doc["level"] = lvl;
  doc["stage"] = stageName(stageForLevel(lvl));
  doc["xp"] = p.xp;
  doc["next_xp"] = xpForLevel(lvl + 1);
  doc["hunger"] = p.hunger;
  doc["happiness"] = p.happiness;
  doc["energy"] = p.energy;
  doc["hygiene"] = p.hygiene;
  doc["mood"] = moodToString(p.mood);
  doc["reply"] = p.last_reply;
  doc["age_min"] = p.age_minutes;
  doc["best_catch"] = p.best_catch;
  doc["best_reflex_ms"] = p.best_reflex_ms;
  doc["bond"] = p.bond;
  doc["sick"] = p.sick;
  doc["tricks"] = p.tricks_done;
  const progress::State pg = progress::get();
  doc["coins"] = pg.coins;
  doc["streak"] = pg.streak;
  const weather::Now w = weather::get();
  if (w.valid) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%s, %s %.0f°C", w.city, weather::skyName(w.sky, true), w.temp);
    doc["weather"] = buf;
  }
  doc["calendar"] = cal::status();
  JsonArray f = doc["facts"].to<JsonArray>();
  for (uint8_t i = 0; i < p.fact_count; ++i) f.add(p.facts[i]);
  String out;
  serializeJson(doc, out);
  gServer->send(200, "application/json", out);
}

// ---- Phone notifications: POST /api/notify (app, title, text) ---------------------------
void handleNotify() {
  if (!authorized()) return;
  String app = gServer->arg("app"), title = gServer->arg("title"), text = gServer->arg("text");
  const String body = gServer->arg("plain");
  if (app.isEmpty() && title.isEmpty() && text.isEmpty() && body.startsWith("{")) {
    JsonDocument d;
    if (!deserializeJson(d, body)) {
      app = d["app"] | "";
      title = d["title"] | "";
      text = d["text"] | "";
    }
  }
  app.trim();
  title.trim();
  text.trim();
  if (title.isEmpty() && text.isEmpty()) {
    gServer->send(400, "application/json", "{\"ok\":false,\"error\":\"title or text required\"}");
    return;
  }
  String msg;
  if (app.length()) msg = app + ": ";
  msg += title;
  if (title.length() && text.length()) msg += " - ";
  msg += text;
  gPet.notify(NoticeKind::Phone, Wish::None, msg.c_str());
  sfx::play(sfx::Id::Bark);
  Serial.printf("[web] phone notification (%u chars)\n", msg.length());
  gServer->send(200, "application/json", "{\"ok\":true}");
}

// ---- Notebook: lists for the panel ----------------------------------------------------
void listsAdd() {
  if (!authorized()) return;
  const int l = constrain((int)gServer->arg("list").toInt(), 0, 3);
  String text = gServer->arg("text");
  text.trim();
  time_t at = 0;
  String when = gServer->arg("at");  // "YYYY-MM-DDTHH:MM" from <input type=datetime-local>
  when.replace("T", " ");
  if (when.length() >= 16) at = intents::parseWhen(when.c_str());
  if ((assist::List)l == assist::List::Reminders && !at) {
    gServer->send(400, "text/plain", "reminder needs a date and time");
    return;
  }
  const int id = assist::add((assist::List)l, text.c_str(), at);
  gServer->send(id >= 0 ? 200 : 400, "application/json", String("{\"id\":") + id + "}");
}

void listsOp(bool (*op)(uint16_t)) {
  if (!authorized()) return;
  const bool ok = op((uint16_t)gServer->arg("id").toInt());
  gServer->send(ok ? 200 : 404, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

void handleScan() {
  String out = "[";
  const int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED) WiFi.scanNetworks(true);  // async; next request has results
  for (int i = 0; i < n; ++i) {
    if (WiFi.SSID(i).isEmpty() || out.indexOf("\"" + WiFi.SSID(i) + "\"") >= 0) continue;
    if (out.length() > 1) out += ',';
    JsonDocument d;
    d.set(WiFi.SSID(i));
    String q;
    serializeJson(d, q);
    out += q;
  }
  if (n >= 0) {
    WiFi.scanDelete();
    WiFi.scanNetworks(true);
  }
  gServer->send(200, "application/json", out + "]");
}

void handleUpdateDone() {
  if (!authorized()) return;
  const bool ok = gOta == 100 && !Update.hasError();
  gServer->send(200, "text/html; charset=utf-8",
                String(FPSTR(kHead)) + (ok ? "<h1>Aggiornato ✓</h1><p>Riavvio in corso…</p>"
                                           : "<h1>Errore</h1><p>" + String(Update.errorString()) + "</p>") +
                    "</body></html>");
  if (ok) {
    delay(500);  // web task only: let the response leave before rebooting
    ESP.restart();
  }
  gOta = -1;
}

void handleUpload() {
  HTTPUpload& up = gServer->upload();
  if (up.status == UPLOAD_FILE_START) {
    if (gAp ? false : !gServer->authenticate("admin", settings::get().adminPass.c_str())) return;
    Serial.printf("[ota] web upload: %s\n", up.filename.c_str());
    gOta = 0;
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!Update.isRunning()) return;
    if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
    gOta = min<int>(99, (int)(Update.progress() / 15000));  // ~1.5 MB image
  } else if (up.status == UPLOAD_FILE_END) {
    if (Update.isRunning() && Update.end(true)) {
      Serial.printf("[ota] %u bytes ok\n", up.totalSize);
      gOta = 100;
    } else {
      Update.printError(Serial);
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    gOta = -1;
  }
}

void handleNotFound() {
  if (gAp) {  // captive portal: every URL leads to the setup page
    gServer->sendHeader("Location", "http://192.168.4.1/", true);
    gServer->send(302, "text/plain", "");
    return;
  }
  gServer->send(404, "text/plain", "not found");
}

void startServer() {
  if (gServerStarted) return;
  gServerStarted = true;
  gServer->on("/", HTTP_GET, handleRoot);
  gServer->on("/save", HTTP_POST, handleSave);
  gServer->on("/api/state", HTTP_GET, handleState);
  gServer->on("/api/diary", HTTP_GET, [] {
    if (authorized()) gServer->send(200, "application/json", diary::tailJson(60));
  });
  gServer->on("/api/stats", HTTP_GET, [] {
    if (authorized()) gServer->send(200, "text/csv", diary::statsCsv());
  });
  gServer->on("/forget", HTTP_POST, [] {
    if (!authorized()) return;
    gPet.forgetFacts();
    gServer->sendHeader("Location", "/", true);
    gServer->send(303, "text/plain", "");
  });
  gServer->on("/scan", HTTP_GET, handleScan);
  gServer->on("/api/notify", HTTP_POST, handleNotify);
  gServer->on("/api/lists", HTTP_GET, [] {
    if (authorized()) gServer->send(200, "application/json", assist::toJson());
  });
  gServer->on("/api/lists/export", HTTP_GET, [] {
    if (authorized()) gServer->send(200, "text/plain; charset=utf-8", assist::exportText());
  });
  gServer->on("/api/lists/add", HTTP_POST, listsAdd);
  gServer->on("/api/lists/toggle", HTTP_POST, [] { listsOp(assist::toggle); });
  gServer->on("/api/lists/delete", HTTP_POST, [] { listsOp(assist::remove); });
  gServer->on("/api/lists/clear", HTTP_POST, [] {
    if (!authorized()) return;
    assist::clearDone((assist::List)constrain((int)gServer->arg("list").toInt(), 0, 3));
    gServer->send(200, "application/json", "{\"ok\":true}");
  });
  gServer->on("/update", HTTP_POST, handleUpdateDone, handleUpload);
  gServer->onNotFound(handleNotFound);
  const char* hdrs[] = {"Authorization"};
  gServer->collectHeaders(hdrs, 1);
  gServer->begin();
  Serial.println(F("[web] server started on port 80"));
}

void startAp() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char ssid[32], pass[12];
  snprintf(ssid, sizeof(ssid), AP_SSID_PREFIX "%02X%02X", mac[4], mac[5]);
  snprintf(pass, sizeof(pass), "%08lu", (unsigned long)(esp_random() % 100000000UL));
  xSemaphoreTake(gStrMutex, portMAX_DELAY);
  gApSsid = ssid;
  gApPass = pass;
  xSemaphoreGive(gStrMutex);
  gAp = true;
  WiFi.disconnect(false, false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(ssid, pass);
  delay(100);
  if (!gDns) gDns = new DNSServer();
  gDns->setErrorReplyCode(DNSReplyCode::NoError);
  gDns->start(53, "*", WiFi.softAPIP());
  WiFi.scanNetworks(true);
  startServer();
  Serial.printf("[web] setup access point '%s' -> http://%s\n", ssid,
                WiFi.softAPIP().toString().c_str());
}

void stopAp() {
  if (gDns) gDns->stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  gAp = false;
  Serial.println(F("[web] setup finished, access point closed"));
}

void startStationServices() {
  gStaServicesStarted = true;
  startServer();
  if (MDNS.begin(WEB_HOSTNAME)) MDNS.addService("http", "tcp", 80);
  const Settings s = settings::get();
  if (s.adminPass.length() >= 6) {
    ArduinoOTA.setHostname(WEB_HOSTNAME);
    ArduinoOTA.setPassword(s.adminPass.c_str());
    ArduinoOTA.setMdnsEnabled(false);  // MDNS already started above
    ArduinoOTA.onStart([] { gOta = 0; });
    ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
      gOta = total ? (int)(done * 100ULL / total) : 0;
    });
    ArduinoOTA.onEnd([] { gOta = 100; });
    ArduinoOTA.onError([](ota_error_t) { gOta = -1; });
    ArduinoOTA.begin();
    MDNS.enableArduino(3232, true);
  }
  Serial.printf("[web] panel: http://" WEB_HOSTNAME ".local  (http://%s)\n",
                WiFi.localIP().toString().c_str());
}

void taskMain(void*) {
  gServer = new WebServer(80);
  for (;;) {
    if (gReqAp && !gAp) {
      gReqAp = false;
      startAp();
    }
    if (gAp && gLeaveApAtMs && (int32_t)(millis() - gLeaveApAtMs) >= 0) {
      gLeaveApAtMs = 0;
      stopAp();
    }
    if (!gAp && gStaUp && !gStaServicesStarted) startStationServices();
    if (gAp && gDns) gDns->processNextRequest();
    if (gServerStarted) gServer->handleClient();
    if (gStaServicesStarted && !gAp) ArduinoOTA.handle();
    vTaskDelay(pdMS_TO_TICKS(gOta >= 0 ? 1 : 10));
  }
}

}  // namespace

bool begin(bool setup) {
  gStrMutex = xSemaphoreCreateMutex();
  gReqAp = setup;  // apMode() is true at once, so the AI task waits
  return xTaskCreatePinnedToCore(taskMain, "web", WEB_TASK_STACK, nullptr, WEB_TASK_PRIO, &gTask,
                                 WEB_TASK_CORE) == pdPASS;
}

void requestSetupMode() { gReqAp = true; }
void onStationUp() { gStaUp = true; }
bool apMode() { return gAp || gReqAp; }

String apSsid() {
  xSemaphoreTake(gStrMutex, portMAX_DELAY);
  String s = gApSsid;
  xSemaphoreGive(gStrMutex);
  return s;
}

String apPass() {
  xSemaphoreTake(gStrMutex, portMAX_DELAY);
  String s = gApPass;
  xSemaphoreGive(gStrMutex);
  return s;
}

String panelInfo() {
  if (gAp) return "setup portal http://192.168.4.1";
  if (!gStaServicesStarted) return "waiting for Wi-Fi";
  if (settings::get().adminPass.length() < 6) return "disabled (no admin password set)";
  return "http://" WEB_HOSTNAME ".local  (user admin)";
}

int otaProgress() { return gOta; }

}  // namespace portal
