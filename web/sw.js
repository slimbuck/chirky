// The installed console's service worker (web/README.md, "Installed copy").
// It answers from what install.js has kept in this browser, and from the
// site for everything else:
//
//   the entry page    a held console (a workshop's) starts what is
//                     installed; any other starts what its site serves now
//                     and falls back to what is installed when the site
//                     does not answer. `?update` always asks the site.
//   releases/<id>/... the kept file with the fingerprint that release's
//                     build.json lists for the path; the site otherwise.
//
// It writes nothing: a page installs (install.js). This file is served from
// the site's root, outside every release, and serves whichever release is
// installed, so the store's layout below must stay readable by it.
"use strict";
const STORE="chirky-install-v1";
const site=self.registration.scope;
const storeKey=name=>new URL("~install/"+name,site).href;
const TYPES={html:"text/html; charset=utf-8",js:"text/javascript; charset=utf-8",css:"text/css",json:"application/json",
  wasm:"application/wasm",wav:"audio/wav",svg:"image/svg+xml",ico:"image/x-icon"};
// How long a site may take to answer for its entry before the installed one starts.
const ENTRY_MS=3000;
const manifests=new Map();
self.addEventListener("install",()=>self.skipWaiting());
self.addEventListener("activate",event=>event.waitUntil(self.clients.claim()));
async function entry(request,asked){
  let record=null;
  try{
    const kept=await (await caches.open(STORE)).match(storeKey("installed"));
    record=kept?await kept.json():null;
  }catch{}
  if(!record)return fetch(request);
  const installed=()=>new Response(record.entry,{headers:{"Content-Type":TYPES.html}});
  if(record.held && !asked)return installed();
  try{
    // Asked for, the site's answer is shown even when it is a refusal: a
    // workshop says there why it could not build.
    if(asked)return await fetch(request);
    const response=await Promise.race([fetch(request),
      new Promise((_,reject)=>setTimeout(()=>reject(new Error("The site did not answer in time")),ENTRY_MS))]);
    return response.ok?response:installed();
  }catch{return installed();}
}
async function file(request,identity,path){
  try{
    const cache=await caches.open(STORE);
    let digest=identity;
    if(path!=="build.json"){
      if(!manifests.has(identity)){
        const kept=await cache.match(storeKey("file/"+identity));
        if(kept)manifests.set(identity,(await kept.json()).files || {});
      }
      const files=manifests.get(identity);
      digest=files && Object.prototype.hasOwnProperty.call(files,path)?files[path]:null;
    }
    const kept=digest && await cache.match(storeKey("file/"+digest));
    if(kept){
      const headers={"Content-Type":TYPES[path.slice(path.lastIndexOf(".")+1)] || "application/octet-stream"};
      if(kept.headers.get("Content-Length"))headers["Content-Length"]=kept.headers.get("Content-Length");
      return new Response(kept.body,{headers});
    }
  }catch{}
  return fetch(request);
}
self.addEventListener("fetch",event=>{
  const request=event.request;
  if(request.method!=="GET" || !request.url.startsWith(site))return;
  const url=new URL(request.url),rest=url.pathname.slice(new URL(site).pathname.length);
  if(request.mode==="navigate" && (rest==="" || rest==="index.html")){
    event.respondWith(entry(request,url.searchParams.has("update")));return;
  }
  const release=/^releases\/([0-9a-f]{64})\/(.+)$/.exec(rest);
  if(release)event.respondWith(file(request,release[1],decodeURIComponent(release[2])));
});
