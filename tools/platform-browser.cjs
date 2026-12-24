// Read-only integration checks against the running workshop. No npm dependencies.
// node tools/platform-browser.cjs [http://localhost:3030/play/] [output-directory]
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const { spawn } = require('node:child_process');
const { EventEmitter } = require('node:events');
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));

// Renderer-owned font atlases survive game unload, one allocation per size.
const uiAtlas=require('../assets/ui/manifest.json').atlas;
// The renderer's programs are the first ones made and are never remade or
// deleted by a game switch. Only a game drawing with the GPU service has
// programs of its own, and only while it runs.
function rendererPrograms(audit,count,gameHasItsOwn) {
  assert(audit.programs.slice(0,count).every(Boolean),'Game switches must preserve the renderer');
  const alive=audit.programs.filter(Boolean).length;
  if(gameHasItsOwn)assert(alive>=count);
  else assert.equal(alive,count,'Game switches must reuse every initialized renderer program, and a game must delete its own');
}
function persistentTextureCount(audit) {
  const fonts=audit.uploads.filter(({width,height})=>
    Array.from({length:8},(_,i)=>i+1).some(s=>width===(5*s+4)*16 && height===(7*s+4)*14));
  const sizes=new Set(fonts.map(({width,height})=>`${width}x${height}`));
  assert.equal(fonts.length,sizes.size,'Each font size uploads once per renderer lifetime');
  // Only the horizontal signal is oversampled. No screen-sized history.
  assert.deepEqual(audit.uploads.slice(0,7).map(t=>[t.width,t.height]),
    [...Array(6).fill([320,240]),[1280,240]],'Persistent CRT targets');
  // The interface service's atlas (docs/ui-service.md) is uploaded by the first
  // game that draws with it and kept for the renderer's lifetime. It arrives
  // with its pixels: a texture a game creates empty to draw into is not it,
  // whatever its size (Buttonbrook's lighting atlas is 256x64 as well).
  const ui=audit.uploads.filter(({width,height,pixels})=>pixels && width===uiAtlas.width && height===uiAtlas.height);
  assert(ui.length<=1,'The interface atlas uploads once per renderer lifetime');
  return 7+1+sizes.size+ui.length; // Launcher mascot, renderer font cache, interface atlas.
}

// One line of a screenshot across the frame drawn as alternating one-pixel
// red and blue stripes: all `lines` source columns (or rows) must be on
// screen, none blended with its neighbour, and all but the outermost the same
// whole number of physical pixels. `origin` is where the DOM puts the first.
// The compositor can round that differently, and the page's one-pixel screen
// border is not a whole number of physical pixels at every density, so the
// frame is looked for within three physical pixels of there and its first and
// last line may be partly under that border. A games picture used to end in a
// black margin there; in a browser it now reaches the edge.
function wholeFrame(pixels,channels,origin,lines,step,what){
  const band=at=>{
    const offset=(origin+at)*channels,red=pixels[offset],green=pixels[offset+1],blue=pixels[offset+2];
    return green===0 && blue===255-red && (red===0 || red===255)?red===255:null;
  };
  if(step<1){ // Too small for whole pixels: only the stripes' own colours can be asked for.
    for(let at=3;at<Math.floor(lines*step)-3;at++){
      const offset=(origin+at)*channels;
      assert.equal(pixels[offset+1],0);assert.equal(pixels[offset+2],255-pixels[offset]);
    }
    return;
  }
  const size=Math.round(step);
  let first=-3,last=lines*size+2;
  while(first<=3 && band(first)===null)first++;
  while(last>=lines*size-4 && band(last)===null)last--;
  assert(first<=3 && last>=lines*size-4,`The first and last ${what} of the frame are where the page puts them`);
  const runs=[];
  for(let at=first;at<=last;at++){
    const value=band(at);
    assert.notEqual(value,null,`Integer scaling must not blend source ${what}s`);
    if(runs.at(-1)?.band===value)runs.at(-1).size++;else runs.push({band:value,size:1});
  }
  assert.equal(runs.length,lines,`Every ${what} of the 320x240 frame is on screen`);
  for(const run of runs.slice(1,-1))assert.equal(run.size,size,`Every source ${what} has the same physical size`);
  for(const run of [runs[0],runs.at(-1)])assert(run.size<=size,`The outer ${what}s are no larger than the others`);
  return {first,last:last-(lines*size-1),outer:[runs[0].size,runs.at(-1).size]};
}

// Decode a screenshot scanline to check the actual rasterized pixel widths.
function pngRow(png, y, column) {
  const width=png.readUInt32BE(16), channels=png[25]===2?3:4, chunks=[];
  assert.equal(png[24],8);assert([2,6].includes(png[25]));
  for(let p=8;p<png.length;){const size=png.readUInt32BE(p);if(png.toString('ascii',p+4,p+8)==='IDAT')chunks.push(png.subarray(p+8,p+8+size));p+=size+12;}
  const raw=require('node:zlib').inflateSync(Buffer.concat(chunks)),stride=width*channels;
  const strip=column===undefined?null:Buffer.alloc((y+1)*channels);
  let previous=Buffer.alloc(stride),offset=0;
  for(let row=0;row<=y;row++){
    const filter=raw[offset++],decoded=Buffer.alloc(stride);
    for(let x=0;x<stride;x++){
      const a=x>=channels?decoded[x-channels]:0,b=previous[x],c=x>=channels?previous[x-channels]:0;
      const p=a+b-c,pa=Math.abs(p-a),pb=Math.abs(p-b),pc=Math.abs(p-c);
      const prediction=[0,a,b,Math.floor((a+b)/2),pa<=pb&&pa<=pc?a:pb<=pc?b:c][filter];
      assert.notEqual(prediction,undefined);decoded[x]=(raw[offset++]+prediction)&255;
    }
    if(strip)decoded.copy(strip,row*channels,column*channels,(column+1)*channels);
    previous=decoded;
  }
  return {pixels:strip || previous,channels};
}

