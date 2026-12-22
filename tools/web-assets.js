"use strict";
const fs=require("fs"),path=require("path");
const ROOT=path.resolve(__dirname,"..");
const {gameCatalog}=require("./game-catalog");
const catalog=gameCatalog(ROOT);
const games=catalog.games.map(game=>game.id);
// A browser program's folder is its own: served as it is, never loaded into
// the host's filesystem.
const programs=catalog.games.filter(game=>game.program).map(game=>game.id);
const programFolder=id=>"games/"+id+"/web";
function assets(root=ROOT) {
  const files=["assets/launcher/mascot.ppm"];
  function walk(relative) {
    for(const entry of fs.readdirSync(path.join(root,relative),{withFileTypes:true})) {
      const name=relative+"/"+entry.name;
      if(entry.isDirectory()){if(!programs.some(id=>name===programFolder(id)))walk(name);}
      // Anything in a game's assets folder, and beside its source the kinds
      // of file games keep there.
      else if(entry.isFile() && (/^games\/[^/]+\/assets\//.test(name) || /\.(conf|txt|sprite|ppm|pam|wav|robot)$/.test(name)))files.push(name);
    }
  }
  games.forEach(id=>walk("games/"+id));
  return files.sort();
}
function programFiles(root=ROOT) {
  const files=[];
  function walk(relative) {
    for(const entry of fs.readdirSync(path.join(root,relative),{withFileTypes:true})) {
      const name=relative+"/"+entry.name;
      if(!/^[A-Za-z0-9][A-Za-z0-9._-]*$/.test(entry.name))throw new Error(`Unsafe browser program file: ${name}`);
      if(entry.isDirectory())walk(name);
      else if(entry.isFile())files.push(name);
      else throw new Error(`Unsupported browser program file: ${name}`);
    }
  }
  programs.forEach(id=>walk(programFolder(id)));
  return files.sort();
}
// Files this large are fetched after their game has started rather than
// before: until one arrives the game sees its asset as loading, as it does
// on a Pi, where every asset loads in the background.
const BACKGROUND_BYTES=4*1024*1024;
function background(root=ROOT,files=assets(root)) {
  return files.filter(file=>fs.statSync(path.join(root,file)).size>BACKGROUND_BYTES);
}
function configs(root=ROOT,files=assets(root)) {
  return Object.fromEntries(files.filter(file=>file.endsWith(".conf"))
    .map(file=>[file,fs.readFileSync(path.join(root,file),"utf8")]));
}
module.exports={assets,background,catalog,configs,games,programs,programFiles,ROOT};
if(require.main===module) {
  const destination=path.join(ROOT,"build/web");fs.mkdirSync(destination,{recursive:true});
  // Inline the small presentation bootstrap: a deferred network request must
  // not leave the first paint at the default canvas size with touch controls.
  const html=fs.readFileSync(path.join(ROOT,"web/index.html"),"utf8");
  const shell=fs.readFileSync(path.join(ROOT,"web/shell.js"),"utf8");
  if(!html.includes("<!-- CHIRKY_SHELL -->"))throw new Error("Missing shell bootstrap marker");
  fs.writeFileSync(path.join(destination,"index.html"),html.replace("<!-- CHIRKY_SHELL -->",()=>`<script>${shell}</script>`));
  for(const name of ["player.js","style.css","favicon.svg","favicon.ico"])fs.copyFileSync(path.join(ROOT,"web",name),path.join(destination,name));
  // Game JavaScript is only a generated descriptor. The persistent host owns
  // the one renderer, filesystem, asset store and runtime for every game.
  const program=Object.fromEntries(catalog.games.filter(game=>game.program).map(game=>[game.id,game.program]));
  const files=assets(),own=programFiles(),later=background(ROOT,files);
  for(const id of games) {
    const mine=later.filter(file=>file.startsWith(`games/${id}/`));
    fs.writeFileSync(path.join(destination,id+".js"),
      `export default ${JSON.stringify({...(program[id]?{program:`runtime/games/${id}/${program[id]}`}:{module:id+".wasm"}),
        config:`games/${id}/game.conf`,...(mine.length?{background:mine}:{})})};\n`);
  }
  fs.rmSync(path.join(destination,"runtime","games"),{recursive:true,force:true});
  for(const name of [...files,...own]) {
    const target=path.join(destination,"runtime",name);fs.mkdirSync(path.dirname(target),{recursive:true});
    fs.copyFileSync(path.join(ROOT,name),target);
  }
  fs.writeFileSync(path.join(destination,"assets.json"),JSON.stringify(files));
  fs.writeFileSync(path.join(destination,"configs.json"),JSON.stringify(configs(ROOT,files)));
  fs.writeFileSync(path.join(destination,"catalog.json"),JSON.stringify(catalog,null,2)+"\n");
  const {execFileSync}=require("node:child_process");
  const {hash}=require("./web-package.cjs");
  const git=(...args)=>execFileSync("git",args,{cwd:ROOT,encoding:"utf8"}).trim();
  const publicFiles=["index.html","player.js","style.css","favicon.svg","favicon.ico","assets.json","configs.json","catalog.json",
    ...["launcher",...games].flatMap(id=>program[id]?[id+".js"]:[id+".js",id+".wasm"]),
    ...[...files,...own].map(file=>"runtime/"+file)];
  const build={version:1,sourceCommit:git("rev-parse","HEAD"),
    sourceDirty:!!git("status","--porcelain","--untracked-files=normal"),
    files:Object.fromEntries(publicFiles.sort().map(file=>[file,hash(fs.readFileSync(path.join(destination,file)))]))};
  fs.writeFileSync(path.join(destination,"build.json"),JSON.stringify(build,null,2)+"\n");
}
