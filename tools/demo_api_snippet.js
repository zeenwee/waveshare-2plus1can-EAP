(()=>{
  const send=value=>Promise.resolve(new Response(JSON.stringify(value),{status:200,headers:{'Content-Type':'application/json'}}));
  const query=new URLSearchParams(location.search),requestedModel=Number(query.get('previewModel'));
  // No ?previewModel= means first boot: the firmware shows the profile
  // setup sheet in this exact state, so the demo must too.
  const setupMode=!([1,2,3,4,5,6].includes(requestedModel));
  const model=setupMode?1:requestedModel;
  const requestedTopology=Number(query.get('previewTopology'));
  const topology=[1,6].includes(model)?1:([3,4].includes(requestedTopology)?requestedTopology:2);
  // A board without an MCP2515 owns a single TWAI and can only run the
  // single-bus Party topology. This is a board property, not a vehicle one,
  // so it is requested explicitly and then forces topology 4.
  const partyOnlyBoard=query.get('previewPartyOnlyBoard')==='1'||topology===4;
  const turn=topology===3?0:model===4&&Number(query.get('previewTurn'))!==1?2:1;
  // No AP state selector: the firmware has no such control, so the demo does
  // not fake one. The offline preview always starts with AP off.
  let ap='OFF';
let demoNapt=true;
const demoWifiBootMs=Date.now();
let demoWifiMinutes=10;
function demoWifiWindow(){
  const remaining=Math.max(0,Math.ceil((demoWifiMinutes*60000-(Date.now()-demoWifiBootMs))/1000));
  return {bootWindowMinutes:demoWifiMinutes,bootWindowUnlimited:demoWifiMinutes===0,
    bootWindowRemainingSec:remaining,wifiRadioClosed:demoWifiMinutes>0&&remaining===0,wifiRadioClosing:false};
}
  let dasState={OFF:0,AUTOSTEER:3,NOA:5}[ap],apActive=ap!=='OFF',noaActive=ap==='NOA';
  const topologyName={1:'Party + VH',2:'Body + Chassis',3:'Party + Chassis',4:'PARTY ONLY'}[topology];
  const canA=topology===4?'ABSENT':topology===2?'BODY':'PARTY',canB=topology===1?'VH':topology===4?'PARTY':'CHASSIS';
  // Party-only carries the Party wire on CAN B: torque NAG works, everything
  // that needs Body CAN or a Chassis-like CAN B does not.
  const nagTorqueSupported=topology!==2,nagTsl9Supported=topology!==3&&topology!==4,nagSupported=nagTorqueSupported||nagTsl9Supported,advancedEapSupported=topology!==3&&topology!==4,pedalMapSupported=topology!==3&&topology!==4;
  window.__t2PreviewState={model,topology,turn,ap,partyOnlyBoard};
  const driverMonitoring={enabled:true,supported:true,active:apActive};
  const visionControl={requestDisabled:false,bus:0,supported:true,bodySupported:model!==1&&topology===2,busSupported:true,busSelectorVisible:model!==1,labEnabled:true,apActive,apFresh:true,stockValid:true,stockBit:1,rxAgeMs:24,rxCount:1240,gateOpen:false,txOk:0,txFail:0,state:'OFF'};
  const country={countrySupported:true,countryMode:0,mapMode:0,countryGateOpen:false};
  const nag={enabled:false,ignoreApState:false,method:nagTorqueSupported?0:1,tsl9Sequence:0,pauseAtZeroSpeed:false,mode:7,humanVariant:1,hoRatePct:50,burstMs:300,pauseMs:2000,targetId:0x488,apStateId:0x399,steeringId:0x370,torque:[]};
    const nagStats={torque:0.03,ho:0,injNm:apActive?-0.22:0,injHo:apActive?1:0,rx:90222,txOk:89687,txFail:0,lastTxAgeMs:apActive?15:13900,maxTxGapMs:40,apActive,canAState:0,dasStateValid:true,dasState,dasAgeMs:15,sessionTxOk:18697,lastSkip:'NONE',lastSkipAgeMs:999999,skipDisabled:0,skipBootDelay:0,skipWarmup:0,skipSelfFrame:0,skipHandsOn:0,skipApInvalid:0,skipApInactive:0,skipDecision:0,skipStopped:0,skipSpeedStale:0,skipApAborting:1,skipDriverTorque:2,blockFreshMask:0,blockEpoch:0,blockMutex:0,blockMcpNotReady:0,sendError:0,lastTxBlock:'NONE',lastTxBlockAgeMs:999999,vehicleSpeedValid:true,vehicleSpeedKph:71.2,vehicleSpeedFresh:true,stoppedGate:false,stopCarrierActive:false,humanPhase:apActive?'PEAK':'WAIT',humanMotion:'DRIVING',humanEventType:'HUMAN',humanEventCount:31,humanDirection:-1,humanOutputNm:apActive?-0.22:0,humanCarrier:false,humanSessionAgeMs:18500};
  const scroll={supported:topology!==4,routeName:topology===2?'BODY':canB,enabled:false,nagTsl9Selected:nag.enabled&&nag.method===1,sequenceName:nag.enabled&&nag.method===1?'V8.2 +1 / 0 / -1 / 0':'UP / DOWN',intervalSeconds:30,visualRepeatSeconds:2,visualWarningActive:false,visualWarningEpoch:0,warningRemainingMs:0,mux1Rx:1240,physicalDeferrals:0,txUpOk:0,txDownOk:0,txFail:0,lastTxAgeMs:999999,lastTxValue:0};
  const profile={setupMode,migrationNotice:false,profile:model,topology,turn,topologyName,canA,canB,nagSupported,nagTorqueSupported,nagTsl9Supported,advancedEapSupported,euUnlockSupported:topology!==4,pedalMapSupported,apDriveProfileSupported:pedalMapSupported,partyOnlyBoard,singleCanToggleAvailable:!partyOnlyBoard};
  const features={lab:true,s3xy:true,doorCancel:false,bannedSupported:![1,6].includes(model)&&topology!==4,banned:false,tlsscRestoreSupported:topology!==4,tlsscRestore:false,pedalMapSupported,apDriveProfileSupported:pedalMapSupported,apDriveProfile:false,apDriveProfileRegenRaw:10,singleCanToggleAvailable:!partyOnlyBoard};
  const s3xy={bluetoothEnabled:true,bleInitialized:true,autoEnabled:true,pairedCount:2,connectedCount:2,maxDevices:3,devices:[{id:1,name:'Driver Button',address:'AA:BB:CC:DD:EE:FF',state:'READY',connected:true,secure:true,subscribed:true,autoConnect:true,rssi:-48,notifyCount:27,singleAction:'left_blinker',doubleAction:'right_blinker',longAction:'noa_cancel'}],ulcTxOk:0,ulcTxFail:0,ulcAccepted:0,ulcBlocked:0,ulcLastDir:0};
  const r79={fixedPolicy:true,txState:apActive?'ACTIVE':'SUSPENDED',txReason:apActive?'AP engaged':'AP OFF',gearName:'D',dasStateValid:true,dasState,txOk:42118,txFail:0,lastTxValid:true,lastTxAgeMs:apActive?12:13900,transport:'CAN B · '+canB,periodic:'20 Hz',smartMode:1,bit18Mode:1,bit18ModeName:'FORCE 0',runtimeState:apActive?'ACTIVE':'SUSPENDED',stockTemplateValid:true,stockMux1Rx:90222,fastAttempts:42118,fastTxOk:42118,fastTxFail:0,periodicTxOk:48069,periodicTxFail:0,quietArm:12,quietFire:12,quietGuardSkip:0};
  const homeFast={nag:{torque:.03,apActive,canAState:0},blink:{dasState,dasStateValid:true,displayState:dasState,displayStateValid:true,canReinitializing:false,enabled:true,noaSessionStateName:noaActive?'READY':'INACTIVE'},summon:{canState:1,canStateName:'RUNNING'},cantraffic:{mcpTrafficSeen:true,mcpTrafficOnline:true,mcpTrafficAgeMs:18,twaiTrafficSeen:true,twaiTrafficOnline:true,twaiTrafficAgeMs:22},r79};
  const homeSlow={blink:{enabled:true,delayMs:300},summon:{tlssc:false},s3xy,r79,lab3f8:{alcMode:0}};
  window.__t2PreviewSetAp=next=>{
    if(!['OFF','AUTOSTEER','NOA'].includes(next))return;
    ap=next;dasState={OFF:0,AUTOSTEER:3,NOA:5}[ap];apActive=ap!=='OFF';noaActive=ap==='NOA';
    window.__t2PreviewState.ap=ap;
    Object.assign(nagStats,{apActive,dasState,injNm:apActive?-0.22:0,injHo:apActive?1:0,lastTxAgeMs:apActive?15:13900,humanPhase:apActive?'PEAK':'WAIT',humanOutputNm:apActive?-0.22:0});
    Object.assign(r79,{txState:apActive?'ACTIVE':'SUSPENDED',txReason:apActive?'AP engaged':'AP OFF',dasState,lastTxAgeMs:apActive?12:13900,runtimeState:apActive?'ACTIVE':'SUSPENDED'});
    driverMonitoring.active=driverMonitoring.enabled&&apActive;
    Object.assign(visionControl,{apActive,gateOpen:visionControl.requestDisabled&&apActive,state:!visionControl.requestDisabled?'OFF':apActive?'READY':'WAIT_AP'});
    homeFast.nag.apActive=apActive;
    Object.assign(homeFast.blink,{dasState,displayState:dasState,noaSessionStateName:noaActive?'READY':'INACTIVE'});
  };

  const preheatSupported=model!==6&&(model===1?topology===1:topology===2);
  const preheat={"ok":true,"supported":false,"enabled":false,"targetC":40,"targetReached":false,"active":false,"blocked":false,"blockedReason":"DISABLED","evalAgeMs":25,"batteryWarm":false,"txOk":0,"txFail":0,"lastReason":0,"sourceSeen":true,"skipNoSource":0,"tripId":"0x082","srcRaw":"01 50 C1 13 FF 03 FF 0B","srcAgeMs":25,"srcEnergiesValid":true,"srcRouteBits":1,"energyCacheValid":true,"lastTxRaw":"","packSeen":true,"packTempMinC":21.5,"packTempMaxC":22.5,"packTempAvgC":22,"bmsSeen":true,"bmsPreconditionAllowed":true,"bmsHeatingWorthwhile":true,"bmsKeepWarmRequest":false,"coolantSeen":true,"coolantFlowLpm":12.4,"heatingSeen":true,"statorFrontSeen":true,"statorFrontAgeMs":25,"statorHeatFrontKw":0,"statorRearSeen":true,"statorRearAgeMs":25,"statorHeatRearKw":0,"statorHeatKw":0,"heatingActive":false,"autoOffReason":"NONE","ptAvgSeen":true,"ptAvgAgeMs":25,"ptPackAvgC":22,"ptMaxPackSeen":true,"ptMaxPackAgeMs":25,"ptMaxPackC":22.5,"ptFlowReqSeen":true,"ptFlowReqAgeMs":25,"ptFlowReqLpm":12.4,"ptCellTargetSeen":true,"ptCellTargetAgeMs":25,"ptCellTargetC":40,"ptHpPowerSeen":true,"ptHpPowerAgeMs":25,"ptHpPowerW":0,"ptPumpSeen":true,"ptPumpAgeMs":25,"ptPumpRpm":0,"ptAmbientSeen":true,"ptAmbientAgeMs":25,"ptAmbientC":12.5,"ptHeatLimitSeen":true,"ptHeatLimitAgeMs":25,"ptHeatLimitKw":8,"echoCount":0,"latUs":0,"lastTxAgeMs":25,"maxTxGapMs":0,"autoOffCount":0,"lastSkipReason":"DISABLED","skipDisabled":0,"skipUnsupported":0,"skipBootDelay":0,"skipWarmup":0,"skipBusSilent":0,"skipNoTripId":0,"carConflict":0,"replyTx":0,"replyFail":0,"replyLatLastMs":0,"replyLatMaxMs":0,"heatDrops":0,"heatDropsNearCar":0,"thVitalsAgeMs":25,"thPumpBatRpm":1800,"thPumpPtRpm":1900,"thFanRpm":500,"thModeAgeMs":25,"thValveMode":1,"thHpReq":0,"thSysAgeMs":25,"thHeatPump":true,"thInletsAgeMs":25,"thBatInletC":24,"thPtInletC":31,"thFlowsAgeMs":25,"thFlowBatLpm":12.4,"thFlowPtLpm":13.2,"thPcsAgeMs":25,"thDcdcC":30,"thChargerC":28,"thInvFrontAgeMs":25,"thInvFrontC":35,"thInvRearAgeMs":25,"thInvRearC":37,"thApAgeMs":25,"thApC":43,"thInfoAgeMs":25,"thInfoC":38,"replyBreaker":false};
  preheat.supported=preheatSupported;
  features.preheatSupported=preheatSupported;features.preheat=false;profile.preheatSupported=preheatSupported;
  const preheatRefresh=()=>{preheat.active=preheat.enabled&&preheatSupported;preheat.heatingActive=preheat.active;preheat.blockedReason=preheat.enabled?'NONE':'DISABLED';preheat.statorHeatFrontKw=preheat.active?3.6:0;preheat.statorHeatRearKw=preheat.active?3.6:0;preheat.statorHeatKw=preheat.active?7.2:0;preheat.ptHpPowerW=preheat.active?7200:0;preheat.lastTxRaw=preheat.active?'AB 50 C8 13 FF 03 8E 14':'';};
  const isa={enabled:false,supported:true,active:false};
  const continuous={enabled:false,method:model===3||model===5?1:2,supported:![1,6].includes(model)&&topology!==4,effectiveEnabled:false,state:'DISABLED',supportReason:'Simulated vehicle capabilities',blockedReason:'NONE',attempts:0,txOk:0,txFail:0};
  const fsd={ok:true,supported:![1,6].includes(model)&&[2,3].includes(topology),labEnabled:true,enableEcho:false,enableValue:1,enableOriginal:0,enableAgeMs:25,enableRx:1240,enableTxOk:0,enableTxFail:0,profileEcho:false,profileValue:1,profileOriginal:1,profileAgeMs:25,profileRx:1200,profileTxOk:0,profileTxFail:0,pauseOnAp:false,apBlocked:false};
  const ulc={ok:true,alcMode:0,lab3f8AlcMode:0,autoLaneChangeEnabled:false,uiAutoLaneChangeEnabled:false,uiAutoLaneChangeBus:0,ulcNoConfirmEnabled:false,ulcNoConfirmTiming:0,ulcOffHighwayMode:255,ulcBlindMode:255,gateOpen:false,txOk:0,txFail:0};
  const summon={ok:true,tlssc:false,tlsscHighwayGateEnabled:false,tlsscBlockInNoa:false,tlsscInjectedActive:false,sessionActive:false,canState:1,canStateName:'RUNNING',gearState:1,gearRaw:1,gearName:'P',txOk:0,txFail:0,rx280:200,rx921:1000,rx1016:300,apActive};
  const blink={...homeFast.blink,enabled:true,delayMs:300,seen249:true,cksumSelfTest:true,realRaw:'40 A6 00 30 40 00 71 9E',visualDebugRx:1240,alcValid:true,alcState:8,activeTurn:0,behaviorType:0,autoRetryCount:0,visualFresh:true,visualAgeMs:20,autoRemainMs:0,autoRetryInMs:0,noaStabilizationSeconds:10,cancelPauseSeconds:20};
  const r79ap={ok:true,enabled:false,mode:0,delaySeconds:2,allowManualDriving:false};
  const genericConfig={ok:true,enabled:false,supported:true};
  const nativeSetAp=window.__t2PreviewSetAp;
  window.__t2PreviewSetAp=next=>{nativeSetAp(next);Object.assign(blink,homeFast.blink);summon.apActive=apActive;fsd.apBlocked=fsd.pauseOnAp&&apActive;};
  window.__t2DemoRequests=[];

  window.XMLHttpRequest=class {constructor(){this.upload={};}open(){}setRequestHeader(){}send(){throw new Error('Firmware upload is unavailable in the offline demo');}abort(){}};
  window.fetch=async(input,init={})=>{
    const raw=typeof input==='string'?input:input.url;
    const u=new URL(raw,location.href);const routePath=u.pathname.replace(/^\/[A-Za-z]:/,'');
    window.__t2DemoRequests.push({path:routePath,query:u.search,method:init.method||'GET'});
    if(window.__t2DemoRequests.length>250)window.__t2DemoRequests.shift();
    const path=routePath,params=u.searchParams;
    const update=state=>{for(const [key,value] of params){state[key]=value==='true'?true:value==='false'?false:/^-?\d+(\.\d+)?$/.test(value)?Number(value):value;}return state;};

    if(path==='/api/features/preheat'){
      const enabled=params.get('enabled')==='1';if(enabled&&!preheatSupported)return new Response(JSON.stringify({ok:false,error:'Unsupported profile'}),{status:409});
      features.preheat=enabled;return send({...features,ok:true});
    }
    if(path==='/api/preheat/stats'||path==='/api/preheat/set'){
      if(path.endsWith('/set')){
        if(!preheatSupported)return new Response(JSON.stringify({ok:false,error:'Unsupported profile'}),{status:409});
        if(params.has('targetC')){const value=Number(params.get('targetC'));if(!Number.isFinite(value)||value<20||value>50)return new Response(JSON.stringify({error:'Invalid target'}),{status:400});preheat.targetC=value;}
        if(params.has('enabled'))preheat.enabled=params.get('enabled')==='1';
      }
      preheatRefresh();return send(preheat);
    }
    if(path==='/api/features/lab')return new Response(JSON.stringify({ok:false,error:'Not found'}),{status:404});
    if(path==='/api/profile/select'){
      const url=new URL(location.href);url.searchParams.set('previewModel',params.get('profile'));url.searchParams.set('previewTopology',params.get('topology'));url.searchParams.set('previewTurn',params.get('turn'));if(partyOnlyBoard)url.searchParams.set('previewPartyOnlyBoard','1');setTimeout(()=>location.assign(url.href),200);return send({ok:true,rebooting:true});
    }
    if(path.startsWith('/api/features/')&&path!=='/api/features/status'){
      const key={'s3xy':'s3xy','banned':'banned','door-cancel':'doorCancel','ap-drive-profile':'apDriveProfile','tlssc-restore':'tlsscRestore'}[path.split('/').pop()];
      if(key&&params.has('enabled'))features[key]=params.get('enabled')==='1';
      if(params.has('regen'))features.apDriveProfileRegenRaw=Number(params.get('regen'));
      fsd.labEnabled=features.lab;if(!features.lab){fsd.profileEcho=fsd.pauseOnAp=false;}
      return send({...features,ok:true});
    }
    if(path==='/api/isa-suppression/config'){if(params.has('enabled'))isa.enabled=params.get('enabled')==='1';return send(isa);}
    if(path==='/api/continuous-ap/config'){update(continuous);if(params.has('enabled'))continuous.enabled=params.get('enabled')==='1';continuous.effectiveEnabled=continuous.enabled&&continuous.supported;continuous.state=continuous.effectiveEnabled?'WAITING':'DISABLED';return send(continuous);}
    if(path.startsWith('/api/lab/fsd/')){if(path.endsWith('/update')){const key=params.get('field');if(key==='pauseOnAp')fsd.pauseOnAp=params.get('enabled')==='1';else{fsd[key+'Echo']=params.get('enabled')==='1';fsd[key+'Value']=Number(params.get('value'));}}fsd.apBlocked=fsd.pauseOnAp&&apActive;return send(fsd);}
    if(path.startsWith('/api/lab/service-mode/')){const supported=topology!==3&&topology!==4,bus=topology===1?'CAN B':'CAN A';return send({ok:true,supported,available:supported&&features.lab,bus});}
    if(path.startsWith('/api/r79/ap-control/')){update(r79ap);for(const key of ['enabled','allowManualDriving'])if(params.has(key))r79ap[key]=params.get(key)==='1';return send(r79ap);}
    if(path.startsWith('/api/ulc/')||path.startsWith('/api/lab/auto-lane-change/')){update(ulc);if(params.has('enabled'))ulc.uiAutoLaneChangeEnabled=params.get('enabled')==='1';if(params.has('confirm'))ulc.ulcNoConfirmEnabled=params.get('confirm')==='1';return send(ulc);}
    if(path==='/api/summon/stats')return send(summon);if(path==='/api/summon/tlssc-enable'){summon.tlssc=true;homeSlow.summon.tlssc=true;return send(summon);}if(path==='/api/summon/tlssc-disable'){summon.tlssc=false;homeSlow.summon.tlssc=false;return send(summon);}if(path==='/api/summon/tlssc-highway-gate'){summon.tlsscHighwayGateEnabled=params.get('enabled')==='1';return send(summon);}if(path==='/api/summon/tlssc-noa-block'){summon.tlsscBlockInNoa=params.get('enabled')==='1';return send(summon);}
    if(path.startsWith('/api/tlssc/')){if(path.endsWith('/enable'))summon.tlssc=true;if(path.endsWith('/disable'))summon.tlssc=false;if(params.has('enabled'))summon.tlssc=params.get('enabled')==='1';if(params.has('highway'))summon.tlsscHighwayGateEnabled=params.get('highway')==='1';if(params.has('noa'))summon.tlsscBlockInNoa=params.get('noa')==='1';homeSlow.summon.tlssc=summon.tlssc;return send({...summon,...r79});}
    if(path.startsWith('/api/blinkA/')){update(blink);if(path.endsWith('/enable'))blink.enabled=true;if(path.endsWith('/disable'))blink.enabled=false;homeFast.blink.enabled=blink.enabled;homeSlow.blink.enabled=blink.enabled;return send(blink);}
    if(path==='/api/country/update'){if(params.has('mode'))country.countryMode=Number(params.get('mode'));if(params.has('map'))country.mapMode=Number(params.get('map'));return send(country);}
    if(path==='/api/pedalmap/stats'||path==='/api/pedalmap/set')return send({ok:true,supported:pedalMapSupported,mode:Number(params.get('mode')||0),selectedMode:Number(params.get('mode')||0),activeMode:0,state:'STOCK',enabled:false});
    if(path.startsWith('/api/s3xy/device/action')){const device=s3xy.devices[Number(params.get('slot')||0)];if(device)device[params.get('gesture')+'Action']=params.get('action');return send({ok:true});}
    if(path.startsWith('/api/lab/driver-window/'))return send({ok:true,supported:model!==6&&topology===2,available:topology===2,pending:false,framesSent:0,requests:0,completed:0,txOk:0,txFail:0,blocked:0,availability:'READY',lastResult:'DEMO'});
    if(path==='/api/nag/h-profile/stats')return send({ok:true,config:{},presets:[],editable:true});
    if(path==='/api/fwupdate/status')return send({current:'3.30.3-ws2ch.10 DEMO',repo:'HalfBilt/t2can-waveshare-2ch',auto:false,checked:true,latest:'v3.30.3-ws2ch.10',error:'',checkedAgeMs:65000,newer:false,autoInstallable:true,assetBytes:1896368,state:'idle',installTag:'',installError:'',installBytes:0,installTotal:0});
    if(path==='/api/fwupdate/check')return send({ok:true,current:'3.30.3-ws2ch.10 DEMO',latest:'v3.30.3-ws2ch.10',newer:false,autoInstallable:true,error:''});
    if(path==='/api/fwupdate/auto')return send({ok:true,auto:true});
    if(path==='/api/fwupdate/install')return send({ok:false,error:'demo build: flashing is disabled'});
    if(path==='/api/ota/status')return send({ok:true,busy:false,state:'IDLE'});
    if(path==='/api/sys'||path==='/api/system/stats')return send({fwVersion:'3.30.0 DEMO',uptime:125000,freeHeap:180000});
    if(/\.(csv|txt|bin)$/.test(path))return new Response(path.endsWith('.csv')?'timestamp,bus,id,data\n0,DEMO,0x339,0000000000000000\n':'Offline demo — no vehicle data',{status:200});

    if(routePath==='/api/profile/status')return send(profile);
    if(routePath==='/api/features/status')return send(features);
    if(routePath==='/api/wifi/boot-window'){
      const raw=params.get('minutes');
      if(init.method!=='POST'||!/^\d+$/.test(raw)||Number(raw)>240)return new Response('{}',{status:400});
      demoWifiMinutes=Number(raw);return send({ok:true,...demoWifiWindow()});
    }
    if(routePath==='/api/wifi/status')return send({ok:true,...demoWifiWindow(),ssid:'T2CAN-DEMO',ip:'192.168.4.1',passwordIsDefault:false,mode:'AP',apIp:'192.168.4.1',apActive:true,apClients:1,apChannel:6,staJoinInFlight:false,staWaitForApIdle:true,napt:demoNapt,relay:demoNapt,relayDnsOk:true,probing:false,naptTries:1,naptError:'',sta:{enabled:true,configured:true,ssid:'CAR-HOTSPOT',connected:true,ip:'10.0.0.87',rssi:-56,hostname:'t2can',url:'http://t2can.local/'}});
    if(routePath==='/api/wifi/sta/napt'){demoNapt=u.searchParams.get('on')!=='0'&&u.searchParams.get('on')!=='false';return send({ok:true,napt:demoNapt});}
    if(routePath==='/api/country/stats')return send(country);
    if(routePath==='/api/country/update'){country.countryMode=Number(u.searchParams.get('mode'));return send(country);}
    if(routePath==='/api/nag/config')return send(nag);
    if(routePath==='/api/driver-monitoring/config'){
      if(u.searchParams.has('enabled'))driverMonitoring.enabled=u.searchParams.get('enabled')==='1';
      driverMonitoring.active=driverMonitoring.enabled&&apActive;
      return send(driverMonitoring);
    }
    if(routePath==='/api/vision-control/stats')return send(visionControl);
    if(routePath==='/api/vision-control/update'){
      if(u.searchParams.has('disabled'))visionControl.requestDisabled=u.searchParams.get('disabled')==='1';
      if(u.searchParams.has('bus'))visionControl.bus=Number(u.searchParams.get('bus'))===1?1:0;
      visionControl.gateOpen=visionControl.requestDisabled&&apActive;
      visionControl.state=!visionControl.requestDisabled?'OFF':apActive?'READY':'WAIT_AP';
      return send(visionControl);
    }
    if(routePath==='/api/nag/stats')return send(nagStats);
    if(routePath==='/api/nag/update'){
      if(u.searchParams.has('ignoreApState'))nag.ignoreApState=u.searchParams.get('ignoreApState')==='1';
      if(u.searchParams.has('enabled'))nag.enabled=u.searchParams.get('enabled')==='1';
      if(u.searchParams.has('pauseAtZeroSpeed'))nag.pauseAtZeroSpeed=u.searchParams.get('pauseAtZeroSpeed')==='1';
      if(u.searchParams.has('method'))nag.method=Number(u.searchParams.get('method'))===1?1:0;
      if(u.searchParams.has('tsl9Sequence'))nag.tsl9Sequence=Number(u.searchParams.get('tsl9Sequence'))===1?1:0;
      scroll.nagTsl9Selected=nag.enabled&&nag.method===1;
      scroll.sequenceName=scroll.nagTsl9Selected?'V8.2 +1 / 0 / -1 / 0':'UP / DOWN';
      return send(nag);
    }
    if(routePath==='/api/ap-right-scroll/stats')return send(scroll);
    if(routePath==='/api/ap-right-scroll/update'){
      if(u.searchParams.has('enabled'))scroll.enabled=u.searchParams.get('enabled')==='1';
      if(u.searchParams.has('intervalSeconds'))scroll.intervalSeconds=Number(u.searchParams.get('intervalSeconds'));
      if(u.searchParams.has('visualRepeatSeconds'))scroll.visualRepeatSeconds=Number(u.searchParams.get('visualRepeatSeconds'));
      scroll.nagTsl9Selected=nag.enabled&&nag.method===1;
      scroll.sequenceName=scroll.nagTsl9Selected?'V8.2 +1 / 0 / -1 / 0':'UP / DOWN';
      scroll.gateOpen=scroll.enabled&&apActive;
      return send(scroll);
    }
    if(routePath==='/api/nag/mode'){nag.mode=Number(u.searchParams.get('m'));return send(nag);}
    if(routePath==='/api/s3xy/stats')return send(s3xy);
    if(routePath==='/api/r79/stats')return send(r79);
    if(routePath==='/api/snapshot'){
      const groups=u.searchParams.get('groups');
      if(groups==='home-fast')return send({fast:homeFast,...(u.searchParams.has('slow')?{slow:homeSlow}:{})});
      if(groups==='home-slow')return send(homeSlow);
      if(groups==='lab-lite')return send({r79,alc:{alcValid:true,alcRaw:apActive?8:0,alcAgeMs:10,lane239Valid:true,lane239AgeMs:14,leftLaneExists:1,leftLineUsageRaw:2,leftForkRaw:0,rightLaneExists:1,rightLineUsageRaw:2,rightForkRaw:0},dmsNag:driverMonitoring});
      if(groups==='settings-lite')return send({system:{fwVersion:'3.30.0 DEMO'},blink:{delayMs:300},summon:{sessionActive:false},s3xy,lab3f8:{alcMode:0},r79});
      if(groups==='system')return send({system:{fwVersion:'3.30.0 DEMO'}});
      return send({});
    }
    return send({ok:true});
  };
})();
