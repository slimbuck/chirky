"use strict";
const assert=require("node:assert/strict"),fs=require("node:fs"),os=require("node:os"),path=require("node:path"),test=require("node:test");
const {execFileSync}=require("node:child_process");
const manifests=require("../tools/build-manifest.cjs");
const {owned,plan,applyScript,tar}=require("./deploy");

const digest=text=>manifests.hash(Buffer.from(text));
const made={id:"1234567",sourceCommit:"1234567".padEnd(40,"0"),sourceDirty:false,source:digest("source"),games:{}};
// A build whose files hold their own names, unless given other contents.
const build=(names,contents={})=>manifests.manifest("pi",made,
  Object.fromEntries(names.map(name=>[name,digest(contents[name]??name)])));
const FILES=["build/chirky-host","build/chirky-link","build/games/alpha.so","build/games/beta.so","games/alpha/game.conf","games/alpha/assets/sprites.png",
  "games/beta/game.conf","assets/launcher/art.png","deploy/chirky.service","deploy/install-service.sh","tools/gpu-profiler.py"];
const playing=game=>({mode:"game",game}), launcher={mode:"launcher",game:""};

test("a console that already holds the build has nothing to do",()=>{
  const now=build(FILES);
  assert.deepEqual(plan(now,now,now.files,playing("alpha")),{copy:[],remove:[],action:null,running:"alpha",relaunch:null});
  assert.deepEqual(plan(now,now,now.files,launcher),{copy:[],remove:[],action:null,running:null,relaunch:null});
});

test("the least is restarted that runs what changed",()=>{
  const before=build(FILES), held=before.files;
  const change=name=>build(FILES,{[name]:"changed"});
  // The running game's own data or module: that game again.
  assert.equal(plan(change("games/alpha/assets/sprites.png"),before,held,playing("alpha")).action,"game");
  assert.equal(plan(change("build/games/alpha.so"),before,held,playing("alpha")).action,"game");
  // Another game's files: the running game is left alone.
  const other=plan(change("games/beta/game.conf"),before,held,playing("alpha"));
  // It is only told which build it now is.
  assert.deepEqual([other.copy,other.action,other.relaunch],[["games/beta/game.conf"],"refresh",null]);
  assert.equal(plan(change("assets/launcher/art.png"),before,held,playing("alpha")).action,"refresh");
  // Nobody is in a game. What the launcher read at start (its own files, a
  // game's manifest) starts the console again; a game's data or module,
  // read when that game starts, does not.
  assert.equal(plan(change("games/beta/game.conf"),before,held,launcher).action,"console");
  assert.equal(plan(change("assets/launcher/art.png"),before,held,launcher).action,"console");
  assert.equal(plan(change("games/alpha/assets/sprites.png"),before,held,launcher).action,"refresh");
  assert.equal(plan(change("build/games/beta.so"),before,held,launcher).action,"refresh");
  // The relay is started by each link session; no console restarts for it.
  assert.equal(plan(change("build/chirky-link"),before,held,launcher).action,"refresh");
  // The console itself: restarted, and the game put back on screen.
  const host=plan(change("build/chirky-host"),before,held,playing("alpha"));
  assert.deepEqual([host.action,host.relaunch],["console","alpha"]);
  // The service's files, or a console with no service yet: installed.
  assert.equal(plan(change("deploy/chirky.service"),before,held,launcher).action,"service");
  assert.equal(plan(before,before,held,launcher,false).action,"service");
  // Same files under a new id: the console reads which build it is.
  const renamed={...before,id:"7654321",sourceCommit:"7654321".padEnd(40,"0")};
  assert.equal(plan(renamed,before,held,launcher).action,"refresh");
  assert.equal(plan(renamed,before,held,playing("alpha")).action,"refresh");
});

test("a game that left the build is removed, and only what a build owned",()=>{
  const before=build(FILES), now=build(FILES.filter(name=>!name.includes("beta")));
  const held={...before.files,"games/beta/notes.txt":digest("mine"),"games/alpha/game.c":digest("left from an old install")};
  const steps=plan(now,before,held,playing("beta"));
  assert.deepEqual(steps.remove.sort(),["build/games/beta.so","games/beta/game.conf"]);
  // The set of games changed, so the console restarts; beta cannot come back.
  assert.deepEqual([steps.action,steps.relaunch],["console",null]);
  // With no record of what was installed, nothing is removed.
  assert.deepEqual(plan(now,null,held,launcher).remove,[]);
});

