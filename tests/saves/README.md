# Saves from earlier builds

A save outlives the build that wrote it (docs/workshop.md, decision 10). Each
game that saves keeps real saves here, in `<game>/<when>/<record>`, and its
test loads every one with the current code: a change that can no longer read
an old save fails there, not on a player's console.

- `phosphor-run/`: score records copied from a Pi with
  `node tools/device.cjs saves keep`, the players' initials replaced by AAA.
  `tests/phosphor_runtime.c` loads each set.
- Buttonbrook keeps its own beside its check: `tests/bb-town/saves/`.

Add a set when a game's records change shape. Never edit or delete one to
make a test pass.
