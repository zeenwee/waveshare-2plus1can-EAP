const { chromium } = require('playwright');
const assert = require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path'),zlib=require('node:zlib');

const DARWIN_SANDBOX_ARGS = [
  '--single-process',
  '--no-zygote',
  '--disable-crash-reporter',
  '--disable-crashpad',
  '--disable-features=NetworkService,NetworkServiceInProcess',
];

function launchBrowser() {
  const options = { headless: true };
  if (process.platform === 'darwin') options.args = DARWIN_SANDBOX_ARGS;
  if (process.env.T2CAN_BROWSER_EXECUTABLE) {
    options.executablePath = process.env.T2CAN_BROWSER_EXECUTABLE;
  }
  return chromium.launch(options);
}

// Shared artifact fixtures: every suite executes the editable source and the
// exact gzip bytes served by the firmware, without importing historical tests.
function dashboardArtifacts(root, sourceOnly=false) {
  const artifacts=[{label:'source',html:fs.readFileSync(path.join(root,'dashboard_source.html'),'utf8')}];
  if(!sourceOnly){
    const header=fs.readFileSync(path.join(root,'index_html.h'),'utf8');
    const data=header.match(/INDEX_HTML_GZ\[\][^{]*\{([\s\S]*?)\};/)[1];
    artifacts.push({label:'embedded',html:zlib.gunzipSync(Buffer.from(data.match(/0x[\da-f]+/gi).map(x=>parseInt(x,16)))).toString()});
  }
  return artifacts;
}
// Older suites use this map to serve firmware font assets.
function dashboardFonts() {
  return Object.create(null);
}

function monitorSystemFonts(page) {
  const requests = [];
  page.on('request', request => {
    if (request.resourceType() === 'font') requests.push(request.url());
  });
  return async () => {
    const faceCount = await page.evaluate(async () => {
      await document.fonts.ready;
      return document.fonts.size;
    });
    assert.equal(faceCount, 0, 'Dashboard must use installed system fonts');
    assert.deepEqual(requests, [], 'Dashboard must not request font assets');
  };
}
module.exports = { launchBrowser, dashboardArtifacts, dashboardFonts, monitorSystemFonts };
