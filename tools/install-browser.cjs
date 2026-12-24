// The browser's installed copy, in a real Chrome with a profile of its own
// (web/README.md, "Installed copy"): install-browser.cjs [build folder].
// A site made here serves the build as one release and then as three later
// ones that differ in a file of the console and a file of one game, goes
// off the air, fails a file half-way through an update, and answers slowly.
const fs=require('node:fs'),os=require('node:os'),path=require('node:path'),http=require('node:http'),assert=require('node:assert/strict');
const {once}=require('node:events'),{spawn}=require('node:child_process');
const {CDP}=require('./platform-browser.cjs');
const {readPackage}=require('./web-package.cjs');
const {hash}=require('./build-manifest.cjs');
const {contentType,IMMUTABLE,ENTRY_CACHE}=require('./web-release.cjs');
const delay=ms=>new Promise(resolve=>setTimeout(resolve,ms));

// A site as the publisher lays one out: the entry and sw.js at the root and
// every release it has made under releases/<fingerprint of its build.json>/.
function createSite(root){
  const bundle=readPackage(root),releases=new Map(),state={current:null,offline:false,slow:0,broken:new Set(),asked:[]};
  // A release of this build with some files replaced: {name: text}.
  function release(id,changes={}){
    const files={...bundle.build.files};
    for(const [name,text] of Object.entries(changes)){assert(name in files,name);files[name]=hash(text);}
    const build=id?{...bundle.build,id,files}:bundle.build;
    const text=id?Buffer.from(JSON.stringify(build)):fs.readFileSync(path.join(bundle.root,'build.json'));
    const made={identity:hash(text),build,text,changes};
    releases.set(made.identity,made);return made;
  }
  const read=(made,name)=>name in made.changes?Buffer.from(made.changes[name]):fs.readFileSync(path.join(bundle.root,name));
  const server=http.createServer((request,response)=>{
    const name=decodeURIComponent(new URL(request.url,'http://localhost').pathname).slice(1) || 'index.html';
    state.asked.push(name);
    if(state.offline)return request.socket.destroy();
    const send=(body,type,cache)=>{response.writeHead(200,{'Content-Type':type,'Content-Length':body.length,'Cache-Control':cache});response.end(body);};
    const refuse=status=>{response.writeHead(status,{'Cache-Control':'no-store'});response.end('refused');};
    if(state.broken.has(name))return refuse(503);
    const now=state.current;
    if(name==='index.html'){
      const page=read(now,'index.html').toString();assert(page.includes('<head>') && !/<base\b/i.test(page));
      const entry=Buffer.from(page.replace('<head>',`<head>\n<base href="/releases/${now.identity}/">`));
      return void setTimeout(()=>send(entry,contentType(name),ENTRY_CACHE),state.slow);
    }
    if(name==='sw.js')return send(read(now,name),contentType(name),ENTRY_CACHE);
    const [,identity,file]=/^releases\/([0-9a-f]{64})\/(.+)$/.exec(name) || [],made=releases.get(identity);
    if(!made)return refuse(404);
    if(file==='build.json')return send(made.text,contentType(file),IMMUTABLE);
    if(!(file in made.build.files) || file.endsWith('.conf'))return refuse(404);
    send(read(made,file),contentType(file),IMMUTABLE);
  });
  return {bundle,server,state,release};
}

