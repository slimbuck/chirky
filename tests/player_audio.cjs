const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const test = require('node:test');

function player() {
  const elements = new Map(), created = [];
  const document = {
    querySelector(selector) {
      if (!elements.has(selector)) elements.set(selector, {
        addEventListener() {}, focus() {}, setAttribute() {}, dataset: {},
      });
      return elements.get(selector);
    },
    querySelectorAll: () => [], addEventListener() {},
  };
  const context = vm.createContext({
    document, window: { addEventListener() {} },
    location: { search: '?game=phosphor-run' }, URLSearchParams, console,
    // Hold startup before WASM loading; exercise the real playback functions.
    fetch: () => new Promise(() => {}),
    AudioBuffer: class {
      constructor(options) { Object.assign(this, options); this.data = new Float32Array(options.length); }
      getChannelData() { return this.data; }
    },
    fakeAudio: {
      destination: {},
      currentTime: 2,
      createGain() {
        return {gain:{value:1,ramps:[],setValueAtTime(){},linearRampToValueAtTime(value,time){this.ramps.push([value,time]);}},
          connect(){},disconnect(){}};
      },
      createBufferSource() {
        const source = {
          starts: 0, stops: 0, connect(node) { this.gain=node.gain; }, disconnect() {},
          start() { this.starts++; }, stop(when) { this.stops++; this.stoppedAt=when; },
        };
        created.push(source);
        return source;
      },
    },
  });
  const run = code => vm.runInContext(code, context);
  run(fs.readFileSync(require.resolve('../web/shell.js'),'utf8'));
  run(fs.readFileSync(path.join(__dirname, '../web/player.js'), 'utf8').replace('start().catch(startupFailed);',''));
  run('audio=fakeAudio; for(let i=1;i<=10;i++)assetSounds.set(i,{});');
  return { run, created, elements };
}

test('rapid repeats neither stack nor interrupt, while distinct sounds mix', () => {
  const { run, created } = player();
  run('for(let i=0;i<32;i++)playAssetSound(1);');
  assert.equal(created.length, 1);
  assert.equal(created[0].starts, 1);
  assert.equal(created[0].stops, 0);
  run('playAssetSound(2); playAssetSound(1);');
  assert.equal(created.length, 2);
  assert.equal(run('sources.size'), 2);
  created[0].onended();
  run('playAssetSound(1);');
  assert.equal(created.length, 3);
  assert.equal(run('sources.size'), 2);
});

test('per-play gain preserves legacy unity, clamps and skips silent voices', () => {
  const {run,created}=player();
  run('playAssetSound(1,0); playAssetSound(2,-1); playAssetSound(3,NaN);');
  assert.equal(created.length,0);
  run('playAssetSound(1,35); playAssetSound(2,150); playAssetSound(3);');
  assert.deepEqual(created.map(s=>s.gain.value),[.35,1,1]);
});

test('voice bound, pause and mute release sources so sounds can play again', () => {
  const { run, created, elements } = player();
  run('for(let i=1;i<=9;i++)playAssetSound(i);');
  assert.equal(run('sources.size'), 8);
  assert.equal(created[0].stops, 1);
  run('setPaused(true); playAssetSound(1);');
  assert.equal(run('sources.size'), 0);
  assert.equal(created.length, 9);
  assert.ok(created.every(source => source.stops === 1));
  run('setPaused(false); playAssetSound(1);');
  assert.equal(created.length, 10);
  run('toggleMute();');
  run('playAssetSound(1);');
  assert.equal(run('sources.size'), 0);
  assert.equal(created.length, 10);
  run('toggleMute();');
  run('playAssetSound(1);');
  assert.equal(created.length, 11);
  // A delayed ended event from a stopped source must not remove its replacement.
  created[9].onended();
  assert.equal(run('sources.size'), 1);
});

test('samples a game made are copied, are a voice each and stop with a fade', () => {
  const { run, created } = player();
  run('runtime={HEAP16:new Int16Array([0,0,16384,-32768,32767,0])};');
  // Bytes 4 to 10 of the module's memory: three samples at 24 kHz.
  const first = run('playSamples(4,3,24000,50)'), second = run('playSamples(4,3,24000,100)');
  assert.deepEqual([first, second], [1, 2]);
  assert.equal(created.length, 2);
  assert.equal(created[0].buffer.sampleRate, 24000);
  assert.equal(created[0].buffer.numberOfChannels, 1);
  assert.deepEqual(Array.from(created[0].buffer.data), [.5, -1, 32767 / 32768]);
  assert.deepEqual(created.map(source => source.gain.value), [.5, 1]);
  assert.deepEqual(created.map(source => source.starts), [1, 1]);
  // The copy is the page's: the module's memory can change at once.
  run('runtime.HEAP16.fill(0);');
  assert.equal(created[0].buffer.data[1], -1);
  // Stopping fades over 5 ms; a second stop, an unknown voice and 0 do nothing.
  run(`stopVoice(${first}); stopVoice(${first}); stopVoice(77); stopVoice(0);`);
  assert.deepEqual(created[0].gain.ramps, [[0, 2.005]]);
  assert.equal(created[0].stops, 1);
  assert.equal(created[0].stoppedAt, 2.005);
  assert.equal(created[1].stops, 0);
  // An ended voice is forgotten, and shares the eight sources with assets.
  created[1].onended();
  assert.equal(run('sources.size'), 1);
  assert.equal(run('voices.size'), 0);
  run('for(let i=1;i<=8;i++)playAssetSound(i);');
  assert.equal(run('sources.size'), 8);
  // Muted or paused: nothing sounds and no voice is given.
  run('toggleMute();');
  assert.equal(run('playSamples(4,3,24000,100)'), 0);
  assert.equal(run('voices.size'), 0);
  run('toggleMute(); setPaused(true);');
  assert.equal(run('playSamples(4,3,24000,100)'), 0);
  run('setPaused(false);');
  assert.equal(run('playSamples(4,3,24000,100)'), 3);
});