class CDP extends EventEmitter {
  constructor(url) {
    super(); this.next = 0; this.pending = new Map(); this.ws = new WebSocket(url);
    this.open = new Promise((resolve, reject) => { this.ws.onopen = resolve; this.ws.onerror = reject; });
    this.ws.onmessage = ({ data }) => {
      const message = JSON.parse(data);
      if (message.id) {
        const entry = this.pending.get(message.id); if (!entry) return;
        this.pending.delete(message.id); clearTimeout(entry.timer);
        if (message.error) entry.reject(new Error(JSON.stringify(message.error))); else entry.resolve(message.result);
      } else this.emit(message.method, message.params);
    };
  }
  async call(method, params = {}) {
    await this.open;
    return new Promise((resolve, reject) => {
      const id = ++this.next;
      const timer = setTimeout(() => { this.pending.delete(id); reject(new Error(`Timeout: ${method}`)); }, 15000);
      this.pending.set(id, { resolve, reject, timer }); this.ws.send(JSON.stringify({ id, method, params }));
    });
  }
  async eval(expression) {
    const value = await this.call('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (value.exceptionDetails) throw new Error(JSON.stringify(value.exceptionDetails));
    return value.result.value;
  }
  // These checks hold, replace and count the page's own requests, which a
  // service worker would answer first: their pages are given no way to
  // install the console. tools/install-browser.cjs checks the installed copy.
  uninstalled() { return this.call('Page.addScriptToEvaluateOnNewDocument', { source: 'delete Navigator.prototype.serviceWorker;' }); }
  close() { this.ws.close(); }
}

const instrumentation = `(() => {
  globalThis.__platformLifecycle = event => {const key='platform-browser-lifecycle',items=JSON.parse(sessionStorage.getItem(key)||'[]');items.push({event,url:location.href,...(event==='destroy-end'?{texturesCreated:__platformAudit.texturesCreated,texturesDeleted:__platformAudit.texturesDeleted}:{})});sessionStorage.setItem(key,JSON.stringify(items));};
  addEventListener('pagehide',()=>__platformLifecycle('pagehide'));
  const audit = globalThis.__platformAudit = { programsCreated:0, programsDeleted:0, programs:[], texturesCreated:0, texturesDeleted:0, draws:0, uploads:[], buffers:[], starts:0, stops:0, decodes:0, contexts:[] };
  const gl = WebGL2RenderingContext.prototype; // the console's context is WebGL 2
  // The audit is of the one context every game draws in: the player's screen.
  const hosts=context=>context.canvas?.id==='screen';
  for (const [name,counter] of [['createProgram','programsCreated'],['deleteProgram','programsDeleted'],['createTexture','texturesCreated'],['deleteTexture','texturesDeleted'],['drawArrays','draws']]) {
    const original=gl[name];gl[name]=function(...args){const result=original.apply(this,args);if(hosts(this))audit[counter]++;return result;};
  }
  // Which programs are alive, in the order they were made: the renderer's come
  // first and stay; a game using the GPU service makes and deletes its own.
  const made=new WeakMap();
  {const create=gl.createProgram;gl.createProgram=function(...args){const result=create.apply(this,args);if(hosts(this) && result){made.set(result,audit.programs.length);audit.programs.push(true);}return result;};
   const remove=gl.deleteProgram;gl.deleteProgram=function(program){if(hosts(this) && made.has(program))audit.programs[made.get(program)]=false;return remove.call(this,program);};}
  const upload=gl.texImage2D;gl.texImage2D=function(...args){if(hosts(this))audit.uploads.push({width:args[3],height:args[4],pixels:args[8]!=null});return upload.apply(this,args);};
  globalThis.AudioBuffer=new Proxy(AudioBuffer,{construct(target,args){const result=Reflect.construct(target,args);audit.buffers.push({length:result.length,rate:result.sampleRate,channels:result.numberOfChannels});return result;}});
  const ac=AudioContext.prototype,create=ac.createBufferSource,decode=ac.decodeAudioData;
  ac.decodeAudioData=function(...args){audit.decodes++;return decode.apply(this,args);};
  ac.createBufferSource=function(...args){const source=create.apply(this,args),start=source.start,stop=source.stop;source.start=function(...a){audit.starts++;return start.apply(this,a);};source.stop=function(...a){audit.stops++;return stop.apply(this,a);};return source;};
  globalThis.AudioContext=new Proxy(AudioContext,{construct(target,args){const result=Reflect.construct(target,args);audit.contexts.push(result);return result;}});
})();`;

const attachProbe = `(() => {
  const probe=globalThis.__platformProbe ||= {ticks:0,masks:[],assetPlays:0,seen:new WeakSet()};
  probe.runtime=runtime;probe.shell=shell;probe.render=render;probe.crt=crt;
  probe.state=()=>({ready,paused,muted,leaving,loading,id,inputOptions:consoleInputOptions(),status:status.textContent,screen:shell._web_console_state(),capture:shell._web_capture_keyboard(),assetSounds:assetSounds.size,
    callbacks:['onSound','onAssetReady','onAssetSound'].map(key=>[key,typeof runtime[key]]),
    audioState:audio?.state,activeSounds:sources.size,ticks:probe.ticks,masks:probe.masks,inputs:mask(),heldKeys:[...keys],heldTouches:[...touch.values()],assetPlays:probe.assetPlays,
    audit:{...__platformAudit,contexts:__platformAudit.contexts.map(context=>context.state)}});
  if(probe.seen.has(runtime))return;probe.seen.add(runtime);
  let tick=runtime._web_tick;const tickProbe=function(mask){probe.ticks++;if(mask && probe.masks.at(-1)!==mask)probe.masks.push(mask);return tick(mask);};
  Object.defineProperty(runtime,'_web_tick',{configurable:true,get:()=>tickProbe,set:value=>{tick=value;}});
  const play=runtime.onAssetSound;runtime.onAssetSound=function(...args){probe.assetPlays++;return play(...args);};
  const stopped=runtime.onStopped;runtime.onStopped=function(...args){__platformLifecycle('destroy-end');return stopped(...args);};
})();`;

// Exercise the shipped passes with controlled native frames. Run after a
// resize so an earlier slow software-rendered scene cannot set the tier.
async function checkPhosphor(page){
  const result=await page.eval(`(()=>{
    const {crt,render}=__platformProbe,gl=document.querySelector('#screen').getContext('webgl2');
    const pixel=new Uint8Array(4);
    function sample(value,ms=0,sony=false){
      const source={_web_render(){
        gl.clearColor(value/255,value/255,value/255,1);gl.clear(gl.COLOR_BUFFER_BIT);
      }};
      const tier=crt.render(source,ms,false,sony);
      gl.readPixels(gl.drawingBufferWidth/2,gl.drawingBufferHeight/2,1,1,gl.RGBA,gl.UNSIGNED_BYTE,pixel);
      return {rgb:Array.from(pixel.slice(0,3)),tier};
    }
    const low=sample(80),same=sample(83),next=sample(88);
    sample(255);const trail=sample(0,16.67),dark=sample(0,16.67);
    sample(255);const reset=sample(0,16.67,true);
    render();
    return {low,same,next,trail,dark,reset,error:gl.getError()};
  })()`);
  assert.equal(result.error,0);
  assert(result.low.tier>0);
  assert.deepEqual(result.low.rgb,result.same.rgb,'RGB666 drops the two least significant bits');
  assert(result.next.rgb.every((v,i)=>v>result.low.rgb[i]));
  assert(result.trail.rgb[1]>result.trail.rgb[2] && result.trail.rgb[1]<40,'Short channel-dependent decay');
  assert(Math.max(...result.dark.rgb)<3,'No accumulating ghost image');
  assert.deepEqual(result.reset.rgb,[0,0,0],'Changing tubes must discard phosphor history');
}

async function main() {
  const base = new URL(process.argv[2] || 'http://localhost:3030/play/');
  if(!base.pathname.endsWith('/'))base.pathname+='/';
  const out = path.resolve(process.argv[3] || 'build/platform-browser'); fs.mkdirSync(out, { recursive: true });
  const chrome = process.env.CHROME || (process.platform === 'win32' ? 'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe' : 'chromium');
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'platform-browser-'));
  const child = spawn(chrome, ['--headless', '--no-sandbox', '--no-first-run', '--no-default-browser-check',
    '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--remote-debugging-port=0', '--disable-dev-shm-usage',
    '--disable-background-timer-throttling', '--disable-renderer-backgrounding', `--user-data-dir=${profile}`, 'about:blank'], { windowsHide: true });
  let browserErrors = ''; child.stderr.on('data', data => { browserErrors += data; });
  child.stdout.on('data', data => { browserErrors += data; });
  child.on('error', error => { browserErrors += error.message; });
  let browser;
  const reports = [];
  try {
    const portFile = path.join(profile, 'DevToolsActivePort');
    // Cold CI runners can spend more than ten seconds starting Chrome. Wait for
    // its actual debugging endpoint, while still failing immediately on exit.
    for (let i=0; i<450 && !fs.existsSync(portFile) && child.exitCode===null && child.signalCode===null; i++) await delay(100);
    assert(fs.existsSync(portFile), `Chrome did not expose DevTools within 45 seconds (exit=${child.exitCode}, signal=${child.signalCode}). ${browserErrors}`);
    const port = fs.readFileSync(portFile, 'utf8').split('\n')[0];
    const endpoint = `http://127.0.0.1:${port}`;
    const info = await (await fetch(`${endpoint}/json/version`)).json();
    browser = new CDP(info.webSocketDebuggerUrl); await browser.open;
    const html=await (await fetch(base)).text();
    const assetBase=new URL(html.match(/<base href="([^"]+)"/)?.[1] || '.',base);
    // Only a page a workshop served is told where its developer link is. Any
    // other page, the published one included, must not ask for one.
    const workshopOffered=/<meta name="chirky-workshop"/.test(html);
    const catalogResponse=await fetch(new URL('catalog.json',assetBase));
    assert.equal(catalogResponse.status,200);
    const catalog=await catalogResponse.json();
    assert.equal(catalog.version,1);assert(catalog.games.length>0);
    // The build the page will say it is.
    const build=await(await fetch(new URL('build.json',assetBase))).json();
    assert.equal(build.version,2);assert.equal(build.target,'web');assert.match(build.id,/^[0-9a-f]{7}(\+[0-9a-f]{4})?$/);
    // Maximise the same 4:3 display before/after loading and across games,
    // including fractional OS scale and narrow windows.
    const layoutGame=catalog.games.find(game=>game.role==='game');
    assert(layoutGame);
    for(const [width,height,density,touch=false] of (process.argv.includes('--console-only') || process.argv.includes('--catalog-only')?[]:[[1280,1000,1.25],[1000,800,1.5],[1280,1000,1.75],[1100,1000,2.625],[1920,1600,1],[800,600,1],[390,844,2.625],[670,700,1],[844,390,3,true],[667,375,2,true],[390,844,3,true],[390,844,2.625,true],[412,915,2.625,true],[360,640,3,true],[320,568,2,true],[1024,768,2,true]])){
      const label=`layout-${width}-${density}${touch?'-touch':''}`,target=await(await fetch(`${endpoint}/json/new?about:blank`,{method:'PUT'})).json();
      const page=new CDP(target.webSocketDebuggerUrl);await page.open;
      const report={label,checks:[],errors:[],warnings:[],failedRequests:[],passed:false};reports.push(report);
      let held,heldScript;
      page.on('Fetch.requestPaused',p=>{if(p.request.url.endsWith('player.js'))heldScript=p.requestId;else held=p.requestId;});
      async function waitFor(expression){for(let i=0;i<150;i++){if(await page.eval(expression))return;await delay(100);}throw Error(`Timed out: ${expression}`);}
      const measure=`(()=>{const c=document.querySelector('#screen'),r=c.getBoundingClientRect();return {x:r.x,y:r.y,width:r.width,height:r.height,density:devicePixelRatio,buffer:[c.width,c.height],overflow:document.documentElement.scrollWidth>innerWidth};})()`;
      async function checkLoading(name){
        for(let i=0;i<150&&!held;i++)await delay(100);assert(held,'WASM request must be held to test loading');
        if(name==='Launcher'){
          await waitFor(`Number(document.querySelector('#startup-progress')?.getAttribute('aria-valuenow'))>0`);
          const startup=await page.eval(`(()=>{const e=document.querySelector('#startup'),r=e.getBoundingClientRect(),d=document.querySelector('#display').getBoundingClientRect();return {visible:!e.hidden && getComputedStyle(e).display!=='none',percent:Number(document.querySelector('#startup-progress').getAttribute('aria-valuenow')),inside:r.left>=d.left && r.right<=d.right && r.top>=d.top && r.bottom<=d.bottom};})()`);
          assert(startup.visible && startup.inside,'Startup progress must appear inside the display before WASM arrives');
          assert(startup.percent>0 && startup.percent<100,'Startup must not claim completion before WASM loads');
        }
        // Inspect both the pre-WASM progress screen and the shared game-loading badge.
        await delay(100);
        const screenshot=await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false});
        fs.writeFileSync(path.join(out,`${label}-${name==='Launcher'?'startup':'loading'}.png`),Buffer.from(screenshot.data,'base64'));
        const loading=await page.eval(measure),requestId=held;held=null;await page.call('Fetch.continueRequest',{requestId});
        await waitFor(`document.querySelector('#status')?.textContent===${JSON.stringify(name)}`);
        await waitFor(`document.querySelector('#startup').hidden`);
        const loaded=await page.eval(measure);assert.deepEqual(loaded,loading,'Loading must not resize or move the screen');return loaded;
      }
      try{
        await page.call('Page.enable');await page.call('Runtime.enable');await page.call('Network.enable');await page.uninstalled();
        await page.call('Network.setCacheDisabled',{cacheDisabled:true});
        await page.call('Fetch.enable',{patterns:[{urlPattern:'*player.js'},{urlPattern:'*.wasm'}]});
        await page.call('Emulation.setDeviceMetricsOverride',{width,height,deviceScaleFactor:density,mobile:touch});
        await page.call('Emulation.setTouchEmulationEnabled',{enabled:touch,maxTouchPoints:5});
        await page.call('Page.navigate',{url:base.href});
        for(let i=0;i<150&&!heldScript;i++)await delay(100);assert(heldScript,'Player script must be held to inspect first paint');
        // Chrome's preload scanner can request the deferred player before the
        // stylesheet and inline shell have parsed. Keep that download blocked,
        // but wait for the HTML bootstrap before inspecting its painted layout.
        await waitFor(`!!window.ChirkyShell`);
        assert(await page.eval(`(()=>{const e=document.querySelector('#startup');return e && !e.hidden && getComputedStyle(e).display!=='none' && e.getBoundingClientRect().height>0 && document.querySelector('#startup-percent').textContent==='0%';})()`),'Progress must be visible before player JavaScript downloads');
        // The slot-frequency checks below measure the Ferguson tube.
        await page.eval('localStorage.setItem("chirky.crt.v1","ferguson")');
        const firstPaint=await page.eval(measure);
        const firstShot=await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false});
        fs.writeFileSync(path.join(out,`${label}-first-paint.png`),Buffer.from(firstShot.data,'base64'));
        await page.call('Fetch.enable',{patterns:[{urlPattern:'*.wasm'}]});
        const scriptRequest=heldScript;heldScript=null;await page.call('Fetch.continueRequest',{requestId:scriptRequest});
        if(width===1280 && density===1.25){
          for(let i=0;i<150&&!held;i++)await delay(100);assert(held);
          const failedRequest=held;held=null;await page.call('Fetch.fulfillRequest',{requestId:failedRequest,responseCode:503,body:''});
          await waitFor(`document.querySelector('#startup-error')?.hidden===false`);
          assert(await page.eval(`!document.querySelector('#startup').hidden && Number(document.querySelector('#startup-progress').getAttribute('aria-valuenow'))<100`),'A failed download must retain the unfinished loader and retry message');
          const errorShot=await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false});
          fs.writeFileSync(path.join(out,`${label}-startup-error.png`),Buffer.from(errorShot.data,'base64'));
          await page.call('Page.reload',{ignoreCache:true});
        }
        const launcher=await checkLoading('Launcher');
        assert.deepEqual(launcher,firstPaint,'First paint must already have the final launcher layout before player JavaScript downloads');
        // Check the measured mask and beam frequencies in the actual
        // composited raster, clear of the launcher text and edge falloff.
        const factor=launcher.buffer[0]/320;
        if(factor>=2){
          const png=Buffer.from((await page.call('Page.captureScreenshot',{format:'png'})).data,'base64');
          fs.writeFileSync(path.join(out,`${label}-crt.png`),png);
          const x=Math.round(launcher.x*density)+80*factor,y=Math.round(launcher.y*density)+90*factor;
          const n=24*factor,column=pngRow(png,y+n,x),row=pngRow(png,y);
          const blue=Array.from({length:n},(_,i)=>column.pixels[(y+i)*column.channels+2]);
          const red=Array.from({length:n},(_,i)=>row.pixels[(x+i)*row.channels]);
          // A non-integer slot pitch cannot be checked by comparing adjacent
          // runs. Project onto the expected frequency in cycles/source pixel.
          function amplitude(values,frequency){
            const mean=values.reduce((sum,v)=>sum+v,0)/n;
            let re=0,im=0;
            for(let i=0;i<n;i++){
              const phase=2*Math.PI*i*frequency/factor;
              re+=(values[i]-mean)*Math.cos(phase);im+=(values[i]-mean)*Math.sin(phase);
            }
            return 2*Math.hypot(re,im)/n;
          }
          assert(amplitude(blue,1)>3,'One beam per source row');
          if(factor===2)assert(Math.max(...red)-Math.min(...red)<=1,'No unresolved mask at 2x');
          else assert(amplitude(red,factor===3?1:1.52)>1,'Physical RGB pitch');
          if(factor>=6)assert(amplitude(blue,1.67)>0.6,'Staggered Ferguson slots');
          report.checks.push('CRT beam and mask frequencies at fitted device density');
        }
        await page.eval('document.querySelector("#screen").focus()');
        for(const [code,key,value] of [['KeyN','n',78]]){
          await page.call('Input.dispatchKeyEvent',{type:'keyDown',code,key,windowsVirtualKeyCode:value});await delay(100);
          await page.call('Input.dispatchKeyEvent',{type:'keyUp',code,key,windowsVirtualKeyCode:value});await delay(100);
        }
        const game=await checkLoading(layoutGame.name);
        report.screen=game;
        await page.eval('document.fonts.ready');
        if(!touch)assert(await page.eval(`document.fonts.check('600 20px "Chirky Keys"')`),'Bundled keycap lettering must load');
        assert.deepEqual(game,launcher,'Launcher and game must use the same screen size');
        assert(!game.overflow);
        const outputScale=Math.max(1,Math.round(game.width*density/320));
        assert.deepEqual(game.buffer,[320*outputScale,240*outputScale],'CRT pass must use the fitted physical grid');
        const physicalScale=game.width*density/320;
        assert(Math.abs(game.height-game.width*240/320)<.03,'Display must preserve 4:3');
        const slot=await page.eval(`(()=>{const r=document.querySelector('#screen-slot').getBoundingClientRect();return {x:r.x,y:r.y,width:r.width,height:r.height};})()`);
        const maximumScale=Math.min((slot.width-2)/320,(slot.height-2)/240);
        if(maximumScale*density>=1){
          assert(Math.abs(physicalScale-Math.round(physicalScale))<.001,'Each source pixel uses a whole physical-pixel block');
          assert(maximumScale*density-physicalScale<1.001,'Display uses the largest integer scale that fits');
        }
        const alignment=1/density+.03;
        assert(game.x>=slot.x-alignment && game.y>=slot.y-alignment && game.x+game.width<=slot.x+slot.width+alignment && game.y+game.height<=slot.y+slot.height+alignment,'Display stays inside its slot allowing physical-pixel alignment');
        assert(game.y>=0 && game.y+game.height<=height,'Display must fit vertically without scrolling');
        assert.equal(await page.eval(`getComputedStyle(document.querySelector('#screen')).imageRendering`),'pixelated');
        if(width===1920)assert(game.width<=800,'Normal desktop play keeps a compact display on large monitors');
        if(!touch){
          const frame=await page.eval(`(()=>{const p=document.querySelector('#player').getBoundingClientRect(),d=document.querySelector('#display').getBoundingClientRect();return {left:d.left-p.left,right:p.right-d.right,top:d.top-p.top};})()`);
          assert(Math.abs(frame.left-frame.right)<=alignment && Math.abs(frame.left-frame.top)<=alignment,'Desktop shell has equal top and side margins within physical-pixel alignment');
        }
        if(touch){
          const controls=await page.eval(`Array.from(document.querySelectorAll('.touch button')).map(e=>{const r=e.getBoundingClientRect();return {button:e.dataset.button,x:r.x,y:r.y,right:r.right,bottom:r.bottom,width:r.width,height:r.height};})`);
          assert.equal(controls.length,8);
          assert(controls.every(r=>r.width>=44 && r.height>=44 && r.x>=0 && r.y>=0 && r.right<=width && r.bottom<=height),'All eight touch targets must fit and be at least 44 CSS pixels');
          if(width>height){
            const landscapeScale=Math.min((width-342)/320,(height-26)/240);
            const integerScale=Math.floor(landscapeScale*density+1e-6)/density;
            assert(Math.abs(game.width-320*integerScale)<.03,'Landscape fits the largest integer scale around the grips and bezel');
            assert(controls.filter(r=>['0','1','2','3','7'].includes(r.button)).every(r=>r.right<=game.x),'D-pad and Menu must sit left of the display');
            assert(controls.filter(r=>['4','5','6'].includes(r.button)).every(r=>r.x>=game.x+game.width),'Actions and Start must sit right of the display');
            assert(Math.abs(game.y+game.height/2-height/2)<=1,'Display must be vertically centred');
          }else{
            const portrait=await page.eval(`(()=>{const rect=e=>{const r=e.getBoundingClientRect();return {top:r.top,bottom:r.bottom,height:r.height}};return {player:rect(document.querySelector('#player')),slot:rect(document.querySelector('#screen-slot')),grips:Array.from(document.querySelectorAll('.touch')).map(rect),overflow:document.documentElement.scrollHeight>innerHeight,heading:getComputedStyle(document.querySelector('header')).display,help:getComputedStyle(document.querySelector('.help')).display};})()`);
            assert.equal(portrait.heading,'none');assert.equal(portrait.help,'none');
            assert(!portrait.overflow,'Portrait touch console must fit the visible viewport');
            assert(Math.abs(portrait.player.height-height)<1);
            assert(portrait.grips.every(r=>Math.abs(r.bottom-(height-18))<1),'Both portrait grips must stay anchored at the bottom');
            assert(game.y+game.height+12<=Math.min(...portrait.grips.map(r=>r.top)),'Display must not overlap bottom controls');
            const integerWidth=320*Math.floor((width-18)*density/320+1e-6)/density;
            assert(Math.abs(game.width-integerWidth)<.03,'Portrait fits the largest integer scale inside the shell margins');
            report.checks.push('portrait fills visible viewport, maximizes display and anchors both grips at bottom');
          }
          report.checks.push('touch targets fit, controller wings flank the centred landscape display');
          if(width===390 && density===3){
            const before=await page.eval('visualViewport.scale');
            for(const [x,y] of [[game.x+game.width/2,game.y+game.height/2],[width/2,70]]){
              await page.call('Input.synthesizePinchGesture',{x,y,scaleFactor:1.8,relativeSpeed:800,gestureSourceType:'touch'});
              assert.equal(await page.eval('visualViewport.scale'),before,'Pinching the display or shell must not zoom the page');
            }
            assert(await page.eval(`['gesturestart','gesturechange'].every(name=>{const e=new Event(name,{bubbles:true,cancelable:true});document.querySelector('#screen').dispatchEvent(e);return e.defaultPrevented;})`),'Safari page-scale events must be cancelled');
            assert.deepEqual(await page.eval(measure),game,'Pinch attempts must preserve the framebuffer layout');
            report.checks.push('display and shell pinch gestures preserve page scale; Safari gesture defaults cancelled');
          }
        }
        const screenshot=await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false});
        fs.writeFileSync(path.join(out,`${label}.png`),Buffer.from(screenshot.data,'base64'));
        await page.eval('window.requestAnimationFrame=()=>0');await delay(100);
        await page.eval('ChirkyShell.setCRT("off",false)');
        assert.deepEqual(await page.eval(measure),{...game,buffer:[320,240]},'Disabling CRT must preserve the layout');
        await page.eval(`(()=>{document.querySelector('#screen').blur();const gl=document.querySelector('#screen').getContext('webgl2');gl.enable(gl.SCISSOR_TEST);for(let x=0;x<320;x++){gl.scissor(x,0,1,240);gl.clearColor(x%2,0,1-x%2,1);gl.clear(gl.COLOR_BUFFER_BIT);}gl.disable(gl.SCISSOR_TEST);})()`);
        const stripes=Buffer.from((await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false})).data,'base64');
        fs.writeFileSync(path.join(out,`${label}-pixels.png`),stripes);
        const {pixels,channels}=pngRow(stripes,Math.round((game.y+game.height/2)*density));
        const start=Math.round(game.x*density),step=physicalScale;
        // A browser shows every column of the frame, with no border of its own.
        report.columns=wholeFrame(pixels,channels,start,320,step,'column');
        await page.eval(`(()=>{const gl=document.querySelector('#screen').getContext('webgl2');gl.enable(gl.SCISSOR_TEST);for(let y=0;y<240;y++){gl.scissor(0,y,320,1);gl.clearColor(y%2,0,1-y%2,1);gl.clear(gl.COLOR_BUFFER_BIT);}gl.disable(gl.SCISSOR_TEST);})()`);
        const rows=Buffer.from((await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false})).data,'base64');
        const vertical=pngRow(rows,rows.readUInt32BE(20)-1,Math.round((game.x+game.width/2)*density));
        report.rows=wholeFrame(vertical.pixels,vertical.channels,Math.round(game.y*density),240,step,'row');
        report.checks.push('stable layout, native framebuffer, integer physical-pixel scaling with uniform unblended rows and columns');report.passed=true;
      }catch(error){report.failure=error.stack;console.error(`${label}: ${error.message}`);}
      finally{await page.call('Page.navigate',{url:'about:blank'}).catch(()=>{});page.close();await fetch(`${endpoint}/json/close/${target.id}`).catch(()=>{});console.log(JSON.stringify(report));}
    }
    if(process.argv.includes('--layout-only')){assert(reports.every(report=>report.passed),'Layout checks failed');return;}
    // Exercise the real launcher for every manifest entry, including new games.
    for(const mobile of (process.argv.includes('--console-only')?[]:[false,true])) for(const [index,game] of catalog.games.entries()) {
      const label=`launcher-${game.id}-${mobile?'mobile':'desktop'}`;
      const report={label,errors:[],warnings:[],failedRequests:[],checks:[]};reports.push(report);
      const target=await (await fetch(`${endpoint}/json/new?about:blank`,{method:'PUT'})).json();
      const page=new CDP(target.webSocketDebuggerUrl);await page.open;
      const responses=new Map();
      page.on('Runtime.exceptionThrown',p=>report.errors.push(p.exceptionDetails.text));
      page.on('Runtime.consoleAPICalled',p=>{
        if(p.type==='error')report.errors.push(p.args.map(arg=>arg.value ?? arg.description).join(' '));
        if(p.type==='warning')report.warnings.push(p.args.map(arg=>arg.value ?? arg.description).join(' '));
      });
      page.on('Network.responseReceived',p=>{
        responses.set(p.response.url,p.response.status);
        if(p.response.url.startsWith(base.href) && p.response.status>=400 && !p.response.url.endsWith('/favicon.ico'))
          report.failedRequests.push({url:p.response.url,status:p.response.status});
      });
      try {
        await page.call('Page.enable');await page.call('Runtime.enable');await page.call('Network.enable');await page.uninstalled();
        await page.call('Network.setCacheDisabled',{cacheDisabled:true});
        await page.call('Emulation.setDeviceMetricsOverride',{width:mobile?390:1280,height:mobile?844:1000,deviceScaleFactor:1,mobile});
        await page.call('Emulation.setTouchEmulationEnabled',{enabled:mobile,maxTouchPoints:5});
        async function waitFor(expression) {
          for(let i=0;i<150;i++){if(await page.eval(expression))return;await delay(100);}
          throw new Error(`Timed out: ${expression}`);
        }
        async function press(code,key,value) {
          await page.call('Input.dispatchKeyEvent',{type:'keyDown',code,key,windowsVirtualKeyCode:value});await delay(100);
          await page.call('Input.dispatchKeyEvent',{type:'keyUp',code,key,windowsVirtualKeyCode:value});
          // The release must reach the fixed-step console before the next
          // press, even while a software GPU is compiling the display passes.
          await page.eval('new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(()=>resolve(true))))');
          await delay(50);
        }
        await page.call('Page.navigate',{url:base.href});
        await waitFor('document.querySelector("#status")?.textContent==="Launcher" && document.querySelector("#startup")?.hidden');
        assert.equal(await page.eval('document.documentElement.dataset.build'),build.id,'The console must be given the id in build.json');
        if(index===0) {
          await delay(100);
          const shot=await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false});
          fs.writeFileSync(path.join(out,`launcher-${mobile?'mobile':'desktop'}.png`),Buffer.from(shot.data,'base64'));
        }
        await page.eval('document.querySelector("#screen").focus()');
        if(game.role==='diagnostic'){
          for(const entry of catalog.games.filter(g=>g.role==='game'))await press('ArrowDown','ArrowDown',40);
          await press('KeyN','n',78);
          for(let i=0;i<=catalog.games.filter(g=>g.role==='diagnostic').findIndex(g=>g.id===game.id);i++)await press('ArrowDown','ArrowDown',40);
        }else for(let i=0;i<catalog.games.filter(g=>g.role==='game').findIndex(g=>g.id===game.id);i++)await press('ArrowDown','ArrowDown',40);
        await press('KeyN','n',78);
        await waitFor(`document.querySelector('#status')?.textContent===${JSON.stringify(game.name)} && new URL(location.href).searchParams.get('game')===${JSON.stringify(game.id)}`);
        assert.equal(await page.eval('document.querySelector("#status").textContent'),game.name);
        for(const file of [`${game.id}.js`,`${game.id}.wasm`])
          assert.equal(responses.get(new URL(file,assetBase).href),200,file);
        await press('Enter','Enter',13);await delay(250);
        const size=await page.eval('(() => {const r=document.querySelector("#screen").getBoundingClientRect();return {width:r.width,height:r.height};})()');
        assert(Math.abs(size.height-size.width*240/320)<.001);
        const shot=await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false});
        fs.writeFileSync(path.join(out,`${label}.png`),Buffer.from(shot.data,'base64'));
        report.checks.push('selected through catalog launcher, descriptor and module HTTP 200, 4:3 canvas scale');report.passed=true;
      } catch(error){report.failure=error.stack;console.error(`${label}: ${error.message}`);}
      finally {
        await page.call('Page.navigate',{url:'about:blank'}).catch(()=>{});page.close();
        await fetch(`${endpoint}/json/close/${target.id}`).catch(()=>{});
        fs.writeFileSync(path.join(out,'report.json'),JSON.stringify(reports,null,2));
        console.log(JSON.stringify(report));
      }
    }
    if(process.argv.includes('--catalog-only')){assert(reports.every(r=>r.passed && !r.errors.length && !r.failedRequests.length),'Catalog checks failed');return;}
    const source = await (await fetch(new URL('player.js',assetBase))).text();
    const readyLine = source.split('\n').findIndex(line => /id=nextId;/.test(line));
    assert(readyLine>=0, 'Cannot locate initialization checkpoint');
    for (const game of ['phosphor-run','rosey-chop']) for (const mobile of [false,true]) {
      const label = `${game}-${mobile?'mobile':'desktop'}`;
      const report = { label, errors:[], warnings:[], failedRequests:[], linkRequests:[], destroys:[], checks:[] }; reports.push(report);
      const target = await (await fetch(`${endpoint}/json/new?about:blank`, { method:'PUT' })).json();
      const page = new CDP(target.webSocketDebuggerUrl); await page.open;
      page.on('Runtime.exceptionThrown', p => report.errors.push(p.exceptionDetails.exception?.description || p.exceptionDetails.text));
      page.on('Runtime.consoleAPICalled', p => {
        const values = p.args.map(arg=>arg.value ?? arg.description);
        if (values[0]==='PLATFORM_DESTROY') report.destroys.push(JSON.parse(values[1]));
        else if (p.type==='error') report.errors.push(values.join(' '));
        else if (p.type==='warning') report.warnings.push(values.join(' '));
      });
      page.on('Network.responseReceived', p => { if (p.response.status>=400) report.failedRequests.push({url:p.response.url,status:p.response.status}); });
      page.on('Network.loadingFailed', p => { if (!p.canceled) report.failedRequests.push({error:p.errorText}); });
      page.on('Network.requestWillBeSent', p => { if (new URL(p.request.url).pathname.startsWith('/api/')) report.linkRequests.push(p.request.url); });
      page.on('Debugger.paused', async p => {
        try {
          const result = await page.call('Debugger.evaluateOnCallFrame', { callFrameId:p.callFrames[0].callFrameId, expression:attachProbe });
          if (result.exceptionDetails) report.errors.push(JSON.stringify(result.exceptionDetails));
        } catch(error) { report.errors.push(error.message); }
        finally { await page.call('Debugger.resume').catch(()=>{}); }
      });
      await page.call('Page.enable');await page.call('Runtime.enable');await page.call('Network.enable');await page.call('Debugger.enable');
      await page.call('Network.setCacheDisabled', {cacheDisabled:true});
      // Attach once per document: every game shares this persistent runtime.
      // Pausing again on a launcher key press can swallow its CDP key release.
      // A reload clears the probe and enables the checkpoint again.
      await page.call('Debugger.setBreakpointByUrl', {url:new URL('player.js',assetBase).href,lineNumber:readyLine,condition:'!globalThis.__platformProbe'});
      await page.call('Page.addScriptToEvaluateOnNewDocument', {source:instrumentation});await page.uninstalled();
      await page.call('Emulation.setDeviceMetricsOverride', {width:mobile?390:1280,height:mobile?844:1000,deviceScaleFactor:1,mobile});
      await page.call('Emulation.setTouchEmulationEnabled', {enabled:mobile,maxTouchPoints:5});
      const state = () => page.eval('__platformProbe.state()');
      async function ready() {
        for(let i=0;i<150;i++) {
          if(await page.eval('!!globalThis.__platformProbe?.state().ready')) {await delay(250);return;}
          await delay(100);
        }
        throw new Error(`Initialization failed: ${await page.eval('document.querySelector("#status")?.textContent')}`);
      }
      async function click(selector,hold=70) {
        const point=await page.eval(`(() => {const e=document.querySelector(${JSON.stringify(selector)});e.scrollIntoView({block:'center'});const r=e.getBoundingClientRect();return {x:r.x+r.width/2,y:r.y+r.height/2};})()`);
        if(mobile) {
          await page.call('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[{...point,id:1}]});await delay(hold);
          await page.call('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});
        } else {
          await page.call('Input.dispatchMouseEvent',{type:'mousePressed',...point,button:'left',clickCount:1});await delay(hold);
          await page.call('Input.dispatchMouseEvent',{type:'mouseReleased',...point,button:'left',clickCount:1});
        }
      }
      async function key(code,key,value,hold=100) {
        const origin=await page.eval('({id:__platformProbe.state().id,screen:__platformProbe.state().screen,fullscreen:!!document.fullscreenElement,focus:document.hasFocus()})');
        await page.eval(`globalThis.__testKeyEvents=[];for(const type of ['keydown','keyup']){addEventListener(type,function delivered(event){if(event.code===${JSON.stringify(code)}){__testKeyEvents.push(type);removeEventListener(type,delivered,true);}},{capture:true});}`);
        async function delivered(type){
          let seen=false;
          for(let i=0;i<40;i++){
            seen=await page.eval(`__testKeyEvents.includes(${JSON.stringify(type)})`);
            if(seen)break;
            await delay(50);
          }
          assert(seen,`Chrome must deliver ${code} ${type}; origin=${JSON.stringify(origin)}; current=${JSON.stringify(await page.eval('({id:__platformProbe.state().id,screen:__platformProbe.state().screen,fullscreen:!!document.fullscreenElement,focus:document.hasFocus(),events:__testKeyEvents})'))}`);
        }
        // A CDP acknowledgement may precede DOM delivery while WASM loads.
        // Do not send release before the corresponding press has arrived.
        await page.call('Input.dispatchKeyEvent',{type:'keyDown',code,key,windowsVirtualKeyCode:value});await delivered('keydown');await delay(hold);
        await page.call('Input.dispatchKeyEvent',{type:'keyUp',code,key,windowsVirtualKeyCode:value});await delivered('keyup');await delay(120);
        assert(!(await state()).heldKeys.includes(code),`${code} must release after keyup`);
      }
      // GPU Check draws with the GPU service (docs/platform-api.md): the host's
      // ground and bar under the game's picture, the game's own target in the
      // centre, its outline on the picture's edge (in a browser, the frame's),
      // and the host's squares and caption over it after the game has handed
      // the context back in a hostile state.
      async function gpuService(filtered) {
        // Inspect the native colours just before the CRT samples the image.
        // Both routes must restore the target after the game's last draw.
        const seen=await page.eval(`(() => {
          const {runtime,crt}=__platformProbe,g=document.querySelector('#screen').getContext('webgl2'),p=new Uint8Array(320*240*4);
          function read(active){
            runtime._web_render(active);
            if(!!g.getParameter(g.FRAMEBUFFER_BINDING)!==!!active)throw Error('GPU service restored the wrong target');
            g.readPixels(0,0,320,240,g.RGBA,g.UNSIGNED_BYTE,p);
          }
          if(${filtered})crt.render({_web_render:read},0,false,false);else read(0);
          const at=(x,y)=>Array.from(p.slice((y*320+x)*4,(y*320+x)*4+3)).join(',');
          let caption=0;for(let y=214;y<228;y++)for(let x=110;x<210;x++)if(at(x,y)==='255,255,255')caption++;
          return {outline:[at(0,0),at(319,0),at(0,239),at(319,239),at(160,0),at(0,120)],squares:[at(3,3),at(316,3),at(3,236),at(316,236)],
            ground:at(20,20),bar:at(20,120),target:at(114,74),caption};})()`);
        assert.deepEqual(seen.outline,Array(6).fill('255,219,0'),'The game draws exactly to the edge of the picture it is given');
        assert.deepEqual(seen.squares,Array(4).fill('255,255,255'),'Host rectangles draw over the game after gpu_end');
        assert.equal(seen.ground,'16,24,40','Host drawing before gpu_begin lies under the game');
        assert.equal(seen.bar,'200,60,60');
        assert.equal(seen.target,'13,26,51','The game\'s own target is drawn one texel to a pixel');
        assert(seen.caption>40,`Interface text draws over the game after gpu_end (${seen.caption} pixels)`);
        report.checks.push('GPU service: host under, game\'s own target and picture edge, host over');
      }
      async function capture(name) {
        // A game drawing with the GPU service shares the context's error flag
        // (include/chirky_gpu.h); what is asserted is that this frame raises none.
        const running=(await state()).id;
        const shared=catalog.games.find(entry=>entry.id===running)?.gpu
          ? `{const g=document.querySelector('#screen').getContext('webgl2');for(let i=0;i<16 && g.getError();i++);}` : '';
        const pixels=await page.eval(`(() => {${shared}__platformProbe.render();const c=document.querySelector('#screen'),g=c.getContext('webgl2'),p=new Uint8Array(c.width*c.height*4);g.readPixels(0,0,c.width,c.height,g.RGBA,g.UNSIGNED_BYTE,p);let hash=2166136261,lit=0;const colors=new Set();for(let i=0;i<p.length;i+=4){hash=Math.imul(hash^p[i],16777619);hash=Math.imul(hash^p[i+1],16777619);hash=Math.imul(hash^p[i+2],16777619);if(p[i]||p[i+1]||p[i+2])lit++;colors.add((p[i]<<16)|(p[i+1]<<8)|p[i+2]);}const r=c.getBoundingClientRect();return {hash:hash>>>0,lit,colors:colors.size,glError:g.getError(),rect:{x:r.x,y:r.y,width:r.width,height:r.height},overflow:document.documentElement.scrollWidth>innerWidth,touchVisible:getComputedStyle(document.querySelector('.touch')).display!=='none'};})()`);
        // The input table uses flat bitmap cells; a touch-only row has fewer
        // colours than the illustrated menus. C tests verify its labels/highlights.
        // The plainest game screen, Circuit Clash waiting for players, is nine
        // flat colours now that no black margin surrounds it.
        const inputTable=(await state()).screen===3;
        assert.equal(pixels.glError,0);assert(pixels.lit>1000 && pixels.colors>(inputTable?5:7),`${name}: blank canvas (${pixels.lit} lit, ${pixels.colors} colours)`);assert(!pixels.overflow,'Horizontal page overflow');
        await page.eval('window.scrollTo(0,0)');
        const screenshot=await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false});
        fs.writeFileSync(path.join(out,`${label}-${name}.png`),Buffer.from(screenshot.data,'base64'));
        report[name]=pixels;return pixels;
      }
      try {
        console.log(`Checking ${label}`);
        await page.call('Storage.clearDataForOrigin',{origin:base.origin,storageTypes:'local_storage'});
        await page.call('Page.navigate',{url:new URL(`?game=${game}`,base).href});await ready();
        if(mobile){
          const tap=async selector=>{await click(selector);await delay(160);};
          assert.equal((await state()).inputOptions,3);
          await page.eval('__platformProbe.shell._web_console_launch(-1)');await delay(200);
          for(const entry of catalog.games.filter(g=>g.role==='game'))await tap('[data-button="3"]');
          await tap('[data-button="4"]');assert.equal((await state()).screen,1);
          await capture('touch-settings-no-input-devices');
          await page.eval(`globalThis.__mobileMenuPad={id:'Mobile USB test pad',index:0,connected:true,mapping:'standard',buttons:Array.from({length:16},()=>({pressed:false,value:0})),axes:[0,0]};Object.defineProperty(navigator,'getGamepads',{configurable:true,value:()=>[__mobileMenuPad]});`);await delay(150);
          await tap('[data-button="2"]');await tap('[data-button="4"]');
          assert.equal((await state()).screen,2);await capture('touch-input-settings');
          await tap('[data-button="4"]');assert.equal((await state()).screen,3);
          await capture('touch-input-test');
          await page.eval('Object.defineProperty(navigator,"getGamepads",{configurable:true,value:()=>[]})');await delay(150);
          assert.equal((await state()).screen,1,'Disconnecting the last device leaves unavailable Input Settings');
          await key('ArrowUp','ArrowUp',38);assert.equal((await state()).inputOptions,0);
          await tap('[data-button="4"]');assert.equal((await state()).screen,2);
          await tap('[data-button="4"]');assert.equal((await state()).screen,3);
          await capture('touch-keyboard-detected');
          await key('F1','F1',112);
          await tap('[data-button="3"]');
          await capture('touch-keyboard-mapping-menu');
          for(let profile=1;profile<=2;profile++){
            await tap('[data-button="4"]');assert.equal((await state()).capture,1,'Keyboard mapping is available after keyboard use');
            await capture(`touch-map-keyboard-${profile}`);
            await key('F1','F1',112);await tap('[data-button="3"]');
          }
          await tap('[data-button="4"]');assert.equal((await state()).screen,1);
          await page.call('Page.navigate',{url:new URL(`?game=${game}`,base).href});await ready();
        }
        if(!mobile){
          await checkPhosphor(page);
          report.checks.push('RGB666 wire levels, phosphor decay and history reset');
        }
        report.initial=await state();assert.equal(report.initial.assetSounds,game==='phosphor-run'?8:7);
        assert(report.initial.callbacks.every(([,type])=>type==='function'));
        const title=await capture('title');assert.equal(title.touchVisible,mobile);
        if(mobile)await click('[data-button="4"]');else{await click('#screen');await key('KeyN','n',78);}
        if(game==='phosphor-run') {
          // The level introduction lasts 130 simulation ticks and consumes input.
          // Allow it to finish and the player to land before testing jump/dash audio.
          const targetTicks=(await state()).ticks+160;
          for(let i=0;i<150 && (await state()).ticks<targetTicks;i++)await delay(100);
          assert((await state()).ticks>=targetTicks,'Level introduction did not advance');
        }
        await delay(250);const playing=await capture('playing');assert.notEqual(playing.hash,title.hash);
        assert.equal(report.initial.audit.programsCreated,7,'Five CRT passes plus rectangle and sprite programs');
        const playingPrograms=(await state()).audit.programsCreated;
        assert.equal(playingPrograms,game==='phosphor-run'?8:7,
          'The robot lazily creates exactly one mesh program on its first draw');
        if(mobile){await click('[data-button="1"]',350);await click('[data-button="4"]');await click('[data-button="5"]');}
        else{await key('ArrowRight','ArrowRight',39,350);await key('KeyM','m',77);await key('KeyN','n',78);}
        await delay(200);await capture('input');report.afterInput=await state();
        assert(report.afterInput.masks.some(mask=>mask&2));assert(report.afterInput.masks.some(mask=>mask&(1<<4)));
        assert.equal(report.afterInput.audioState,'running');assert(report.afterInput.assetPlays>0 && report.afterInput.audit.starts>0);
        report.checks.push('title, gameplay, directional/action input, decoded asset sounds played');
        await click('#screen');await key('Escape','Escape',27);
        assert((await state()).paused);const ticks=(await state()).ticks;await delay(250);assert.equal((await state()).ticks,ticks);
        await key('KeyM','m',77);await delay(150);assert(!(await state()).paused && (await state()).ticks>ticks);
        report.checks.push('shared pause menu freezes updates and Secondary resumes');
        // Fullscreen is requested inside the shared Settings menu below. Enter
        // it here with the screen gesture to verify pause/return preserve it.
        const point=await page.eval(`(()=>{const r=document.querySelector('#screen').getBoundingClientRect();return {x:r.x+20,y:r.y+20};})()`);
        if(mobile){
          await click('#screen');await delay(60);await click('#screen');
        }else{
          await page.call('Input.dispatchMouseEvent',{type:'mousePressed',...point,button:'left',clickCount:2});
          await page.call('Input.dispatchMouseEvent',{type:'mouseReleased',...point,button:'left',clickCount:2});
        }
        await delay(200);
        assert.equal(await page.eval('document.fullscreenElement?.id'),'player');
        const original=await page.eval('globalThis.__originalCanvas=document.querySelector("#screen");globalThis.__originalGL=__originalCanvas.getContext("webgl2");true');assert(original);
        if((await state()).screen===5)await key('KeyM','m',77);
        await page.eval(`globalThis.__menuPad={id:'Standard test pad',mapping:'standard',buttons:Array.from({length:16},(_,i)=>({pressed:i===8})),axes:[0,0]};Object.defineProperty(navigator,'getGamepads',{configurable:true,value:()=>[__menuPad]});`);await delay(130);
        await page.eval('__menuPad.buttons[8].pressed=false');await delay(130);
        assert.equal((await state()).screen,5);
        await key('ArrowDown','ArrowDown',40);await key('KeyN','n',78);await delay(250);
        assert.equal((await state()).screen,0);assert.equal((await state()).id,'launcher');
        const unloaded=await state();
        assert.equal(unloaded.audit.texturesCreated-unloaded.audit.texturesDeleted,persistentTextureCount(unloaded.audit),'Only CRT, launcher and cached font textures should remain');
        assert.equal(await page.eval('document.fullscreenElement?.id'),'player');
        assert(await page.eval('document.querySelector("#screen")===__originalCanvas && __originalCanvas.getContext("webgl2")===__originalGL'));
        report.checks.push('in-console return keeps canvas, WebGL context and fullscreen alive');
        await key('Escape','Escape',27);assert.equal((await state()).screen,0,'Menu must not bypass the launcher Settings entry');
        const launchGames=catalog.games.filter(g=>g.role==='game');
        // Physical keyboard use exposes mapping in desktop and touch layouts.
        assert.equal((await state()).inputOptions,0);
        for(let i=launchGames.findIndex(g=>g.id===game);i<launchGames.length;i++)await key('ArrowDown','ArrowDown',40);
        await key('KeyN','n',78);assert.equal((await state()).screen,1);
        await key('KeyN','n',78);assert.equal((await state()).screen,2);
        await page.eval('Object.defineProperty(navigator,"getGamepads",{configurable:true,value:()=>[]})');await delay(150);
        await key('KeyN','n',78);assert.equal((await state()).screen,3);
        await key('F1','F1',112);
        await capture('no-usb-controller');
        for(let i=0;i<3;i++)await key('ArrowDown','ArrowDown',40);
        await key('KeyN','n',78);assert.equal((await state()).screen,1,'Without USB devices the fourth input-menu entry is Back');
        await key('KeyN','n',78);assert.equal((await state()).screen,2);
        await key('ArrowDown','ArrowDown',40);await key('KeyN','n',78);assert.equal((await state()).capture,1);
        // Cancel a partial draft. It must not reach browser storage.
        await key('KeyA','a',65);await key('F1','F1',112);assert.equal((await state()).capture,-1);
        assert.equal(await page.eval('localStorage.getItem("chirky.inputs.v1")'),null);
        await key('ArrowDown','ArrowDown',40);await key('KeyN','n',78);assert.equal((await state()).capture,1);
        await key('F1','F1',112);await key('ArrowUp','ArrowUp',38);
        await key('KeyN','n',78);
        await key('ArrowLeft','ArrowLeft',37);await key('ArrowLeft','ArrowLeft',37); // duplicate rejected
        for(const [code,k,v] of [['ArrowRight','ArrowRight',39],['ArrowUp','ArrowUp',38],['ArrowDown','ArrowDown',40],['KeyQ','q',81],['KeyM','m',77],['Enter','Enter',13],['Escape','Escape',27]])await key(code,k,v);
        assert.equal((await state()).capture,-1);
        assert.deepEqual(await page.eval('JSON.parse(localStorage.getItem("chirky.inputs.v1")).keys'),['ArrowLeft','ArrowRight','ArrowUp','ArrowDown','KeyQ','KeyM','Enter','Escape']);
        assert.equal(await page.eval('document.querySelector("#key-help-4").textContent'),'Q','Keyboard guide must reflect a remapped Primary key');
        const settingsShot=await page.call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false});
        fs.writeFileSync(path.join(out,`${label}-settings.png`),Buffer.from(settingsShot.data,'base64'));
        // Raw USB gamepad: map button AND axis events through the actual C wizard.
        await page.eval(`globalThis.__pad={id:'USB SNES test adapter',index:0,connected:true,mapping:'',buttons:Array.from({length:10},()=>({pressed:false,value:0})),axes:[0,0]};Object.defineProperty(navigator,'getGamepads',{configurable:true,value:()=>[__pad]});`);
        await delay(150);
        await key('ArrowDown','ArrowDown',40);await key('ArrowDown','ArrowDown',40);
        await capture('usb-controller-menu');
        await key('KeyQ','q',81);assert.equal((await state()).capture,-1);
        await capture('controller-profile');
        await key('KeyQ','q',81);
        assert.equal(await page.eval('Object.values(JSON.parse(localStorage.getItem("chirky.controllers.v2")))[0].type'),'snes');
        assert.equal(await page.eval('__platformProbe.shell.onButtonLabel(4)'), 'Q');
        await key('KeyQ','q',81);
        await page.eval('__pad.buttons[3]={pressed:true,value:1}');await delay(150);
        await page.eval('__pad.buttons[3]={pressed:false,value:0}');await delay(150);
        assert.equal(await page.eval('__platformProbe.shell.onButtonLabel(4)'), 'B');
        await key('ArrowDown','ArrowDown',40);await key('KeyQ','q',81);assert.equal((await state()).capture,0);
        for(const [kind,code,direction] of [[2,0,-1],[2,0,1],[2,1,-1],[2,1,1],[1,1,0],[1,0,0],[1,9,0],[1,8,0]]){
          await page.eval(kind===2?`__pad.axes[${code}]=${direction}`:`__pad.buttons[${code}]={pressed:true,value:1}`);await delay(130);
          await page.eval(kind===2?`__pad.axes[${code}]=0`:`__pad.buttons[${code}]={pressed:false,value:0}`);await delay(130);
        }
        assert.equal((await state()).capture,-1);
        assert.equal(await page.eval('Object.values(JSON.parse(localStorage.getItem("chirky.controllers.v2")))[0].bindings.length'),8);
        assert.equal(await page.eval('Object.values(JSON.parse(localStorage.getItem("chirky.controllers.v2")))[0].type'),'generic');
        await key('KeyM','m',77); // Profile options -> input settings.
        for(let i=0;i<3;i++)await key('ArrowUp','ArrowUp',38);
        await key('KeyQ','q',81);assert.equal((await state()).screen,3);
        await page.eval(`globalThis.__pad2={...__pad,index:1,buttons:Array.from({length:10},()=>({pressed:false,value:0})),axes:[0,0]};Object.defineProperty(navigator,'getGamepads',{configurable:true,value:()=>[__pad,__pad2]});__pad.buttons[1]={pressed:true,value:1};__pad2.axes[0]=-1;`);
        await page.call('Input.dispatchKeyEvent',{type:'keyDown',code:'KeyQ',key:'q',windowsVirtualKeyCode:81});
        await page.call('Input.dispatchKeyEvent',{type:'keyDown',code:'KeyF',key:'f',windowsVirtualKeyCode:70});await delay(150);
        await capture('all-input-devices');
        await page.call('Input.dispatchKeyEvent',{type:'keyUp',code:'KeyQ',key:'q',windowsVirtualKeyCode:81});
        await page.call('Input.dispatchKeyEvent',{type:'keyUp',code:'KeyF',key:'f',windowsVirtualKeyCode:70});
        await page.eval('__pad.buttons[1]={pressed:false,value:0};Object.defineProperty(navigator,"getGamepads",{configurable:true,value:()=>[__pad]})');await delay(150);
        await capture('input-device-disconnected');
        await page.eval(`globalThis.__snes={id:'SNES table test',index:2,connected:true,mapping:'standard',buttons:Array.from({length:16},()=>({pressed:false,value:0})),axes:[0,0]};Object.defineProperty(navigator,'getGamepads',{configurable:true,value:()=>[__snes]})`);await delay(150);
        await capture('input-table-snes-idle');
        await page.eval('__snes.buttons[0]={pressed:true,value:1};__snes.buttons[14]={pressed:true,value:1}');await delay(150);
        await capture('input-table-snes-pressed');
        await page.eval(`globalThis.__gp2040={id:'GP2040-CE (Generic) (Vendor: 10c4 Product: 82c0)',index:3,connected:true,mapping:'',buttons:Array.from({length:32},()=>({pressed:false,value:0})),axes:[.0039216,.0039216,.0039216,0,0,.0039216,0,0,0,1.2857144]};Object.defineProperty(navigator,'getGamepads',{configurable:true,value:()=>[__gp2040]})`);
        for(const [code,mask] of [[18,1],[19,2],[16,4],[17,8]]){
          await page.eval(`__gp2040.buttons.forEach((b,i)=>{b.pressed=i===${code};b.value=Number(b.pressed)})`);await delay(150);
          assert.equal((await state()).inputs,mask,'GP2040 D-pad reaches the console');
          await capture(`input-table-gp2040-${code}`);
        }
        await page.eval('Object.defineProperty(navigator,"getGamepads",{configurable:true,value:()=>[__snes]})');
        await page.eval('__snes.buttons[0]={pressed:false,value:0};__snes.buttons[14]={pressed:false,value:0};__snes.buttons[8]={pressed:true,value:1}');await delay(150);
        assert.equal((await state()).screen,3); // A short Menu press remains testable.
        await delay(1200);assert.equal((await state()).screen,2);
        await page.eval('__snes.buttons[8]={pressed:false,value:0}');await delay(150);
        assert.equal((await state()).screen,2); // Holding Menu only leaves the test screen.
        await page.eval('Object.defineProperty(navigator,"getGamepads",{configurable:true,value:()=>[__pad]})');await delay(150);
        // Secondary on this otherwise-unrecognized adapter returns through menus.
        for(let i=0;i<2;i++){
          await page.eval('__pad.buttons[0]={pressed:true,value:1}');await delay(130);
          await page.eval('__pad.buttons[0]={pressed:false,value:0}');await delay(130);
        }
        assert.equal((await state()).screen,0);
        await page.eval('Object.defineProperty(navigator,"getGamepads",{configurable:true,value:()=>[]})');
        // Settings includes browser capabilities, without Pi display placement.
        await key('KeyQ','q',81);
        const diagnostics=catalog.games.filter(g=>g.role==='diagnostic').length;
        for(let i=0;i<1+diagnostics;i++)await key('ArrowDown','ArrowDown',40);
        if(mobile){
          await click('[data-button="4"]');await delay(200);assert(!await page.eval('!!document.fullscreenElement'));
          // Prior gestures must not lend activation to the next touch-down.
          for(let i=0;i<70 && await page.eval('navigator.userActivation.isActive');i++)await delay(100);
          assert(!await page.eval('navigator.userActivation.isActive'));
          await click('[data-button="4"]',180);await delay(200);
          assert.equal(await page.eval('document.fullscreenElement?.id'),'player','Touch menu fullscreen must work after activation expires');
        }else{
          await key('KeyQ','q',81);await delay(200);assert(!await page.eval('!!document.fullscreenElement'));
          await key('KeyQ','q',81);await delay(200);assert.equal(await page.eval('document.fullscreenElement?.id'),'player');
        }
        await key('ArrowDown','ArrowDown',40);await key('KeyQ','q',81);assert((await state()).muted);
        assert.equal((await state()).activeSounds,0);await key('KeyQ','q',81);assert(!(await state()).muted);
        await key('ArrowDown','ArrowDown',40);
        // One row steps Sony (the default), Ferguson, off and round again.
        const filtered=await capture('crt-on');
        await key('KeyQ','q',81);
        assert.equal(await page.eval('localStorage.getItem("chirky.crt.v1")'),'ferguson');
        const ferguson=await capture('crt-ferguson');
        assert.deepEqual(ferguson.rect,filtered.rect);
        await key('KeyQ','q',81);
        assert.equal(await page.eval('localStorage.getItem("chirky.crt.v1")'),'off');
        assert.equal(await page.eval('document.querySelector("#screen").width'),320);
        const unfiltered=await capture('crt-off');
        assert.deepEqual(unfiltered.rect,filtered.rect);
        await key('KeyQ','q',81);
        assert.equal(await page.eval('localStorage.getItem("chirky.crt.v1")'),'sony');
        assert.equal(await page.eval('document.querySelector("#screen").width'),Math.round(filtered.rect.width));
        // Leave a choice that is not the default, for the reload below to find.
        await key('KeyQ','q',81);
        assert.equal(await page.eval('localStorage.getItem("chirky.crt.v1")'),'ferguson');
        report.checks.push('CRT off, Sony and Ferguson keep the same layout');
        await key('KeyM','m',77);
        // Leaving Settings preserves its launcher row; scroll back to the game.
        for(let i=launchGames.findIndex(g=>g.id===game);i<launchGames.length;i++)await key('ArrowUp','ArrowUp',38);
        await key('KeyQ','q',81);
        for(let i=0;i<150 && (await state()).id==='launcher';i++)await delay(100);
        assert.equal((await state()).id,game);
        assert(await page.eval('document.querySelector("#screen")===__originalCanvas && __originalCanvas.getContext("webgl2")===__originalGL'));
        assert.equal(await page.eval('document.fullscreenElement?.id'),'player');
        const full=await capture('fullscreen');assert(Math.abs(full.rect.height-full.rect.width*240/320)<.001);
        if(mobile){
          await page.call('Emulation.setDeviceMetricsOverride',{width:844,height:390,deviceScaleFactor:1,mobile:true});await delay(200);
          const landscape=await capture('fullscreen-landscape');assert(Math.abs(landscape.rect.height-landscape.rect.width*240/320)<.001);
          assert(await page.eval('Array.from(document.querySelectorAll(".touch button")).every(e=>{const r=e.getBoundingClientRect();return r.left>=0 && r.top>=0 && r.right<=innerWidth && r.bottom<=innerHeight;})'),'Fullscreen touch controls must stay onscreen');
          const pad=await page.eval(`(()=>{const r=document.querySelector('.dpad').getBoundingClientRect();return {x:r.x+r.width/2,y:r.y+r.height/2};})()`);
          const action=await page.eval(`(()=>{const r=document.querySelector('[data-button="4"]').getBoundingClientRect();return {x:r.x+r.width/2,y:r.y+r.height/2,id:2};})()`);
          const thumb=(x,y)=>({x:pad.x+x,y:pad.y+y,id:1});
          await page.call('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[thumb(-70,0)]});
          const thumbState=await state();
          assert.equal(thumbState.inputs,1,`The area just outside the visible cross accepts a thumb (keys=${thumbState.heldKeys}; touch=${thumbState.heldTouches})`);
          await page.call('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[thumb(-70,0),action]});
          await page.eval(`document.querySelector('.dpad').addEventListener('pointermove',event=>{globalThis.__lastDpadMove={x:event.clientX,y:event.clientY};})`);
          async function moveThumb(x,y){
            const point=thumb(x,y);
            await page.eval('globalThis.__lastDpadMove=null');
            await page.call('Input.dispatchTouchEvent',{type:'touchMove',touchPoints:[point,action]});
            // CDP can acknowledge before Chrome delivers its coalesced move.
            // Wait for the DOM event, then independently assert the input mask.
            let delivered=false;
            for(let i=0;i<40;i++){
              delivered=await page.eval(`!!globalThis.__lastDpadMove && Math.abs(__lastDpadMove.x-${point.x})<.5 && Math.abs(__lastDpadMove.y-${point.y})<.5`);
              if(delivered)break;
              await delay(50);
            }
            assert(delivered,'Chrome must deliver the requested D-pad pointer move');
          }
          for(const [x,y,bits] of [[-44,-44,5],[0,-44,4],[44,-44,6],[44,0,2],[44,44,10],[0,44,8],[-44,44,9],[-44,0,1],[0,0,0],[100,0,2]]){
            await moveThumb(x,y);
            assert.equal((await state()).inputs,bits|16,'A captured thumb steers while the other holds Primary');
          }
          await moveThumb(-44,-44);
          await capture('diagonal-touch');
          // For a partial touchEnd, CDP takes the contact being released.
          await page.call('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[thumb(-44,-44)]});
          assert.equal((await state()).inputs,16,'Releasing the D-pad preserves the action finger');
          await page.call('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});
          assert.equal((await state()).inputs,0);
          await page.call('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[thumb(44,44)]});
          await page.call('Input.dispatchTouchEvent',{type:'touchCancel',touchPoints:[]});
          assert.equal((await state()).inputs,0,'Touch cancellation releases both directions');
          report.checks.push('sliding eight-way D-pad, neutral centre, forgiving edge, capture outside pad, concurrent action and cancellation');
          await page.call('Emulation.setDeviceMetricsOverride',{width:390,height:844,deviceScaleFactor:1,mobile:true});await delay(150);
        }
        report.checks.push('shared keyboard/USB mapping wizard, duplicate rejection, cancel, controller navigation, fullscreen setting, mute');
        // A fresh module in the same page has its title/audio/assets restored.
        assert.equal((await state()).assetSounds,report.initial.assetSounds);
        rendererPrograms((await state()).audit,playingPrograms,false);
        if(game==='phosphor-run' && !mobile) {
          const pendingGame=catalog.games.find(entry=>entry.role==='game' && entry.id!==game);
          let heldRequest;
          const hold=p=>{heldRequest=p.requestId;};page.on('Fetch.requestPaused',hold);
          await page.call('Fetch.enable',{patterns:[{urlPattern:`*${pendingGame.id}.wasm`,requestStage:'Request'}]});
          await page.eval(`__platformProbe.runtime._web_console_launch(${catalog.games.indexOf(pendingGame)})`);
          for(let i=0;i<100 && !heldRequest;i++)await delay(50);
          assert(heldRequest,'Game WASM download should be pending');
          await key('F1','F1',112);assert.equal((await state()).id,'launcher');
          await page.call('Fetch.continueRequest',{requestId:heldRequest});
          await page.call('Fetch.disable');page.off('Fetch.requestPaused',hold);await delay(300);
          assert.equal((await state()).id,'launcher');assert.equal((await state()).loading,false);
          report.checks.push('cancelled WASM download cannot activate a game later');
          // This test exercises module lifetime without a LAN world director.
          // The director transport has its own integration suite.
          await page.eval('globalThis.__connectDirector=__platformProbe.runtime.onDirectorConnect;__platformProbe.runtime.onDirectorConnect=()=>false');
          // Different C modules export overlapping globals. Exercise all of them
          // twice in one host to catch symbol collisions and stale game resources.
          for(let cycle=0;cycle<2;cycle++)for(const entry of catalog.games) {
            await key('F1','F1',112);
            await page.eval(`__platformProbe.runtime._web_console_launch(${catalog.games.indexOf(entry)})`);
            for(let i=0;i<150 && ((await state()).loading || (await state()).id!==entry.id);i++)await delay(100);
            assert.equal((await state()).id,entry.id);
            rendererPrograms((await state()).audit,playingPrograms,entry.gpu);
            assert(await page.eval('__platformProbe.runtime===__platformProbe.shell && document.querySelector("#screen")===__originalCanvas'));
            await capture(`switch-${cycle}-${entry.id}`);
            if(entry.id==='gpu-check')await gpuService(cycle===1);
            await key('KeyQ','q',81);await delay(100);
            await key('F1','F1',112);
            const destination=entry.role==='diagnostic'?1:0;
            assert.equal((await state()).screen,destination);
            assert.equal((await state()).audit.texturesCreated-(await state()).audit.texturesDeleted,persistentTextureCount((await state()).audit),
              'Game textures are released; CRT, launcher and cached fonts remain');
            rendererPrograms((await state()).audit,playingPrograms,false);
          }
          await page.eval('__platformProbe.runtime.onDirectorConnect=__connectDirector');
          await page.eval(`__platformProbe.runtime._web_console_launch(${catalog.games.findIndex(entry=>entry.id===game)})`);
          for(let i=0;i<150 && (await state()).id!==game;i++)await delay(100);
          assert.equal((await state()).id,game);
          report.checks.push('all games twice in one host, isolated module symbols, one renderer and balanced textures');
        }
        await page.call('Page.reload');await delay(200);await ready();
        assert.equal(await page.eval('JSON.parse(localStorage.getItem("chirky.inputs.v1")).keys[4]'),'KeyQ');
        assert.equal(await page.eval('document.querySelector("#key-help-4").textContent'),'Q','Keyboard guide must restore the saved mapping');
        assert.equal(await page.eval('Object.values(JSON.parse(localStorage.getItem("chirky.controllers.v2"))).length'),1);
        assert.equal(await page.eval('localStorage.getItem("chirky.crt.v1")'),'ferguson');
        await capture('restarted');
        report.lifecycle=await page.eval('JSON.parse(sessionStorage.getItem("platform-browser-lifecycle")||"[]")');
        assert(report.lifecycle.filter(e=>e.event==='destroy-end').length>=2);
        report.checks.push('module teardown and relaunch; keyboard/controller bindings survive reload');
        report.passed=true;
      } catch(error) {report.failure=error.stack;console.error(`${label}: ${error.message}`);}
      finally {
        await page.call('Page.navigate',{url:'about:blank'}).catch(()=>{});page.close();
        await fetch(`${endpoint}/json/close/${target.id}`).catch(()=>{});
        fs.writeFileSync(path.join(out,'report.json'),JSON.stringify(reports,null,2));
        console.log(JSON.stringify({label,passed:report.passed||false,checks:report.checks,errors:report.errors,warnings:report.warnings,failedRequests:report.failedRequests}));
      }
    }
    assert(reports.every(r=>r.passed && !r.errors.length && !r.failedRequests.some(request=>!request.url?.endsWith('/favicon.ico'))),'See report.json for failures');
    const asked=reports.flatMap(r=>r.linkRequests||[]);
    assert(workshopOffered || !asked.length,`A page no workshop served asked for one: ${asked[0]}`);
    console.log(workshopOffered?`Workshop link offered and used: ${asked.length} requests`:'No workshop offered: the page made no workshop request');
  } finally {
    if(browser){await browser.call('Browser.close').catch(()=>{});browser.close();}
    if(child.exitCode===null){await Promise.race([new Promise(resolve=>child.once('exit',resolve)),delay(3000)]);if(child.exitCode===null)child.kill();}
    assert.equal(path.dirname(profile),path.resolve(os.tmpdir()));
    fs.rmSync(profile,{recursive:true,force:true,maxRetries:10,retryDelay:200});
  }
  console.log(`All integrated browser checks passed. Artifacts: ${out}`);
}
if(require.main===module)main().catch(error=>{console.error(error);process.exitCode=1;});
module.exports={CDP,instrumentation,attachProbe};
