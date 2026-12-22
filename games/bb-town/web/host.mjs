// Buttonbrook in a browser.
//
// The game is the console's own program: the same game layer (play/) and the
// same renderer (game/video.cpp), compiled together to WebAssembly and
// drawing with WebGL 2 where the Pi uses GLES 2. This file is what the
// console's adapter is there: it gives the game its files, the buttons, a
// place for the progress record and the sound, and takes each finished frame.
//
//   const game = await play({ show })
//   game.frame(buttons)   // play one frame, with these buttons held
//   game.silence()        // stop what is being said
//   game.stop()
//
// show(pixels) receives 298 x 222 RGBA rows, top first. The buttons are the
// console's bits: 1 left, 2 right, 4 up, 8 down, 16 A, 32 B, 64 START.
// Optional: save { read() -> text or null, write(text) } for the progress
// record (this browser's storage otherwise), and audio() -> an AudioContext
// to play through, or null for silence (the page's own context otherwise).
//
// A scripted run takes the same arguments as on the Pi and returns the frames
// it captured, for comparing the two:
//   const frames = await capture(['22', '298', '222', '--route', '--stages', '--capture'])
import createGame from './buttonbrook.mjs'

const W = 298,
  H = 222

// What the game asks of sound: tones as the original game made them, and
// one recorded voice at a time out of voices.pak.
function makeSound(base, audio) {
  let own, pak, loading, voice, asked = 0
  // Without a context from the page, one of our own, woken by the first key
  // or touch as browsers require.
  const wake = () => {
    own ??= new AudioContext()
    if (own.state === 'suspended') own.resume()
  }
  if (!audio) for (const type of ['keydown', 'pointerdown']) addEventListener(type, wake)
  const context = () => {
    const ctx = audio ? audio() : own
    return ctx?.state === 'running' ? ctx : null
  }
  const fetchPak = () => (loading ??= fetch(new URL('voices.pak', base)).then((r) => r.arrayBuffer()).then((b) => (pak = b)))
  const stop = () => {
    asked++
    if (voice) voice.stop()
    voice = null
  }
  return {
    fetchPak,
    close() {
      for (const type of ['keydown', 'pointerdown']) removeEventListener(type, wake)
      stop()
      own?.close()
    },
    soundStart: () => 1,
    soundTone(freq, length, volume, delay, wave) {
      const ctx = context()
      if (!ctx) return
      const o = ctx.createOscillator(),
        g = ctx.createGain(),
        n = ctx.currentTime + delay
      o.frequency.setValueAtTime(freq, n)
      o.type = ['sine', 'triangle', 'square', 'sawtooth'][wave] || 'sine'
      g.gain.setValueAtTime(0.00001, n)
      g.gain.exponentialRampToValueAtTime(volume, n + 0.014)
      g.gain.exponentialRampToValueAtTime(0.00001, n + length)
      o.connect(g).connect(ctx.destination)
      o.start(n)
      o.stop(n + length + 0.01)
    },
    soundClip(first, frames, rate, gain) {
      stop()
      if (!context()) return
      const mine = asked
      fetchPak().then((bytes) => {
        // Only if nothing has been said or silenced since.
        const ctx = context()
        if (mine !== asked || !ctx) return
        const from = new Int16Array(bytes, first * 2, frames),
          buffer = ctx.createBuffer(1, frames, rate),
          to = buffer.getChannelData(0)
        for (let i = 0; i < frames; i++) to[i] = from[i] / 32768
        const level = ctx.createGain()
        level.gain.value = gain
        voice = ctx.createBufferSource()
        voice.buffer = buffer
        voice.connect(level).connect(ctx.destination)
        voice.start()
      })
    },
    soundStop: stop,
    soundAdvance() {},
    soundState: () => (context() ? 2 : 1),
  }
}

// Progress is one record, as on the console, kept in this browser.
const browserSave = {
  read: () => localStorage.getItem('buttonbrook.progress'),
  write: (text) => localStorage.setItem('buttonbrook.progress', text),
}

// A scripted run, played as fast as it will go. save: where it starts from
// and stores to, as for play (nothing kept otherwise).
export async function capture(args, base, save = { read: () => null, write() {} }) {
  const frames = []
  const game = await play({ args, base, save, audio: () => null, show() {}, keep: (name, bytes) => /raw-\d+\.rgba$/.test(name) && frames.push(bytes) })
  // Now and then the page gets a turn, so a long run does not freeze it.
  for (let n = 1; game.frame(); n++) if (n % 64 === 0) await new Promise((resolve) => setTimeout(resolve))
  await game.ended
  game.stop()
  return frames
}

