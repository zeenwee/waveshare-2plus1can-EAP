// Exercise the real Wi-Fi editor with stubbed HTTP and DOM elements.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const html = fs.readFileSync(path.join(__dirname, '..', 'dashboard_source.html'), 'utf8');
const fetchStatus = html.slice(html.indexOf('async function fetchWifi()'), html.indexOf('function utf8Bytes('));
const editor = html.slice(html.indexOf('let wifiReadSequence='), html.indexOf('function renderSta('));
const bindings = html.slice(html.indexOf("$('wifiBootWindowMinutes').oninput"), html.indexOf("function ", html.indexOf("$('setupWifiWindow').ontoggle")));

const controls = new Map();
function $(id) {
  if (!controls.has(id)) controls.set(id, {value:'', checked:false, focus(){}, appendChild(child){child.parentElement=this;}});
  return controls.get(id);
}
const requests = [];
let read = async () => ({bootWindowMinutes:10, bootWindowRemainingSec:550, ssid:'saved'});
let write = async url => ({ok:true, bootWindowMinutes:Number(url.split('=').pop())});
const api = new Function('$','jget','featurePostJson', "let wifiDirty=true;function renderSta(){}\n" + fetchStatus + editor +
  'return {fetchWifi, editWifiWindow, saveWifiWindow, mountWifiWindow};')($, () => read(), url => {requests.push(url);return write(url);});

(async () => {
  assert.match(bindings, /wifiWindowSave'\)\.onclick=saveWifiWindow/);
  assert.doesNotMatch(bindings, /wifiBootWindowMinutes'\)\.onchange=/);
  assert.match(html, /<details id="setupWifiWindow">/);
  const minutes = $('wifiBootWindowMinutes'), always = $('wifiWindowUnlimited');
  $('wifiSsid').value='draft'; $('wifiPassword').value='draft password';
  await api.fetchWifi();
  assert.equal(minutes.value, '10');
  for (const invalid of ['', '0', '241', '1.5']) {
    minutes.value=invalid; api.editWifiWindow(); await api.saveWifiWindow();
    assert.equal(requests.length, 0);
    assert.match($('wifiWindowFeedback').textContent, /1–240/);
  }
  minutes.value='17'; api.editWifiWindow(); await api.fetchWifi();
  assert.equal(minutes.value,'17');
  api.mountWifiWindow('setupWifiWindowSlot');
  api.mountWifiWindow('wirelessWifiWindowSlot');
  assert.equal(minutes.value,'17');
  await api.saveWifiWindow();
  assert.deepEqual(requests,['/api/wifi/boot-window?minutes=17']);
  assert.equal($('wifiWindowSave').disabled,true);
  assert.equal($('wifiSsid').value,'draft');
  assert.equal($('wifiPassword').value,'draft password');

  let finishRead;
  read = () => new Promise(resolve => {finishRead=resolve;});
  const oldRead=api.fetchWifi();
  always.checked=true; api.editWifiWindow(); await api.saveWifiWindow();
  finishRead({bootWindowMinutes:17}); await oldRead;
  assert.equal(always.checked,true);
  assert.equal(minutes.disabled,true);
  assert.equal(requests.at(-1),'/api/wifi/boot-window?minutes=0');

  always.checked=false; minutes.value='240'; api.editWifiWindow();
  write=async () => {throw Error('offline');};
  await api.saveWifiWindow();
  assert.equal(minutes.value,'240');
  assert.equal($('wifiWindowSave').disabled,false);
  assert.match($('wifiWindowFeedback').textContent,/草稿已保留/);
  console.log('Wi-Fi window editor OK');
})().catch(err => {console.error(err);process.exitCode=1;});
