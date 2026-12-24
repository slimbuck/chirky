"use strict";
const assert=require("node:assert/strict"),fs=require("node:fs"),os=require("node:os"),path=require("node:path"),test=require("node:test");
const {Provisioner,STEPS,cards,prepareCard}=require("./provision");

const ROOT=path.resolve(__dirname,"..");
const pi={name:"chirky-den",host:"chirky-den.local",user:"retro",remoteRoot:"/home/retro/chirky"};
// A folder that looks like where cards are mounted, holding one new card and
// one volume that is something else.
function mounted() {
  const places=fs.mkdtempSync(path.join(os.tmpdir(),"chirky-cards-"));
  const card=path.join(places,"bootfs");
  fs.mkdirSync(card);fs.mkdirSync(path.join(places,"Photos"));
  fs.writeFileSync(path.join(card,"config.txt"),"dtoverlay=vc4-kms-v3d\n");
  fs.writeFileSync(path.join(card,"user-data"),"#cloud-config\nhostname: raspberrypi\n");
  fs.writeFileSync(path.join(card,"network-config"),"network:\n  version: 2\n");
  const key=path.join(places,"key");
  fs.writeFileSync(`${key}.pub`,"ssh-ed25519 AAAAexample workshop\n");
  return {places,card,device:{...pi,identityFile:key}};
}

test("only a newly flashed Raspberry Pi OS card is offered",()=>{
  const {places,card}=mounted();
  assert.deepEqual(cards([places,path.join(places,"missing")]),[{volume:card,hostname:"raspberrypi"}]);
});

test("a card is written for the Pi it is for, and its Wi-Fi password is not an argument",async()=>{
  const {places,card,device}=mounted();
  const done=await prepareCard(device,card,{ssid:"Shed Wi-Fi",country:"GB",password:"correct horse"},[places]);
  assert.match(done.output,/chirky-den\.local/);
  assert.ok(!done.output.includes("correct horse"));
  const user=fs.readFileSync(path.join(card,"user-data"),"utf8"),network=fs.readFileSync(path.join(card,"network-config"),"utf8");
  assert.match(user,/^hostname: chirky-den$/m);
  assert.match(user,/ssh-ed25519 AAAAexample workshop/);
  assert.match(network,/"Shed Wi-Fi":\n\s+password: "correct horse"/);
  // The CRT's picture, as provision/rgbberry-config.txt has it.
  assert.ok(fs.readFileSync(path.join(card,"config.txt"),"utf8").includes(fs.readFileSync(path.join(ROOT,"provision","rgbberry-config.txt"),"utf8").trim()));
  assert.equal(cards([places])[0].hostname,"chirky-den");
});

test("a volume that is not a new card is refused, and nothing is written to it",async()=>{
  const {places,device}=mounted(),other=path.join(places,"Photos");
  await assert.rejects(prepareCard(device,other,undefined,[places]),/not a mounted, newly flashed/);
  assert.deepEqual(fs.readdirSync(other),[]);
});

test("what reaches a Pi's shell is held to what an address can be",()=>{
  const provisioner=new Provisioner({install:async()=>({output:""})});
  for(const options of [{connect:"chirky.local; reboot"},{connect:"$(id)"},{address:"10.0.0.1/24 --offline"},{connect:7}])
    assert.throws(()=>provisioner.start(pi,options),/Not a usable/);
  assert.equal(provisioner.job(pi.name),null);
});

test("a Pi is set up in an order its steps can rely on",()=>{
  // The console before its driver: the driver's installer wants a console
  // there. The check last, after the restart that applies the picture.
  assert.deepEqual(STEPS.map(([id])=>id),["reach","system","console","driver","restart","check"]);
});

test("the system script installs no compiler and builds nothing",()=>{
  const script=fs.readFileSync(path.join(ROOT,"provision","provision-pi.sh"),"utf8");
  assert.ok(!/build-essential|\bmake\b|\bcc\b/.test(script.replace(/^#.*$/gm,"")));
  assert.match(script,/^packages="[^"]*libgles-dev[^"]*"$/m);
});