test("a build cannot name a console's own files",()=>{
  for(const name of ["config/host.conf","saves/alpha/scores","run/status.json","build.json","games/../config/host.conf","/etc/passwd","games/a b","games/it's"])
    assert.equal(owned(name),false,name);
  for(const name of FILES)assert.equal(owned(name),true,name);
  const bad={...build(FILES)};bad.files={...bad.files,"config/host.conf":digest("x")};
  assert.throws(()=>plan(bad,null,{},null),/a deploy does not look for .*: /);
  // Nor a file where a deploy never looks: it would be copied every time.
  assert.throws(()=>plan(build([...FILES,"build/other-program"]),null,{},null),/does not look for .*: build\/other-program/);
  // An old manifest naming one is not obeyed either.
  const old={...build(FILES)};old.files={...old.files,"config/host.conf":digest("x")};
  assert.deepEqual(plan(build(FILES),old,{...old.files},launcher).remove,[]);
});

test("the script replaces, removes and writes build.json last, and leaves settings alone",t=>{
  const root=fs.mkdtempSync(path.join(os.tmpdir(),"chirky-deploy-test-"));
  t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
  const write=(name,text)=>{fs.mkdirSync(path.dirname(path.join(root,name)),{recursive:true});fs.writeFileSync(path.join(root,name),text);};
  const read=name=>fs.readFileSync(path.join(root,name),"utf8");
  const before=build(FILES);
  for(const name of FILES)write(name,name);
  write("build.json",JSON.stringify(before));
  write("config/host.conf","tv=sony\n");write("saves/alpha/scores","900\n");write("games/beta/notes.txt","mine");
  const contents={"build/chirky-host":"new console","games/alpha/game.conf":"new settings","games/gamma/game.conf":"gamma"};
  const now=build([...FILES.filter(name=>!name.includes("beta")),"games/gamma/game.conf"],contents);
  const held=Object.fromEntries(FILES.map(name=>[name,before.files[name]]));
  const steps=plan(now,before,held,null);
  assert.deepEqual(steps.copy.sort(),["build/chirky-host","games/alpha/game.conf","games/gamma/game.conf"]);
  // What the console's tar unpacks is what was sent.
  const entries=[...steps.copy.map(name=>[now.files[name],Buffer.from(contents[name])]),["launcher.conf",Buffer.from("games=alpha\n")],["host.conf",Buffer.from("default\n")],
    ["apply.sh",Buffer.from(applyScript({user:"retro"},now,{...steps,action:null},["host.conf","launcher.conf"]))]];
  fs.mkdirSync(path.join(root,".incoming"));
  execFileSync("tar",["-xf","-","-C",".incoming"],{cwd:root,input:tar(entries)});
  assert.equal(fs.readFileSync(path.join(root,".incoming",now.files["build/chirky-host"]),"utf8"),"new console");
  execFileSync("sh",[".incoming/apply.sh"],{cwd:root});
  assert.equal(read("build/chirky-host"),"new console");
  assert.equal(fs.statSync(path.join(root,"build/chirky-host")).mode&0o777,0o755);
  assert.equal(read("games/alpha/game.conf"),"new settings");
  assert.equal(read("games/gamma/game.conf"),"gamma");
  assert.equal(read("games/alpha/assets/sprites.png"),"games/alpha/assets/sprites.png");
  assert.equal(fs.existsSync(path.join(root,"build/games/beta.so")),false);
  assert.equal(fs.existsSync(path.join(root,"games/beta/game.conf")),false);
  // A file no build owned keeps its folder; settings and saves are untouched.
  assert.equal(read("games/beta/notes.txt"),"mine");
  assert.equal(read("config/host.conf"),"tv=sony\n");
  assert.equal(read("config/launcher.conf"),"games=alpha\n");
  assert.equal(read("saves/alpha/scores"),"900\n");
  assert.deepEqual(JSON.parse(read("build.json")),now);
  assert.equal(fs.readdirSync(root).some(name=>name.endsWith(".next")),false);
});

test("a script that fails leaves the console naming no build",t=>{
  const root=fs.mkdtempSync(path.join(os.tmpdir(),"chirky-deploy-test-"));
  t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
  fs.writeFileSync(path.join(root,"build.json"),"{}");
  const now=build(["build/chirky-host"]);
  fs.writeFileSync(path.join(root,"apply.sh"),applyScript({user:"retro"},now,{copy:["build/chirky-host"],remove:[],action:null,relaunch:null}));
  // The file it is told to copy never arrived.
  assert.throws(()=>execFileSync("sh",["apply.sh"],{cwd:root,stdio:"ignore"}));
  assert.equal(fs.existsSync(path.join(root,"build.json")),false);
});
