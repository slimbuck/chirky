// Buttonbrook as a browser program of the Chirky player (the Chirky
// repository's docs/platform-api.md, "Browser programs"). The player owns the
// launcher, the buttons, pause and menus, saved data and the page's sound;
// the game makes its own frames: 298 x 222, as on the console's screen.
import { play } from './host.mjs'

export default async function start(host) {
  let latest = null
  const game = await play({
    base: host.base,
    audio: host.audio,
    show: (pixels) => (latest = pixels),
    save: {
      read() {
        const bytes = host.save.read('progress')
        return bytes ? new TextDecoder().decode(bytes) : null
      },
      write(text) {
        if (!host.save.write('progress', new TextEncoder().encode(text))) throw Error('Not saved')
      },
    },
  })
  game.ended.then(() => host.fail(Error('Buttonbrook ended')), host.fail)
  // The first picture is ready before the console leaves its loading screen
  // (the game shows nothing on its very first frame).
  game.frame(0)
  game.frame(0)
  return {
    update: (held) => game.frame(held),
    frame() {
      const pixels = latest
      latest = null
      return pixels && { pixels, width: 298, height: 222 }
    },
    silence: game.silence,
    stop: game.stop,
  }
}
