"use strict";
const fs=require("fs"),path=require("path");
const ROOT=path.resolve(__dirname,"..");
const {gameCatalog}=require("./game-catalog");
const catalog=gameCatalog(ROOT);
const games=catalog.games.map(game=>game.id);
function assets(root=ROOT) {
  const files=["assets/launcher/mascot.ppm"];
  function walk(relative) {
    for(const entry of fs.readdirSync(path.join(root,relative),{withFileTypes:true})) {
      const name=relative+"/"+entry.name;
      if(entry.isDirectory())walk(name);
      // Anything in a game's assets folder, and beside its source the kinds
      // of file games keep there.
      else if(entry.isFile() && (/^games\/[^/]+\/assets\//.test(name) || /\.(conf|txt|sprite|ppm|pam|wav|robot)$/.test(name)))files.push(name);
    }
  }
  games.forEach(id=>walk("games/"+id));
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
module.exports={assets,background,catalog,configs,games,ROOT};
if(require.main===module) {
  const destination=path.join(ROOT,"build/web");fs.mkdirSync(destination,{recursive:true});
  // Inline the small presentation bootstrap: a deferred network request must
  // not leave the first paint at the default canvas size with touch controls.
  const html=fs.readFileSync(path.join(ROOT,"web/index.html"),"utf8");
  const shell=fs.readFileSync(path.join(ROOT,"web/shell.js"),"utf8");
  if(!html.includes("<!-- CHIRKY_SHELL -->"))throw new Error("Missing shell bootstrap marker");
  fs.writeFileSync(path.join(destination,"index.html"),html.replace("<!-- CHIRKY_SHELL -->",()=>`<script>${shell}</script>`));
  // Keep the display pass in the player module without another startup request.
  fs.writeFileSync(path.join(destination,"player.js"),["crt.js","player.js"]
    .map(name=>fs.readFileSync(path.join(ROOT,"web",name),"utf8")).join("\n"));
  // install.js and sw.js keep a release in the browser (web/README.md,
  // "Installed copy"). A site also serves sw.js from its root.
  for(const name of ["install.js","sw.js","style.css","favicon.svg","favicon.ico"])fs.copyFileSync(path.join(ROOT,"web",name),path.join(destination,name));
  // Game JavaScript is only a generated descriptor. The persistent host owns
  // the one renderer, filesystem, asset store and runtime for every game.
  const files=assets(),later=background(ROOT,files);
  for(const id of games) {
    const mine=later.filter(file=>file.startsWith(`games/${id}/`));
    fs.writeFileSync(path.join(destination,id+".js"),
      `export default ${JSON.stringify({module:id+".wasm",config:`games/${id}/game.conf`,
        ...(mine.length?{background:mine}:{})})};\n`);
  }
  fs.rmSync(path.join(destination,"runtime","games"),{recursive:true,force:true});
  for(const name of files) {
    const target=path.join(destination,"runtime",name);fs.mkdirSync(path.dirname(target),{recursive:true});
    fs.copyFileSync(path.join(ROOT,name),target);
  }
  fs.writeFileSync(path.join(destination,"assets.json"),JSON.stringify(files));
  fs.writeFileSync(path.join(destination,"configs.json"),JSON.stringify(configs(ROOT,files)));
  fs.writeFileSync(path.join(destination,"catalog.json"),JSON.stringify(catalog,null,2)+"\n");
  const {hash,identity,manifest}=require("./build-manifest.cjs");
  const publicFiles=["index.html","player.js","install.js","sw.js","style.css","favicon.svg","favicon.ico","assets.json","configs.json","catalog.json",
    ...["launcher",...games].flatMap(id=>[id+".js",id+".wasm"]),
    ...files.map(file=>"runtime/"+file)];
  const build=manifest("web",identity({root:ROOT,games,data:files}),
    Object.fromEntries(publicFiles.map(file=>[file,hash(fs.readFileSync(path.join(destination,file)))])));
  fs.writeFileSync(path.join(destination,"build.json"),JSON.stringify(build,null,2)+"\n");
  console.log(`Browser build ${build.id}`);
}
