# Buttonbrook (built)

This folder is a built product, installed here by the Buttonbrook
repository's `Chirky-fast/build-web.sh <this checkout>`. Do not edit anything
in it: change the game in that repository, run the script again, and commit
what it leaves here.

Built from Buttonbrook commit 6632420.

- `game.conf` puts Buttonbrook in the launcher. In a browser it is the
  program in `web/` (see `docs/platform-api.md`, "Browser programs"): the
  game and its renderer compiled to one WebAssembly program, the page's side
  of it, the town and the recorded voices. `make web` packages the folder as
  it is.
- On a Pi the game is not built from this repository either. Its module
  (`build/games/bb-town.so`), its program and its private graphics driver are
  installed on the console by the Buttonbrook repository's `Lab/adapter.sh`,
  `Lab/push.sh` and `Lab/promote.sh`. A console without them lists the game
  and cannot start it.
- The `*-LICENSE.txt` files in `web/` are the notices for the interface's
  font, the pronunciation list and the matrix arithmetic the program
  includes.