async function main(){
  const site=createSite(path.resolve(process.argv[2] || path.join(__dirname,'../build/web')));
  const {bundle,state}=site,catalog=JSON.parse(fs.readFileSync(path.join(bundle.root,'catalog.json')));
  const game=catalog.games.find(entry=>entry.role==='game');
  const consoleFile='style.css',gameFile=`${game.id}.js`;
  const text=name=>fs.readFileSync(path.join(bundle.root,name),'utf8');
  const first=site.release(null);
  const second=site.release('2222222',{[consoleFile]:text(consoleFile)+'\n/* second */\n',[gameFile]:text(gameFile)+'\n// second\n'});
  const third=site.release('3333333',{[consoleFile]:text(consoleFile)+'\n/* third */\n',[gameFile]:text(gameFile)+'\n// third\n'});
  const fourth=site.release('4444444',{[consoleFile]:text(consoleFile)+'\n/* fourth */\n',[gameFile]:text(gameFile)+'\n// fourth\n'});
  state.current=first;
  site.server.listen(0,'127.0.0.1');await once(site.server,'listening');
  const base=`http://127.0.0.1:${site.server.address().port}/`;
  const profile=fs.mkdtempSync(path.join(os.tmpdir(),'chirky-install-test-'));
  const child=spawn(process.env.CHROME || (process.platform==='win32'?'C:/Program Files/Google/Chrome/Application/chrome.exe':'google-chrome'),
    ['--headless','--no-sandbox','--no-first-run','--use-angle=swiftshader','--enable-unsafe-swiftshader','--remote-debugging-port=0',`--user-data-dir=${profile}`,'about:blank'],{windowsHide:true,stdio:'ignore'});
  let page;
  try{
    const portFile=path.join(profile,'DevToolsActivePort');for(let i=0;i<450&&!fs.existsSync(portFile);i++)await delay(100);
    const port=fs.readFileSync(portFile,'utf8').split('\n')[0];
    const tabs=await(await fetch(`http://127.0.0.1:${port}/json`)).json();page=new CDP(tabs.find(tab=>tab.type==='page').webSocketDebuggerUrl);
    await page.call('Page.enable');await page.call('Runtime.enable');await page.call('Network.enable');
    // Nothing here may come from the browser's ordinary cache: what starts
    // with the site off the air starts from the installed copy.
    await page.call('Network.setCacheDisabled',{cacheDisabled:true});
    const errors=[];page.on('Runtime.exceptionThrown',event=>errors.push(event.exceptionDetails.exception?.description || event.exceptionDetails.text));
    async function wait(expression,what=expression,seconds=30){
      for(let i=0;i<seconds*10;i++){if(await page.eval(expression))return;await delay(100);}
      throw new Error(`Timed out: ${what}`);
    }
    // Open the console, at its launcher or in a game, and say what started.
    async function visit(query='',status='Launcher'){
      await page.eval('globalThis.__earlierPage=true').catch(()=>{});
      await page.call('Page.navigate',{url:base+query});
      await wait(`!globalThis.__earlierPage && document.querySelector('#status')?.textContent===${JSON.stringify(status)} && document.querySelector('#startup').hidden`,`${query || 'the launcher'} started`);
      return page.eval(`({build:document.documentElement.dataset.build,release:document.baseURI,controlled:!!navigator.serviceWorker.controller})`);
    }
    // What this browser holds: the record, and every kept file by its key
    // and by the fingerprint of the bytes kept under it.
    const held=()=>page.eval(`(async()=>{
      const store=await caches.open('chirky-install-v1'),at=name=>new URL('~install/'+name,${JSON.stringify(base)}).href;
      const record=await store.match(at('installed')),files={};
      for(const request of await store.keys()){
        if(!request.url.startsWith(at('file/')))continue;
        const kept=await store.match(request);if(!kept)continue; // removed since it was listed
        const digest=await crypto.subtle.digest('SHA-256',await kept.arrayBuffer());
        files[request.url.slice(at('file/').length)]=[...new Uint8Array(digest)].map(byte=>byte.toString(16).padStart(2,'0')).join('');
      }
      return {record:record?await record.json():null,files};
    })()`);
    const installed=(made,games)=>wait(`(async()=>{const r=await (await caches.open('chirky-install-v1')).match(new URL('~install/installed',${JSON.stringify(base)}).href),record=r && await r.json();
      return record?.identity===${JSON.stringify(made.identity)} && ${JSON.stringify(games)}.every(id=>record.games.includes(id));})()`,`release ${made.build.id} installed`,90);
    // Every file the build lists for the console and the given games is
    // kept, each under its own fingerprint, and nothing else is. `ahead`:
    // files of a release that is not installed yet may be there too, so
    // that taking it again fetches only the rest.
    function wanted(made,games){
      const ids=Object.keys(made.build.games),out=new Set([made.identity]);
      for(const [name,digest] of Object.entries(made.build.files)){
        if(name.endsWith('.conf'))continue;
        const data=/^runtime\/games\/([^/]+)\//.exec(name),module=/^([^/]+)\.(?:js|wasm)$/.exec(name);
        const owner=data?data[1]:module && ids.includes(module[1])?module[1]:null;
        if(!owner || games.includes(owner))out.add(digest);
      }
      return out;
    }
    async function exact(made,games,label,ahead=null){
      const want=wanted(made,games),next=ahead?wanted(ahead,games):new Set();
      const kept=now=>Object.keys(now.files).filter(key=>!next.has(key) || want.has(key)).sort();
      // The installer writes its record and then removes what the build no
      // longer lists, so the record can be seen a moment before the last
      // old file goes. Give that removal time to finish before judging.
      let now=await held();
      for(let i=0;i<100 && kept(now).length>want.size;i++){await delay(100);now=await held();}
      assert.deepEqual([now.record.identity,now.record.id,now.record.held,[...now.record.games].sort()],[made.identity,made.build.id,false,[...games].sort()],label);
      for(const [key,digest] of Object.entries(now.files))assert.equal(digest,key,`${label}: a kept file is not the one its name says`);
      assert.deepEqual(kept(now),[...want].sort(),`${label}: the kept files are the build's`);
      return want.size;
    }
    const offAir=async on=>{state.offline=on;state.asked.length=0;await page.call('Network.clearBrowserCache');};
    const save='chirky.save.v1.'+game.id+'.install-check',saved=Buffer.from('kept through every update\n').toString('base64');

    // 1. A first visit starts from the site and installs the console.
    let shown=await visit();
    assert.deepEqual([shown.build,shown.release],[first.build.id,`${base}releases/${first.identity}/`]);
    await installed(first,[]);
    const consoleFiles=await exact(first,[],'first visit');
    await page.eval(`localStorage.setItem(${JSON.stringify(save)},${JSON.stringify(saved)})`);
    // A game is kept once it has been played.
    await visit(`?game=${game.id}`,game.name);await installed(first,[game.id]);
    const withGame=await exact(first,[game.id],'after a game');
    assert(withGame>consoleFiles);

    // 2. With the site off the air, the console and that game still start.
    await offAir(true);
    shown=await visit();
    assert.deepEqual([shown.build,shown.controlled],[first.build.id,true],'The installed console starts with no network');
    shown=await visit(`?game=${game.id}`,game.name);
    assert.equal(shown.build,first.build.id);
    assert(state.asked.length,'The site was asked, and did not answer');

    // 3. A new release is what the next visit starts, and it replaces the
    //    installed one, with the game that was being kept.
    await offAir(false);state.current=second;
    shown=await visit();
    assert.deepEqual([shown.build,shown.release],[second.build.id,`${base}releases/${second.identity}/`],'A new release starts on the next visit');
    await installed(second,[game.id]);await exact(second,[game.id],'after a new release');
    await offAir(true);
    assert.equal((await visit(`?game=${game.id}`,game.name)).build,second.build.id,'The new release starts with no network');

    // 4. An update that stops half-way leaves the installed build whole.
    await offAir(false);state.current=third;state.broken.add(`releases/${third.identity}/${gameFile}`);
    shown=await visit();
    assert.equal(shown.build,third.build.id);
    for(let i=0;i<300 && !state.asked.includes(`releases/${third.identity}/${gameFile}`);i++)await delay(100);
    assert(state.asked.includes(`releases/${third.identity}/${gameFile}`),'The update reached the file that fails');
    await delay(1500);await exact(second,[game.id],'after an interrupted update',third);
    await offAir(true);
    assert.equal((await visit()).build,second.build.id,'An interrupted update starts the build before it');
    assert.equal((await visit(`?game=${game.id}`,game.name)).build,second.build.id);
    // Mended, the next visit finishes it.
    await offAir(false);state.broken.clear();
    assert.equal((await visit()).build,third.build.id);
    await installed(third,[game.id]);await exact(third,[game.id],'after the update is finished');

    // 5. A forced reload goes round the installed copy to the site.
    await page.eval('globalThis.__earlierPage=true');
    await page.call('Page.reload',{ignoreCache:true});
    await wait(`!globalThis.__earlierPage && document.querySelector('#status')?.textContent==='Launcher' && document.querySelector('#startup').hidden`,'the forced reload started');
    assert.deepEqual(await page.eval(`[document.documentElement.dataset.build,!!navigator.serviceWorker.controller]`),[third.build.id,false]);
    await delay(1000);await exact(third,[game.id],'after a forced reload');

    // 6. A site that is slow to answer does not keep a visitor waiting, or
    //    on an old release: the installed build starts, the site's release
    //    is fetched behind it, and that is what starts next.
    state.current=fourth;state.slow=4500;
    assert.deepEqual(await visit(),{build:third.build.id,release:`${base}releases/${third.identity}/`,controlled:true},'A slow site starts the installed build');
    await installed(fourth,[game.id]);await exact(fourth,[game.id],'behind a slow site');
    state.slow=0;await offAir(true);
    assert.equal((await visit(`?game=${game.id}`,game.name)).build,fourth.build.id);
    await offAir(false);

    // A save is not part of the installed copy: no update touched it.
    assert.equal(await page.eval(`localStorage.getItem(${JSON.stringify(save)})`),saved);
    assert.deepEqual(errors,[]);
    console.log(`Installed copy: ${consoleFiles} console files, ${withGame-consoleFiles} more for ${game.name}; starts with no network; a new release replaces it, also behind a slow site; an interrupted update keeps the build before it; a save survives; no browser errors.`);
  }finally{
    page?.close();child.kill();await new Promise(resolve=>site.server.close(resolve));site.server.closeAllConnections?.();
    await delay(200);fs.rmSync(profile,{recursive:true,force:true,maxRetries:5});
  }
}
main().catch(error=>{console.error(error);process.exitCode=1;});
