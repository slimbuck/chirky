"use strict";
const assert=require("node:assert/strict"),fs=require("node:fs"),os=require("node:os"),path=require("node:path"),test=require("node:test");
const {readConfig,checkConfig,findDevice}=require("./devices");

function directory(t,files) {
  const root=fs.mkdtempSync(path.join(os.tmpdir(),"chirky-devices-test-"));
  t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
  for(const [name,value] of Object.entries(files))fs.writeFileSync(path.join(root,name),JSON.stringify(value));
  return root;
}
const one={port:3030,devices:[{name:"chirky",host:"chirky.local",user:"retro",remoteRoot:"/home/retro/chirky"}]};

test("the checked-in configuration names one device",()=>{
  const config=checkConfig(JSON.parse(fs.readFileSync(path.join(__dirname,"config.json"),"utf8")));
  assert.deepEqual(config.devices.map(device=>device.name),["chirky"]);
  assert.equal(findDevice(config,null),config.devices[0]);
});

test("a local file replaces the device list and fills in the usual user and folder",t=>{
  const config=readConfig(directory(t,{"config.json":one,
    "config.local.json":{devices:[{name:"shed",host:"chirky-shed.local",identityFile:"/keys/chirky"},{name:"second",host:"192.168.0.120",user:"pi"}]}}));
  assert.equal(config.port,3030);
  assert.deepEqual(config.devices.map(device=>[device.name,device.user,device.remoteRoot]),
    [["shed","retro","/home/retro/chirky"],["second","pi","/home/pi/chirky"]]);
  assert.equal(findDevice(config,"second").host,"192.168.0.120");
  assert.equal(findDevice(config,"").name,"shed");
  assert.throws(()=>findDevice(config,"third"),error=>error.status===404 && /shed, second/.test(error.message));
});

test("a configuration from before devices says what to write instead",t=>{
  const root=directory(t,{"config.json":one,"config.local.json":{host:"chirky-shed.local",identityFile:"/keys/chirky"}});
  assert.throws(()=>readConfig(root),/config\.local\.json: "host" belongs to a device.*"devices"/);
});

test("names that would reach a shell badly are refused",()=>{
  const device=changes=>({port:3030,devices:[{name:"chirky",host:"chirky.local",...changes}]});
  for(const bad of [{name:"Two Words"},{name:""},{host:"chirky.local; reboot"},{host:"-oProxyCommand=x"},
    {user:"retro root"},{remoteRoot:"/home/retro/chirky && rm -rf ."},{remoteRoot:"relative"},{identityFile:7}])
    assert.throws(()=>checkConfig(device(bad)),/invalid/,JSON.stringify(bad));
  assert.throws(()=>checkConfig({port:3030,devices:[]}),/at least one/);
  assert.throws(()=>checkConfig({port:3030,devices:[{name:"a",host:"a.local"},{name:"a",host:"b.local"}]}),/two devices/);
  assert.throws(()=>checkConfig({devices:one.devices}),/port/);
});