export async function play({ show, base = new URL('./', import.meta.url), save = browserSave, audio, args = ['tv', String(W), String(H)], keep }) {
  const files = {}
  await Promise.all(
    ['town.json', 'town.poses', 'town.vox'].map(async (name) => {
      const answer = await fetch(new URL(name, base))
      if (!answer.ok) throw Error('Missing ' + name)
      files[name] = new Uint8Array(await answer.arrayBuffer())
    }),
  )
  // The renderer's own surface is never looked at: every frame is read back.
  const surface = typeof OffscreenCanvas === 'function' ? new OffscreenCanvas(W, H) : Object.assign(document.createElement('canvas'), { width: W, height: H })
  const gl = surface.getContext('webgl2', { alpha: false, depth: false, stencil: false, antialias: false, powerPreference: 'high-performance' })
  if (!gl) throw Error('This browser has no WebGL 2')

  const sound = makeSound(base, audio)
  let stopped = false,
    lastButtons = 0,
    finish,
    fault
  // Rejects if the game stops on an error; resolves when a scripted run
  // ends; never settles otherwise.
  const ended = new Promise((resolve, reject) => ((finish = resolve), (fault = reject)))
  ended.catch(() => {})
  // Every change of the buttons reaches the game, in order, however the
  // frames fall.
  const changes = []
  // The game's memory can move when it grows, so the page is shown a copy
  // of the frame that stays where it is.
  const picture = new Uint8Array(W * H * 4)
  const memory = () => program.HEAPU8
  // The services of web/library.js. Pointers are offsets into the memory.
  const here = {
    ...sound,
    // The renderer draws its last pass so that rows read back top first.
    present(pixels, bytes) {
      picture.set(memory().subarray(pixels, pixels + bytes))
      show(picture)
      return 1
    },
    pollControls(into, room) {
      const count = Math.min(changes.length, room)
      memory().set(changes.splice(0, count), into)
      return count
    },
    saveLoad(into, room) {
      const text = save.read()
      if (!text) return 0
      const bytes = new TextEncoder().encode(text)
      if (bytes.length > room) return 0
      memory().set(bytes, into)
      return bytes.length
    },
    saveStore(from, count) {
      try {
        save.write(new TextDecoder().decode(memory().slice(from, from + count)))
        return 1
      } catch {
        return 0
      }
    },
    quit(code) {
      throw Error('Buttonbrook stopped (' + code + ')')
    },
  }
  // The program is made afresh for every play, as it is started afresh on
  // the console.
  const said = []
  const note = (line) => {
    if (said.push(line) > 40) said.shift()
    console.debug(line)
  }
  const program = await createGame({ host: here, print: note, printErr: note })
  program.GL.makeContextCurrent(program.GL.registerContext(gl, { majorVersion: 2, minorVersion: 0, enableExtensionsByDefault: true }))
  for (const name in files) program.FS.writeFile(name, files[name])
  // Where a scripted run leaves its pictures (play/frame.h).
  const kept = '/tmp/bb-fast'
  program.FS.mkdirTree(kept)
  const collect = () => {
    for (const name of program.FS.readdir(kept)) {
      if (name[0] === '.') continue
      keep?.(name, program.FS.readFile(kept + '/' + name))
      program.FS.unlink(kept + '/' + name)
    }
  }
  const failed = (e) => {
    stopped = true
    // The game says why it stopped on its last line.
    const why = said.filter((line) => line.startsWith('Buttonbrook stopped')).pop()
    fault(why ? Error(why, { cause: e }) : e)
  }
  sound.fetchPak()
  try {
    program.ccall('gameBegin', null, ['string'], [args.join('\n')])
  } catch (e) {
    failed(e)
    throw await ended.catch((reason) => reason)
  }
  return {
    ended,
    // False once the game has stopped or a scripted run has played its frames.
    frame(buttons = 0) {
      if (stopped) return false
      buttons &= 127
      if (buttons !== lastButtons && changes.length < 256) changes.push((lastButtons = buttons))
      try {
        const more = program._gameFrame()
        if (!more) {
          program._gameEnd()
          stopped = true
          finish()
        }
        collect()
        return !!more
      } catch (e) {
        failed(e)
        return false
      }
    },
    silence: () => sound.soundStop(),
    stop() {
      stopped = true
      sound.close()
      gl.getExtension('WEBGL_lose_context')?.loseContext()
    },
  }
}
