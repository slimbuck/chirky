// The browser's installed copy of the console (web/README.md, "Installed
// copy"). A site serves an entry page whose <base> names one release,
// .../releases/<SHA-256 of its build.json>/, and every file of that release
// under it. This keeps a release in the browser: each file under its own
// fingerprint, and one record saying which release is installed. sw.js then
// answers from them, so the console starts with no network.
//
// Nothing here touches saves or settings: those are in local storage.
//
// The record:
//   { identity, prefix, id, entry, held, games }
//   entry: the site's page as it was served. held: this site's console
//   keeps its build until told to take another (a workshop's), rather than
//   starting whatever the site has (the published site's). games: the games
//   whose files are kept.
export const STORE="chirky-install-v1";
// A key in the store, by name: "installed", or "file/<sha256>".
export const storeKey=(site,name)=>new URL("~install/"+name,site).href;
const has=(object,key)=>Object.prototype.hasOwnProperty.call(object,key);
// The release a base address is in, or null for a page that is not one.
export function releaseOf(base){
  const match=/^(.*\/releases\/([0-9a-f]{64})\/)$/.exec(base);
  return match?{prefix:match[1],identity:match[2]}:null;
}
// The game a build's file belongs to, or null for the console's own files.
export function gameOf(build,name){
  const id=/^runtime\/games\/([^/]+)\//.exec(name)?.[1] ?? /^([^/]+)\.(?:js|wasm)$/.exec(name)?.[1];
  return id && has(build.games,id)?id:null;
}
// What a page running build `from` does to run build `to`:
//   "nothing"  it is that build
//   "adopt"    nothing it is showing changed: what starts next comes from `to`
//   "game"     the game on screen changed: that game starts again
//   "page"     the console itself changed, or the set of games: the page
//              loads again
// showing: the id of the game on screen, or null.
export function updatePlan(from,to,showing){
  if(!from)return "page";
  const changed=new Set();let differs=from.id!==to.id;
  for(const name of new Set([...Object.keys(from.files),...Object.keys(to.files)])){
    if(from.files[name]===to.files[name])continue;
    differs=true;
    // Lists made from the games' files; a page reads them again.
    if(name==="assets.json" || name==="configs.json")continue;
    const game=gameOf(from,name);
    if(!game || game!==gameOf(to,name))return "page";
    changed.add(game);
  }
  return !differs?"nothing":showing && changed.has(showing)?"game":"adopt";
}
const hex=buffer=>Array.from(new Uint8Array(buffer),byte=>byte.toString(16).padStart(2,"0")).join("");
async function verified(env,url,digest){
  const response=await env.fetch(url);
  if(!response.ok)throw new Error(`${url}: HTTP ${response.status}`);
  const bytes=await response.arrayBuffer();
  if(hex(await env.crypto.subtle.digest("SHA-256",bytes))!==digest)throw new Error(`${url} is not the file its build lists`);
  return bytes;
}
// The record of what is installed for this site, or null.
export async function installed(site,env=globalThis){
  try{
    const kept=await (await env.caches.open(STORE)).match(storeKey(site,"installed"));
    return kept?await kept.json():null;
  }catch{return null;}
}
// What the site serves now: its page and the release that page names. A
// workshop that cannot build what it would serve answers with the reason.
export async function serving(site,env=globalThis){
  const response=await env.fetch(site,{cache:"no-store"});
  if(!response.ok)throw new Error((await response.text()).trim().slice(0,2000) || `${site}: HTTP ${response.status}`);
  const entry=await response.text();
  const release=releaseOf(new URL(/<base href="([^"]+)"/.exec(entry)?.[1] ?? ".",site).href);
  if(!release)throw new Error(`${site} names no release`);
  return {...release,entry};
}
// Make the installed copy the release the site serves now. Every file that
// is not already held is fetched and checked against the fingerprint its
// build lists, and only then does the record change: an install that stops
// part-way leaves the one before it whole. Resolves with the release, its
// build and whether the installed release changed.
//   held: see the record. also: games to keep besides those already kept;
//   a held console keeps every game. progress(done,total): files.
// One install at a time across a browser's tabs, where it can lock.
export function take(options,env=globalThis){
  const work=()=>install(options,env);
  return env.navigator?.locks?env.navigator.locks.request("chirky-install",work):work();
}
async function install({site,held=false,also=[],progress=()=>{}},env){
  const release=await serving(site,env),before=await installed(site,env);
  const cache=await env.caches.open(STORE),file=digest=>storeKey(site,"file/"+digest);
  const put=(digest,bytes)=>cache.put(file(digest),new Response(bytes,{headers:{"Content-Length":String(bytes.byteLength)}}));
  // A build.json is kept under its own fingerprint, which is its release's name.
  let manifest=await cache.match(file(release.identity));
  if(!manifest){
    await put(release.identity,await verified(env,release.prefix+"build.json",release.identity));
    manifest=await cache.match(file(release.identity));
  }
  const build=await manifest.json();
  const games=held?Object.keys(build.games):[...new Set([...(before?.games ?? []),...also])].filter(id=>has(build.games,id));
  // A site serves no .conf file: configuration travels in configs.json.
  const names=Object.keys(build.files).filter(name=>!name.endsWith(".conf") &&
    (!gameOf(build,name) || games.includes(gameOf(build,name))));
  const queue=[...names];let done=0,failed=false;
  await Promise.all(Array.from({length:6},async()=>{
    for(let name;!failed && (name=queue.shift())!==undefined;){
      const digest=build.files[name];
      try{if(!(await cache.match(file(digest))))await put(digest,await verified(env,release.prefix+name,digest));}
      catch(error){failed=true;throw error;}
      progress(++done,names.length);
    }
  }));
  await cache.put(storeKey(site,"installed"),new Response(JSON.stringify(
    {identity:release.identity,prefix:release.prefix,id:build.id,entry:release.entry,held,games})));
  // What the installed build does not list is no longer needed here. A page
  // still running an earlier release reaches its site for those files.
  const wanted=new Set([release.identity,...Object.values(build.files)]),files=file("");
  for(const request of await cache.keys())
    if(request.url.startsWith(files) && !wanted.has(request.url.slice(files.length)))await cache.delete(request);
  return {prefix:release.prefix,identity:release.identity,build,changed:before?.identity!==release.identity};
}
