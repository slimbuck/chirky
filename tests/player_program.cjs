/* A browser program's failure before the console has taken it is a failed
   load. Without that the console would play a program that has already
   stopped: a black screen under the game's own title. */
const assert=require('node:assert/strict');
const fs=require('node:fs');
const os=require('node:os');
const path=require('node:path');
const vm=require('node:vm');
const test=require('node:test');

/* The program is a real module beside a stand-in for the player's address,
   so the player imports it as it would its own file. `when` is the moment it
   reports its failure. */
const directory=fs.mkdtempSync(path.join(os.tmpdir(),'chirky-program-'));
test.after(()=>fs.rmSync(directory,{recursive:true,force:true}));
function player(when){
  fs.writeFileSync(path.join(directory,when+'.mjs'),`
    export default async function start(host){
      const boom=()=>host.fail(${when==='plain'?'{message:"not an Error"}':'new Error("no depth writes")'});
      ${when==='inside'?'Promise.reject().catch(boom);':''}
      ${when==='plain'?'boom();':''}
      globalThis.programFailsLater=boom;
      return {update(){},frame(){},stop(){}};
    }`);
  const element=()=>({addEventListener(){},focus(){},setAttribute(){},dataset:{},style:{}});
  const elements=new Map();
  const document={querySelector(selector){if(!elements.has(selector))elements.set(selector,element());return elements.get(selector);},
    querySelectorAll:()=>[],addEventListener(){}};
  const context=vm.createContext({document,window:{addEventListener(){}},location:{search:''},URLSearchParams,console,
    fetch:()=>new Promise(()=>{})});
  const run=(code,options)=>vm.runInContext(code,context,options);
  run(fs.readFileSync(require.resolve('../web/shell.js'),'utf8'));
  run(fs.readFileSync(require.resolve('../web/player.js'),'utf8').replace('start().catch(startupFailed);',''),
    {filename:path.join(directory,'player.js'),importModuleDynamically:vm.constants.USE_MAIN_CONTEXT_DEFAULT_LOADER});
  return ()=>run(`startProgram("${when}.mjs","x")`);
}

test('a failure reported inside start is kept for the load to see',async()=>{
  const {started,failure}=await player('inside')();
  assert.equal(typeof started.frame,'function');
  assert.equal(failure().message,'no depth writes');
});

test('a failure reported while the other files load is kept too, and only the first',async()=>{
  const {failure}=await player('none')();
  assert.equal(failure(),null);
  globalThis.programFailsLater();
  const first=failure();
  assert.equal(first.message,'no depth writes');
  globalThis.programFailsLater();
  assert.equal(failure(),first);
});

test('a failure that is not an Error still has a message for the status line',async()=>{
  const {failure}=await player('plain')();
  // The player's own Error, from its side of the vm boundary.
  assert.equal(Object.prototype.toString.call(failure()),'[object Error]');
  assert.equal(failure().message,'not an Error');
});

test('the load stops a program that failed early and does not play it',()=>{
  const source=fs.readFileSync(require.resolve('../web/player.js'),'utf8');
  const taken=source.indexOf('program=started;'),checked=source.indexOf('if(failure()){try{started.stop();}catch{}throw failure();}');
  assert.ok(checked>0 && checked<taken,'loadGame checks failure() before it takes the program');
});
