#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>

WebServer server(80);
DNSServer dnsServer;
Preferences prefs;

struct Config {
  String role;           // "wearer" or "holder"
  String wifiSsid;
  String wifiPass;
  String apiBase;
  String wearerToken;    // preserved privately
  String holderToken;    // keyholder token
  String viewMode;       // "wearer", "keyholder", "lock" (data view)
  String lockId;         // for focused lock view
  bool handoverPending = false;
} cfg;

const unsigned long WIFI_TIMEOUT_MS = 15000;
const char* AP_SSID = "lockdash";
const char* AP_PASSWORD = "lockdash";
const IPAddress AP_IP(192, 168, 4, 1);
const IPAddress AP_GATEWAY(192, 168, 4, 1);
const IPAddress AP_SUBNET(255, 255, 255, 0);
bool setupAP = false;
String lastError;

void startSetupAP();
bool connectWiFi();
void sendJson(int code, JsonDocument& d);

String activeToken() { return cfg.role == "holder" ? cfg.holderToken : cfg.wearerToken; }

const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#0b1020">
<title>Chaster</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--text:#151922;--muted:#69707d;--line:#e2e5ea;--accent:#5268ee;--danger:#b42318;--success:#18794e;--field:#fff;--fieldBorder:#cfd4dc;--notice:#f7f8fa}
:root[data-theme="dark"]{color-scheme:dark;--bg:#0b1020;--card:#121a2b;--text:#eef2ff;--muted:#9aa7c0;--line:#26334b;--accent:#6478ff;--danger:#ff8f9b;--success:#65d6a2;--field:#0d1526;--fieldBorder:#34435f;--notice:#17233a}
@media (prefers-color-scheme:dark){:root:not([data-theme]){color-scheme:dark;--bg:#0b1020;--card:#121a2b;--text:#eef2ff;--muted:#9aa7c0;--line:#26334b;--accent:#6478ff;--danger:#ff8f9b;--success:#65d6a2;--field:#0d1526;--fieldBorder:#34435f;--notice:#17233a}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font-family:system-ui,-apple-system,Segoe UI,sans-serif}main{max-width:940px;margin:0 auto;padding:28px 16px 48px}
h1{margin:0 0 20px;font-size:30px;letter-spacing:-.03em}h2{margin:0 0 14px;font-size:18px}h3{font-size:14px;margin:18px 0 8px}.card{background:var(--card);border:1px solid var(--line);border-radius:18px;padding:20px;margin:14px 0;box-shadow:0 12px 30px rgba(0,0,0,.12)}
.hidden{display:none!important}.muted{color:var(--muted)}.small{font-size:13px}.label{display:block;font-size:13px;font-weight:600;margin:12px 0 6px}
input,select,button{width:100%;font:inherit;border-radius:10px;padding:11px 12px}input,select{background:var(--field);border:1px solid var(--fieldBorder);color:var(--text)}
button{border:1px solid var(--accent);background:linear-gradient(135deg,#7184ff,#5268ee);color:#fff;font-weight:650;cursor:pointer}button.secondary{background:var(--field);color:var(--text);border-color:var(--fieldBorder)}button.danger{background:var(--field);color:var(--danger);border-color:#e0b4b0}button:disabled{opacity:.55}
.roles{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}.roles button{background:var(--field);color:var(--text);border-color:var(--fieldBorder);padding:14px 8px}.roles button.selected{background:var(--accent);color:#fff;border-color:var(--accent)}
.row{display:grid;grid-template-columns:1fr auto;gap:8px}.row button{width:auto;min-width:90px}.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.statusline{display:flex;justify-content:space-between;align-items:center;border-bottom:1px solid var(--line);padding:12px 0}.statusline:last-child{border-bottom:0}.statusValue{font-weight:600;text-align:right}
.notice{background:var(--notice);border:1px solid var(--line);border-radius:9px;padding:11px;margin-top:12px;font-size:13px}.pill{display:inline-block;padding:4px 10px;border:1px solid var(--line);border-radius:999px;font-size:12px;margin:2px 6px 2px 0;background:var(--field)}
.success{color:var(--success)}.error{color:var(--danger)}.topline{display:flex;justify-content:space-between;align-items:center;gap:10px}.topline button{width:auto}
.list{display:grid;gap:10px}.lockItem{border:1px solid var(--line);border-radius:12px;padding:12px;background:var(--notice)}.lockItem h3{margin:0 0 6px;font-size:16px}
pre{white-space:pre-wrap;word-break:break-word;background:var(--notice);border:1px solid var(--line);border-radius:10px;padding:10px;max-height:260px;overflow:auto}
.footerActions{display:grid;grid-template-columns:1fr 1fr;gap:8px}
@media(max-width:560px){.grid2,.footerActions,.roles{grid-template-columns:1fr}.row{grid-template-columns:1fr}}
</style></head><body><main>
<h1>Chaster</h1>

<section id="setup" class="card hidden">
  <div class="topline"><h2>Setup</h2><button class="secondary" type="button" id="scanTop" onclick="scanWifi()">Scan Wi-Fi</button></div>
  <button id="settingsBack" type="button" class="secondary hidden" onclick="backToDash()" style="margin-bottom:10px">Back</button>
  <div id="apInfo" class="notice hidden">Setup network is active. Connect to <b>lockdash</b> (password <b>lockdash</b>) and open <b>192.168.4.1</b>.</div>
  <div id="handoverInfo" class="notice hidden">Handover setup: enter your Wi-Fi and your own Key Holder API token. Any previously stored wearer credentials remain private on this ESP32 and are not requested or displayed.</div>
  <p id="wifiInfo" class="muted small"></p>

  <label class="label">Appearance</label>
  <select id="themeSelect" onchange="setTheme(this.value)"><option value="dark">Dark</option><option value="light">Light</option><option value="system">System</option></select>

  <div id="roleSection"><h3>Role</h3>
    <div class="roles">
      <button type="button" id="roleWearer" onclick="chooseRole('wearer')">Wearer</button>
      <button type="button" id="roleHolder" onclick="chooseRole('holder')">Key Holder</button>
    </div>
    <p id="roleText" class="muted small"></p>
  </div>

  <div id="fields" class="hidden">
    <h3>Wi-Fi</h3>
    <div class="row"><select id="ssid"><option value="">Select network</option></select><button type="button" id="scanBtn" onclick="scanWifi()">Scan</button></div>
    <label class="label">Or enter SSID</label>
    <input id="ssidManual" autocomplete="off" placeholder="Network name">
    <label class="label">Wi-Fi password</label>
    <input id="wpass" type="password" autocomplete="off" placeholder="Leave blank to keep saved password">

    <div id="keyFields">
      <h3>Chaster API</h3>
      <label class="label">API Base URL</label><input id="base" placeholder="https://api.chaster.app">
      <div id="wearerFields">
        <label class="label">Wearer developer token (Bearer)</label>
        <input id="wtoken" type="password" autocomplete="off" placeholder="Enter wearer token">
      </div>
      <div id="holderField" class="hidden">
        <label class="label">Key Holder developer token (Bearer)</label>
        <input id="htoken" type="password" autocomplete="off" placeholder="Enter keyholder token">
      </div>
      <label class="label">Dashboard view</label>
      <select id="viewMode"><option value="wearer">My locks (wearer)</option><option value="keyholder">Keyholding locks</option><option value="lock">Focused lock ID</option></select>
      <label class="label">Focused Lock ID (for "Focused lock ID" view)</label><input id="lockId" placeholder="Lock ID">
    </div>
      <div id="keyLockedNotice" class="notice hidden">API tokens are configured and locked. They are never shown here. Use <b>Clear credentials</b> to erase them before entering new tokens.</div>
    <p class="muted small">Token scopes depend on view/actions (profile/locks/keyholding read & write as needed). The active token for this device mode is used for API calls.</p>
    <button type="button" id="saveBtn" onclick="saveConfig()" style="margin-top:14px">Save and Connect</button>
    <div id="setupMsg" class="notice hidden"></div>
  </div>
</section>

<section id="dash" class="hidden">
  <div class="card">
    <div class="mode" id="modeName">Wearer Mode</div>
    <div class="timeLabel">Time Passed</div>
    <div class="time" id="timePassed">--</div>
    <div class="timeLabel">Time Left</div>
    <div class="time" id="time">--</div>
    <div id="status" class="small muted">Connecting</div>
  </div>

  <div class="card">
    <div class="statusline"><span class="muted">Lock</span><span class="statusValue" id="lockTitle">--</span></div>
    <div class="statusline"><span class="muted">Session status</span><span class="statusValue" id="lockStatusVal">--</span></div>
    <div class="statusline"><span class="muted">Frozen</span><span class="statusValue" id="frozenVal">--</span></div>
    <div class="statusline"><span class="muted">End date</span><span class="statusValue" id="endVal">--</span></div>
    <div class="statusline"><span class="muted">Keyholder</span><span class="statusValue" id="keyholderVal">--</span></div>
    <div class="statusline"><span class="muted">Lock ID</span><span class="statusValue" id="lockIdVal">--</span></div>
  </div>

  <div class="card">
    <h2>Locks</h2>
    <div id="locks" class="list"></div>
    <div id="noLocks" class="muted small hidden">No locks found for this view.</div>
  </div>

  <div class="card">
    <h2>Change Duration</h2>
    <label class="label">Selected Lock ID</label>
    <input id="actionLockId" placeholder="Lock ID">
    <label class="label">Change</label>
    <select id="durationOp">
      <option value="add">Add time</option>
      <option value="sub">Subtract time</option>
    </select>
    <div class="row" style="margin-top:10px">
      <input id="durationAmount" type="number" min="1" step="1" value="1" inputmode="numeric">
      <select id="durationUnit" style="width:auto;min-width:130px">
        <option value="60">Minutes</option>
        <option value="3600" selected>Hours</option>
        <option value="86400">Days</option>
        <option value="604800">Weeks</option>
      </select>
    </div>
    <label class="label">Reason <span class="muted">(required)</span></label>
    <input id="durationReason" maxlength="49" required placeholder="Enter a reason for this change">
    <button type="button" onclick="changeDuration()" id="durationBtn" style="margin-top:12px">Change Duration</button>
    <div class="grid2" style="margin-top:10px"><button type="button" class="secondary" onclick="doFreeze(true)">Freeze</button><button type="button" class="secondary" onclick="doFreeze(false)">Unfreeze</button></div>
    <div id="subNote" class="notice hidden"></div>
    <div id="msg" class="notice hidden"></div>
  </div>

  <div id="handoverCard" class="card hidden">
    <h2>Hand Over</h2>
    <p class="muted small">Preserve previously stored wearer credentials privately, clear this Wi-Fi connection and any saved keyholder token/view settings, and let the keyholder configure their own Wi-Fi and Key Holder token.</p>
    <button type="button" class="danger" onclick="handover()">Hand Over to Keyholder</button>
  </div>

  <div class="card footerActions">
    <button type="button" class="secondary" onclick="showSettings()">Settings</button>
    <button type="button" id="clearCredentialsBtn" class="danger" onclick="clearCfg()">Clear credentials</button>
  </div>

  <div class="card"><h2>Details</h2><details><summary class="muted small">Raw session info</summary><pre id="raw"></pre></details></div>
</section>
</main>
<script>
const $=id=>document.getElementById(id);
let selectedRole='';
let currentLocks=[];
let selectedLockId='';
let timePassedSec=null;
let timeLeftSec=null;
let timerBaseMs=0;
function applyTheme(theme){const root=document.documentElement;if(theme==='light'||theme==='dark')root.setAttribute('data-theme',theme);else root.removeAttribute('data-theme');localStorage.setItem('chaster-theme',theme);$('themeSelect').value=theme}
function setTheme(t){applyTheme(t)} function initTheme(){applyTheme(localStorage.getItem('chaster-theme')||'dark')}
async function jsonFetch(url,opts){const r=await fetch(url,opts);const t=await r.text();let d;try{d=JSON.parse(t)}catch(e){throw new Error('Invalid response')}if(!r.ok)throw new Error(d.error||('HTTP '+r.status));return d}
function esc(s){return String(s==null?'':s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
function fmtSec(v){if(v===null||v===undefined||v==='')return '--';const n=Number(v);if(!Number.isFinite(n))return String(v);const s=Math.max(0,Math.floor(n));const d=Math.floor(s/86400),h=Math.floor((s%86400)/3600),m=Math.floor((s%3600)/60),sec=s%60;return `${d}d ${h}h ${m}m ${sec}s`}
function parseDateMs(v){if(!v) return null; const t=Date.parse(v); return Number.isFinite(t)?t:null;}
function renderTimeCounters(){const now=Date.now();const elapsed=Math.max(0,Math.floor((now-timerBaseMs)/1000));$('timePassed').textContent=timePassedSec==null?'--':fmtSec(timePassedSec+elapsed);$('time').textContent=timeLeftSec==null?'--':fmtSec(Math.max(0,timeLeftSec-elapsed));}

function chooseRole(role){
  if(window.handoverPending)role='holder';
  if(window.roleLocked&&role!==selectedRole)return;
  selectedRole=role;
  ['wearer','holder'].forEach(r=>{const b=$('role'+r.charAt(0).toUpperCase()+r.slice(1)); if(b) b.classList.toggle('selected',r===role);});
  $('fields').classList.remove('hidden');
  $('holderField').classList.toggle('hidden',role!=='holder');
  $('roleSection').classList.toggle('hidden',!!window.roleLocked||!!window.handoverPending);
  $('wearerFields').classList.toggle('hidden',!!window.handoverPending||(!!window.roleLocked&&role==='holder'));
  $('handoverInfo').classList.toggle('hidden',!window.handoverPending);
  $('roleText').textContent=window.handoverPending?'Key Holder handover setup: enter your Wi-Fi and your own Key Holder token. Wearer credentials remain private.':role==='holder'?'Key Holder mode is locked.':'Wearer mode uses your wearer credentials.';
}
function setMode(role){
  selectedRole=role;
  document.body.classList.toggle('holder-mode',role==='holder');
  $('handoverCard').classList.toggle('hidden',role!=='wearer');
  $('clearCredentialsBtn').classList.toggle('hidden',role==='holder');
  $('modeName').textContent=role==='holder'?'Key Holder Mode':'Wearer Mode';
  const holder=role==='holder';
  $('durationOp').value='add';
  $('durationOp').querySelector('option[value="sub"]').disabled=!holder;
  $('subNote').textContent='Subtract time is only available in Key Holder mode.';
  $('subNote').classList.toggle('hidden',holder);
}

async function scanWifi(){['scanBtn','scanTop'].forEach(id=>{const b=$(id);if(b)b.disabled=true});try{const x=await jsonFetch('/api/scan');const s=$('ssid');s.innerHTML='<option value="">Select network</option>';(x.networks||[]).forEach(n=>{const o=document.createElement('option');o.value=n.ssid;o.textContent=n.ssid+' ('+n.rssi+' dBm)';s.appendChild(o)});s.onchange=()=>{if(s.value)$('ssidManual').value=s.value};$('setupMsg').textContent=(x.networks||[]).length?`Found ${x.networks.length} network(s).`:'No networks found.';$('setupMsg').classList.remove('hidden')}catch(e){$('setupMsg').textContent='Scan failed: '+e.message;$('setupMsg').classList.remove('hidden')}finally{['scanBtn','scanTop'].forEach(id=>{const b=$(id);if(b)b.disabled=false})}}
function getSsid(){return $('ssid').value||$('ssidManual').value.trim()}
async function saveConfig(){
  if(!selectedRole){alert('Choose a role first.');return}
  if(window.roleLocked){selectedRole=window.savedRole||selectedRole}
  const ssid=getSsid(); if(!ssid){alert('Choose or enter a Wi-Fi network.');return}
  const b=$('saveBtn'); b.disabled=true; b.textContent='Saving...';
  try{
    const payload={role:window.handoverPending?'holder':selectedRole,ssid,wifiPass:$('wpass').value,base:$('base').value,wearerToken:window.handoverPending?'':$('wtoken').value,holderToken:$('htoken').value,viewMode:$('viewMode').value,lockId:$('lockId').value};
    const x=await jsonFetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)});
    if(x.ok===false)throw new Error(x.error||'Save failed');
    $('setupMsg').textContent='Saved. Connecting...';$('setupMsg').classList.remove('hidden'); setTimeout(load,1200);
  }catch(e){alert(e.message)}finally{b.disabled=false;b.textContent='Save and Connect'}
}

async function load(){
  try{
    const x=await jsonFetch('/api/status');
    $('apInfo').classList.toggle('hidden',!x.setupAP);
    if(!x.configured){
      window.handoverPending=!!x.handoverPending; window.roleLocked=window.handoverPending; window.savedRole=window.handoverPending?'holder':''; window.credentialsLocked=false;
      ['Wearer','Holder'].forEach(r=>{const el=$('role'+r); if(el) el.disabled=window.handoverPending;});
      $('keyFields').classList.remove('hidden'); $('keyLockedNotice').classList.add('hidden');
      $('setup').classList.remove('hidden'); $('dash').classList.add('hidden'); $('settingsBack').classList.add('hidden');
      $('wifiInfo').textContent=window.handoverPending?'Enter your Wi-Fi and Key Holder token to finish handover.':(x.setupAP?'Setup AP active.':(x.ssid?'Saved Wi-Fi: '+x.ssid:'Enter your Wi-Fi and Chaster credentials.'));
      $('ssidManual').value=x.ssid||''; $('base').value=x.base||'https://api.chaster.app'; $('viewMode').value=x.viewMode||'wearer'; $('lockId').value=x.lockId||'';
      if(window.handoverPending){selectedRole='holder';chooseRole('holder');$('roleWearer').disabled=true;$('roleHolder').disabled=true;$('holderField').classList.remove('hidden');}
      else $('handoverInfo').classList.add('hidden');
      return;
    }
    window.handoverPending=!!x.handoverPending; window.savedRole=x.role||''; window.roleLocked=!!window.savedRole; window.credentialsLocked=true;
    setMode(x.role||'wearer');
    $('setup').classList.add('hidden'); $('dash').classList.remove('hidden'); $('settingsBack').classList.add('hidden');
    refresh();
  }catch(e){$('setup').classList.remove('hidden');$('dash').classList.add('hidden');$('apInfo').classList.remove('hidden');$('wifiInfo').textContent='Unable to contact ESP32. Open 192.168.4.1 if needed.'}
}

function renderSelectedLock(){
  const lock=currentLocks.find(l=> (l._id||l.id||'')===selectedLockId) || currentLocks[0] || null;
  if(!lock){$('lockTitle').textContent='--';$('lockIdVal').textContent='--';$('lockStatusVal').textContent='--';$('frozenVal').textContent='--';$('endVal').textContent='--';$('keyholderVal').textContent='--';timePassedSec=null;timeLeftSec=null;renderTimeCounters();return;}
  selectedLockId=lock._id||lock.id||selectedLockId||'';
  $('actionLockId').value=selectedLockId;
  $('lockTitle').textContent=lock.title||'(untitled)';
  $('lockIdVal').textContent=selectedLockId||'--';
  $('lockStatusVal').textContent=lock.status||'--';
  $('frozenVal').textContent=(lock.isFrozen?'yes':'no');
  $('endVal').textContent=lock.endDate||lock.expectedEndDate||'--';
  $('keyholderVal').textContent=(lock.keyholder&&(lock.keyholder.username||lock.keyholder.name))||'--';
  const start=parseDateMs(lock.startDate);
  const end=parseDateMs(lock.endDate||lock.expectedEndDate);
  const now=Date.now();
  timePassedSec = start!=null ? Math.max(0, Math.floor((now-start)/1000)) : null;
  timeLeftSec = end!=null ? Math.max(0, Math.floor((end-now)/1000)) : null;
  timerBaseMs = Date.now();
  renderTimeCounters();
}
function renderLocks(arr){currentLocks=Array.isArray(arr)?arr:[];const root=$('locks');root.innerHTML='';if(!currentLocks.length){$('noLocks').classList.remove('hidden');selectedLockId='';renderSelectedLock();return}$('noLocks').classList.add('hidden');if(!selectedLockId || !currentLocks.find(l=> (l._id||l.id||'')===selectedLockId)){selectedLockId=currentLocks[0]._id||currentLocks[0].id||'';}currentLocks.forEach(l=>{const id=l._id||l.id||'';const title=l.title||'(untitled)';const status=l.status||'unknown';const frozen=l.isFrozen?'yes':'no';const end=l.endDate||'';const kh=(l.keyholder&&(l.keyholder.username||l.keyholder.name))||'';const sh=(l.sharedLock&&l.sharedLock.name)||'';const el=document.createElement('div');el.className='lockItem';el.innerHTML=`<h3>${esc(title)}</h3><div><span class="pill">${esc(status)}</span><span class="pill">frozen: ${esc(frozen)}</span></div><div class="small muted" style="margin-top:6px"><div><b>ID:</b> <code>${esc(id)}</code></div>${end?`<div><b>End:</b> ${esc(end)}</div>`:''}${kh?`<div><b>Keyholder:</b> ${esc(kh)}</div>`:''}${sh?`<div><b>Shared lock:</b> ${esc(sh)}</div>`:''}</div><button class="secondary" style="margin-top:8px" onclick="selectLock('${esc(id)}')">Use for actions</button>`;root.appendChild(el)});renderSelectedLock();}
function selectLock(id){selectedLockId=id;renderSelectedLock();msg('Selected lock '+id,false)}

async function refresh(){try{const x=await jsonFetch('/api/status');if(x.ok===false){$('status').textContent=x.error||'Error';$('status').className='small error';renderLocks([]);$('raw').textContent=JSON.stringify(x,null,2);return}$('status').textContent='Connected';$('status').className='small success';setMode(x.role||selectedRole||'wearer');const locks=x.locks||[]; renderLocks(locks);$('raw').textContent=JSON.stringify(x.raw||x,null,2).slice(0,6000)}catch(e){$('status').textContent=e.message;$('status').className='small error'}}

async function showSettings(){
  try{
    const x=await jsonFetch('/api/config');
    $('dash').classList.add('hidden'); $('setup').classList.remove('hidden'); $('settingsBack').classList.remove('hidden');
    $('apInfo').classList.toggle('hidden',!x.setupAP); window.handoverPending=!!x.handoverPending; selectedRole=x.role||''; window.savedRole=selectedRole; window.roleLocked=!!selectedRole; window.credentialsLocked=!!x.configured;
    if(selectedRole)chooseRole(selectedRole); initTheme();
    ['Wearer','Holder'].forEach(r=>{const el=$('role'+r); if(el) el.disabled=window.roleLocked;});
    $('keyFields').classList.toggle('hidden',window.credentialsLocked); $('keyLockedNotice').classList.toggle('hidden',!window.credentialsLocked);
    $('roleSection').classList.toggle('hidden',!!window.roleLocked||!!window.handoverPending);
    $('wearerFields').classList.toggle('hidden',selectedRole==='holder'||!!window.handoverPending);
    $('holderField').classList.toggle('hidden',selectedRole!=='holder');
    $('ssidManual').value=x.ssid||''; $('base').value=x.base||'https://api.chaster.app'; $('viewMode').value=x.viewMode||'wearer'; $('lockId').value=x.lockId||''; $('wtoken').value=''; $('htoken').value=''; $('wpass').value='';
  }catch(e){alert(e.message)}
}
function backToDash(){$('settingsBack').classList.add('hidden');$('setup').classList.add('hidden');$('dash').classList.remove('hidden');load()}
function msg(t,bad){const m=$('msg');m.textContent=t;m.className='notice '+(bad?'error':'success');m.classList.remove('hidden')}
async function doFreeze(isFrozen){const lockId=$('actionLockId').value.trim();if(!lockId){msg('Enter/select a lock ID',true);return}if(!confirm((isFrozen?'Freeze':'Unfreeze')+' lock '+lockId+'?'))return;try{const x=await jsonFetch('/api/action',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({action:'freeze',lockId,isFrozen:!!isFrozen})});if(x.ok===false)throw new Error(x.error||'Failed');msg('Request sent.',false);setTimeout(refresh,800)}catch(e){msg(e.message,true)}}
async function changeDuration(){const lockId=$('actionLockId').value.trim();const op=$('durationOp').value;const amount=Math.max(1,Math.floor(Number($('durationAmount').value)||0));const unit=Math.max(1,Math.floor(Number($('durationUnit').value)||3600));const reason=$('durationReason').value.trim();if(!lockId){msg('Enter/select a lock ID',true);return}if(amount<1){msg('Enter a duration of at least 1.',true);return}if(op==='sub'&&selectedRole!=='holder'){msg('Subtract time is only available in Key Holder mode.',true);return}if(!reason){msg('A reason is required.',true);$('durationReason').focus();return}if(reason.length>49){msg('Reason must be 49 characters or fewer.',true);return}const delta=(op==='add'?1:-1)*amount*unit;if(!confirm((op==='add'?'Add ':'Subtract ')+amount+' '+($('durationUnit').selectedOptions[0]?.text||'unit(s)')+'?\nReason: '+reason))return;$('durationBtn').disabled=true;try{const x=await jsonFetch('/api/action',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({action:'update_time',lockId,duration:Math.trunc(delta)})});if(x.ok===false)throw new Error(x.error||'Failed');msg('Request sent.',false);$('durationReason').value='';setTimeout(refresh,800)}catch(e){msg(e.message,true)}finally{$('durationBtn').disabled=false}}
async function handover(){if(!confirm('Hand over this ESP32? Previously stored wearer credentials will remain private. Wi-Fi settings, any saved keyholder token, and view settings will be cleared.'))return;try{await jsonFetch('/api/handover',{method:'POST'});$('dash').classList.add('hidden');$('setup').classList.remove('hidden');$('wifiInfo').textContent='Handover enabled. Connect to the lockdash setup Wi-Fi and configure your own network and Key Holder token.';setTimeout(load,700)}catch(e){alert(e.message)}}
async function clearCfg(){if(!confirm('Erase saved credentials and configuration? (Saved Wi-Fi may be kept.)'))return;try{await jsonFetch('/api/clear',{method:'POST'});location.href='http://192.168.4.1/'}catch(e){alert(e.message)}}
initTheme();window.addEventListener('load',load);setInterval(()=>{if(!$('dash').classList.contains('hidden'))renderTimeCounters()},1000);setInterval(()=>{if(!$('dash').classList.contains('hidden'))refresh()},30000);
</script></body></html>
)HTML";

void loadConfig(){
  cfg=Config();
  if(!prefs.begin("chaster", true))return;
  cfg.role=prefs.getString("role","");
  cfg.wifiSsid=prefs.getString("ssid","");
  cfg.wifiPass=prefs.getString("wpass","");
  cfg.apiBase=prefs.getString("base","https://api.chaster.app");
  cfg.wearerToken=prefs.getString("wtoken","");
  cfg.holderToken=prefs.getString("htoken","");
  cfg.viewMode=prefs.getString("mode","wearer");
  cfg.lockId=prefs.getString("lock","");
  cfg.handoverPending=prefs.getBool("handover",false);
  // migration from previous schema
  if(!cfg.wearerToken.length() && !cfg.holderToken.length() && prefs.isKey("token")){
    cfg.wearerToken=prefs.getString("token",""); cfg.role="wearer";
  }
  prefs.end();
  cfg.apiBase.trim(); if(cfg.apiBase.endsWith("/")) cfg.apiBase.remove(cfg.apiBase.length()-1); if(!cfg.apiBase.length()) cfg.apiBase="https://api.chaster.app";
  if(cfg.viewMode!="wearer" && cfg.viewMode!="keyholder" && cfg.viewMode!="lock") cfg.viewMode="wearer";
  if(cfg.role!="wearer" && cfg.role!="holder") cfg.role = cfg.wearerToken.length()?"wearer":"";
}

void sendJson(int code,JsonDocument& d){String out;serializeJson(d,out);server.sendHeader("Cache-Control","no-store");server.send(code,"application/json",out);}

bool apiRequest(const String& method,const String& path,const String& bodyJson,String& out,int& codeOut){
  String tok=activeToken();
  if(WiFi.status()!=WL_CONNECTED){lastError="Wi-Fi is not connected";codeOut=-1;return false;}
  if(!tok.length()){lastError="Developer token not configured";codeOut=-1;return false;}
  WiFiClientSecure client; client.setInsecure(); client.setTimeout(15000);
  HTTPClient http; http.setTimeout(15000);
  String url=cfg.apiBase+path;
  if(!http.begin(client,url)){lastError="HTTPS begin failed";codeOut=-1;return false;}
  http.addHeader("Authorization","Bearer "+tok);
  http.addHeader("Accept","application/json");
  if(bodyJson.length()) http.addHeader("Content-Type","application/json");
  if(method=="GET") codeOut=http.GET();
  else if(method=="POST") codeOut=http.POST(bodyJson);
  else {http.end(); lastError="Unsupported method"; return false;}
  if(codeOut>0){out=http.getString(); http.end(); return codeOut>=200&&codeOut<300;} else {lastError=http.errorToString(codeOut); http.end(); return false;}
}

void handleStatus(){
  JsonDocument d; bool configured=!cfg.handoverPending && cfg.role.length()>0 && activeToken().length()>0 && cfg.wifiSsid.length()>0;
  d["configured"]=configured; d["handoverPending"]=cfg.handoverPending; d["role"]=cfg.role; d["ssid"]=cfg.wifiSsid; d["setupAP"]=setupAP; d["base"]=cfg.apiBase; d["viewMode"]=cfg.viewMode; d["lockId"]=cfg.lockId;
  if(!configured){sendJson(200,d);return;}

  JsonDocument raw; String out; int code=0;
  if(apiRequest("GET","/auth/profile","",out,code)){
    JsonDocument p; if(!deserializeJson(p,out)){ raw["profile"]=p; d["profile"]=p; }
  }
  JsonArray locks=d["locks"].to<JsonArray>();
  bool ok=true; String err;
  if(cfg.viewMode=="lock"){
    if(!cfg.lockId.length()){ d["ok"]=false; d["error"]="Focused lock view requires a Lock ID."; sendJson(200,d); return; }
    if(apiRequest("GET", "/locks/"+cfg.lockId, "", out, code)){
      JsonDocument l; if(!deserializeJson(l,out)) { locks.add(l.as<JsonVariant>()); raw["lock"]=l; } else { ok=false; err="Invalid lock JSON"; }
    } else { ok=false; err=lastError.length()?lastError:(String("HTTP ")+code+" "+out.substring(0,200)); }
  } else if(cfg.viewMode=="keyholder"){
    if(apiRequest("POST","/keyholding/locks/search","{\"status\":\"locked\"}",out,code)){
      JsonDocument r; if(!deserializeJson(r,out)){
        raw["keyholding"]=r;
        if(r.is<JsonArray>()) { for(JsonVariant v: r.as<JsonArray>()) locks.add(v); }
        else if(r.is<JsonObject>()){
          for(const char* k : {"locks","results","data"}){ if(r[k].is<JsonArray>()){ for(JsonVariant v: r[k].as<JsonArray>()) locks.add(v); break; } }
        }
      } else { ok=false; err="Invalid keyholding locks JSON"; }
    } else { ok=false; err=lastError.length()?lastError:(String("HTTP ")+code+" "+out.substring(0,200)); }
  } else {
    if(apiRequest("GET","/locks?status=active","",out,code)){
      JsonDocument r; if(!deserializeJson(r,out)){
        raw["locks"]=r;
        if(r.is<JsonArray>()) { for(JsonVariant v: r.as<JsonArray>()) locks.add(v); }
        else if(r.is<JsonObject>()){
          for(const char* k : {"results","locks","data"}){ if(r[k].is<JsonArray>()){ for(JsonVariant v: r[k].as<JsonArray>()) locks.add(v); break; } }
        }
      } else { ok=false; err="Invalid locks JSON"; }
    } else { ok=false; err=lastError.length()?lastError:(String("HTTP ")+code+" "+out.substring(0,200)); }
  }
  d["ok"]=ok; if(!ok) d["error"]=err; d["raw"]=raw; sendJson(200,d);
}

void handleConfigGet(){
  JsonDocument d; d["role"]=cfg.role; d["ssid"]=cfg.wifiSsid; d["base"]=cfg.apiBase; d["viewMode"]=cfg.viewMode; d["lockId"]=cfg.lockId;
  d["configured"]=!cfg.handoverPending && cfg.role.length()>0 && activeToken().length()>0 && cfg.wifiSsid.length()>0;
  d["handoverPending"]=cfg.handoverPending; d["setupAP"]=setupAP; sendJson(200,d);
}

void handleConfigPost(){
  JsonDocument in; if(deserializeJson(in,server.arg("plain"))){server.send(400,"application/json","{\"ok\":false,\"error\":\"Invalid JSON\"}");return;}
  String role=in["role"]|""; String ssid=in["ssid"]|""; String wpass=in["wifiPass"]|""; String base=in["base"]|"https://api.chaster.app"; String wtoken=in["wearerToken"]|""; String htoken=in["holderToken"]|""; String viewMode=in["viewMode"]|"wearer"; String lockId=in["lockId"]|"";
  if(role!="wearer"&&role!="holder"){server.send(400,"application/json","{\"ok\":false,\"error\":\"Invalid role\"}");return;}
  base.trim(); if(base.endsWith("/")) base.remove(base.length()-1); if(!base.length()) base="https://api.chaster.app";
  if(viewMode!="wearer" && viewMode!="keyholder" && viewMode!="lock") viewMode="wearer";

  if(cfg.handoverPending){
    if(role!="holder"||!ssid.length()||!htoken.length()){server.send(400,"application/json","{\"ok\":false,\"error\":\"Handover setup requires Wi-Fi and a Key Holder token.\"}");return;}
    prefs.begin("chaster",false);
    prefs.putString("role","holder"); prefs.putString("ssid",ssid); if(wpass.length()) prefs.putString("wpass",wpass); prefs.putString("base",base); prefs.putString("htoken",htoken); prefs.putString("mode",viewMode); prefs.putString("lock",lockId); prefs.putBool("handover",false);
    prefs.end(); loadConfig();
    if(!connectWiFi()){server.send(200,"application/json","{\"ok\":false,\"error\":\"Saved, but Wi-Fi connection failed. Setup network remains available.\"}");return;}
    server.send(200,"application/json","{\"ok\":true}"); return;
  }

  if(cfg.role.length() && role!=cfg.role){server.send(409,"application/json","{\"ok\":false,\"error\":\"Role is locked. Use Clear credentials before changing role.\"}");return;}
  if(cfg.wearerToken.length() && wtoken.length()){server.send(409,"application/json","{\"ok\":false,\"error\":\"Wearer token is locked. Use Clear credentials before changing it.\"}");return;}
  if(cfg.holderToken.length() && htoken.length()){server.send(409,"application/json","{\"ok\":false,\"error\":\"Key Holder token is locked. Use Clear credentials before changing it.\"}");return;}

  if(!ssid.length()) ssid=cfg.wifiSsid; if(!ssid.length()){server.send(400,"application/json","{\"ok\":false,\"error\":\"Wi-Fi SSID is required\"}");return;}
  String effW = wtoken.length()?wtoken:cfg.wearerToken; String effH = htoken.length()?htoken:cfg.holderToken;
  if(role=="wearer" && !effW.length()){server.send(400,"application/json","{\"ok\":false,\"error\":\"Wearer token is required\"}");return;}
  if(role=="holder" && !effH.length()){server.send(400,"application/json","{\"ok\":false,\"error\":\"Key Holder token is required\"}");return;}
  if(!wpass.length() && cfg.wifiSsid!=ssid){server.send(400,"application/json","{\"ok\":false,\"error\":\"Wi-Fi password is required for a new network\"}");return;}

  prefs.begin("chaster",false);
  prefs.putString("role",role); prefs.putString("ssid",ssid); if(wpass.length()) prefs.putString("wpass",wpass); prefs.putString("base",base); prefs.putString("mode",viewMode); prefs.putString("lock",lockId);
  if(wtoken.length()) prefs.putString("wtoken",wtoken);
  if(htoken.length()) prefs.putString("htoken",htoken);
  prefs.end(); loadConfig();
  if(!connectWiFi()){server.send(200,"application/json","{\"ok\":false,\"error\":\"Saved, but Wi-Fi connection failed. Setup network remains available.\"}");return;}
  server.send(200,"application/json","{\"ok\":true}");
}

void handleScan(){int n=WiFi.scanNetworks(false,true); JsonDocument d; JsonArray a=d["networks"].to<JsonArray>(); for(int i=0;i<n;i++){JsonObject o=a.add<JsonObject>(); o["ssid"]=WiFi.SSID(i); o["rssi"]=WiFi.RSSI(i);} WiFi.scanDelete(); sendJson(200,d);} 

void handleHandover(){
  if(cfg.role!="wearer" || !cfg.wearerToken.length()){
    server.send(409,"application/json","{\"ok\":false,\"error\":\"Hand Over is available after wearer setup.\"}"); return;
  }
  prefs.begin("chaster",false);
  prefs.putString("role","holder"); prefs.remove("ssid"); prefs.remove("wpass"); prefs.remove("htoken"); prefs.remove("mode"); prefs.remove("lock"); prefs.putBool("handover",true);
  prefs.end();
  cfg.role="holder"; cfg.wifiSsid=""; cfg.wifiPass=""; cfg.holderToken=""; cfg.viewMode="keyholder"; cfg.lockId=""; cfg.handoverPending=true;
  server.send(200,"application/json","{\"ok\":true,\"handoverPending\":true}");
  delay(150); WiFi.disconnect(false,false); startSetupAP();
}

void handleClear(){
  prefs.begin("chaster",false);
  String savedSsid=prefs.getString("ssid",""); String savedPass=prefs.getString("wpass","");
  prefs.clear();
  if(savedSsid.length()) prefs.putString("ssid",savedSsid); if(savedPass.length()) prefs.putString("wpass",savedPass);
  prefs.end(); loadConfig(); startSetupAP();
  server.send(200,"application/json","{\"ok\":true}");
}

void handleAction(){
  JsonDocument in; if(deserializeJson(in,server.arg("plain"))){server.send(400,"application/json","{\"ok\":false,\"error\":\"Invalid JSON\"}");return;}
  String action=in["action"]|""; String lockId=in["lockId"]|""; String out; int code=0; bool ok=false;
  if(!lockId.length()){server.send(400,"application/json","{\"ok\":false,\"error\":\"lockId required\"}");return;}
  if(action=="freeze"){ bool isFrozen=in["isFrozen"]|false; JsonDocument b; b["isFrozen"]=isFrozen; String body; serializeJson(b,body); ok=apiRequest("POST", "/locks/"+lockId+"/freeze", body, out, code); }
  else if(action=="update_time"){ long duration=in["duration"]|0; if(duration==0){server.send(400,"application/json","{\"ok\":false,\"error\":\"non-zero duration required\"}");return;} JsonDocument b; b["duration"]=(long long)duration; String body; serializeJson(b,body); ok=apiRequest("POST", "/locks/"+lockId+"/update-time", body, out, code); }
  else {server.send(400,"application/json","{\"ok\":false,\"error\":\"Unknown action\"}");return;}
  JsonDocument d; d["ok"]=ok; if(!ok){d["error"]=lastError.length()?lastError:(String("HTTP ")+code); if(out.length()) d["detail"]=out.substring(0,1200);} else if(out.length()){JsonDocument r; if(!deserializeJson(r,out)) d["result"]=r;} sendJson(200,d);
}

void captive(){server.sendHeader("Location","http://192.168.4.1/",true);server.send(302,"text/plain","");}
void noContent(){server.send(204,"text/plain","");}
void stopSetupAP(){dnsServer.stop(); WiFi.softAPdisconnect(true); setupAP=false; WiFi.mode(WIFI_STA);} 
void startSetupAP(){WiFi.mode(WIFI_AP_STA); WiFi.softAPConfig(AP_IP,AP_GATEWAY,AP_SUBNET); if(!setupAP){if(WiFi.softAP(AP_SSID,AP_PASSWORD)){setupAP=true;Serial.println("Setup AP ready at 192.168.4.1");}else Serial.println("Setup AP failed");} if(!dnsServer.start(53,"*",AP_IP)) Serial.println("DNS failed");}
bool connectWiFi(){ if(!cfg.wifiSsid.length()) return false; WiFi.mode(WIFI_AP_STA); if(WiFi.status()==WL_CONNECTED){ if(WiFi.SSID()==cfg.wifiSsid){stopSetupAP(); return true;} WiFi.disconnect(false,false); delay(50);} WiFi.begin(cfg.wifiSsid.c_str(),cfg.wifiPass.c_str()); unsigned long start=millis(); while(WiFi.status()!=WL_CONNECTED && millis()-start<WIFI_TIMEOUT_MS){dnsServer.processNextRequest(); server.handleClient(); delay(50);} if(WiFi.status()==WL_CONNECTED){stopSetupAP(); Serial.print("Wi-Fi connected: "); Serial.println(WiFi.localIP()); return true;} Serial.println("Wi-Fi connection failed"); startSetupAP(); return false; }
void maintainWiFi(){ static unsigned long lastAttempt=0; if(!cfg.wifiSsid.length()) return; if(WiFi.status()==WL_CONNECTED) return; if(millis()-lastAttempt<10000) return; lastAttempt=millis(); WiFi.mode(WIFI_AP_STA); WiFi.begin(cfg.wifiSsid.c_str(),cfg.wifiPass.c_str()); }

void setup(){
  Serial.begin(115200); delay(300); loadConfig(); WiFi.mode(WIFI_AP_STA); startSetupAP();
  server.on("/",HTTP_GET,[](){server.send(200,"text/html",INDEX_HTML);});
  server.on("/favicon.ico",HTTP_GET,noContent); server.on("/robots.txt",HTTP_GET,noContent);
  server.on("/generate_204",HTTP_GET,captive); server.on("/hotspot-detect.html",HTTP_GET,captive); server.on("/connecttest.txt",HTTP_GET,captive);
  server.on("/api/status",HTTP_GET,handleStatus); server.on("/api/config",HTTP_GET,handleConfigGet); server.on("/api/config",HTTP_POST,handleConfigPost);
  server.on("/api/scan",HTTP_GET,handleScan); server.on("/api/handover",HTTP_POST,handleHandover); server.on("/api/clear",HTTP_POST,handleClear); server.on("/api/action",HTTP_POST,handleAction);
  server.onNotFound(captive);
  if(!cfg.handoverPending && cfg.role.length() && activeToken().length() && cfg.wifiSsid.length()) connectWiFi();
  server.begin(); Serial.println("HTTP server started");
}
void loop(){dnsServer.processNextRequest(); server.handleClient(); maintainWiFi(); delay(2);}

