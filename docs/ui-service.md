# Interface service (ABI 18)

Status: implemented on both hosts, with Rosey Chop's title and result cards as
the first consumer. The last section lists what is proposed and not built.

## Why

Before ABI 18 a game could draw text only with the fixed 5x7 font, and anything
that looked like a panel had to be stacked from `fill_rect` calls. Buttonbrook
needed a proper interface at this resolution and built one outside the
platform: a proportional anti-aliased font, rounded panels with a shadow, round
button caps and a row of button hints. This service moves the generic part of
that work into the platform so every game gets it from three host calls.

## What a game sees

Three optional callbacks at the end of `struct chirky_host_api`, and one
portable helper header, `include/chirky_ui.h`, that turns them into the calls a
game normally wants. Both hosts implement all three; a game that needs them
checks `chirky_ui_available(api)` once in `init`.

| Host callback | What it does |
| --- | --- |
| `ui_text(context, font, x, baseline, text, colour)` | Draws UTF-8 text in one of two faces and returns the x of the pen after the last character. With `colour.a == 0` it draws nothing and still returns the pen, which is how text is measured. |
| `ui_panel(context, panel)` | Draws one rounded panel described by `struct chirky_ui_panel`: fill colour, optional one-pixel ring, optional drop shadow. |
| `ui_button_cap(context, action, x, y, colour)` | Draws the cap of the control currently mapped to a logical button, as it looks on the device in use, and returns its width. With `colour.a == 0` it only measures. |

A colour is one `struct chirky_ui_colour { r, g, b, a }` with straight alpha.
Coordinates are logical viewport pixels with the origin at the bottom left, as
for every other drawing call. The host clips to the viewport and adds the CRT
offset; a game never does.

- **Text.** `x` is the pen position and `baseline` is the row the letters stand
  on: a capital letter covers rows `baseline` to `baseline + cap height - 1`,
  and a descender reaches below `baseline`. The two faces are
  `CHIRKY_UI_FONT_TEXT` (line height 12) and `CHIRKY_UI_FONT_BOLD` (line
  height 13). Supported characters are ASCII 32 to 126, `‘ ’ “ ” … · × é – —`
  and the four arrows `← ↑ → ↓`. Anything else draws `?`.
- **Panel.** `x, y` is the bottom-left corner. Corners have a fixed radius of
  four pixels, so a panel is at least 8 by 8; a smaller one is not drawn. The
  shadow is black at the given opacity, two pixels below the panel, and only
  the part that shows is drawn.
- **Button cap.** `x, y` is the bottom-left corner. A cap is 11 pixels tall. A
  one-character label gives an 11-pixel circle; a word such as `SELECT` gives
  a pill of the same height, six pixels wider than its letters. The label is
  the one `button_label` returns, so it follows the device in use and its
  mapping. The labels of an unnamed controller are shortened to fit a cap:
  `BTN 3` is printed `B3` and `AX1 NEG` is printed `A1-`. Always measure a
  cap; never assume its width.
- **What a cap looks like is the console's.** A player should see the button
  that is under their thumb, so the look follows the device in use
  (`ui_cap_look` in `src/ui.h`), in every game, with no code in the game:

  | Device in use | Cap |
  | --- | --- |
  | A controller with the SNES layout | The pad's own colours: A red, B yellow with a dark letter, X blue, Y green. Start, Select and the D-pad are slate. |
  | A keyboard | A key: square corners, a light face with a darker front edge and a dark letter. The Primary key is coral and the Secondary key teal. |
  | A touch screen | Round, coral for Primary and teal for Secondary, like the buttons on the screen; the rest slate. |
  | Any other controller | Round, in the game's `colour`, with a white letter. |

  The game's `colour` therefore only shows on a controller the console does
  not know, and its opacity fades any cap. Do not choose it to mean a
  particular button, and do not name a button's colour in words ("press the
  green button"). A cap's width depends on its label alone, never on its
  look. To teach the console another controller, add its look to
  `ui_cap_look`, the device to `enum ui_cap_device`, and say in each host
  when it is in use (`button_source` in `src/platform/linux/host.c`,
  `onButtonDevice` in `web/player.js`).

`include/chirky_ui.h` adds, as inline functions over those three calls:

| Helper | Use |
| --- | --- |
| `chirky_ui_available(api)` | True when the host offers the service. |
| `chirky_ui_text(api, font, x, baseline, text, colour)` | Draw, with the colour as one `struct chirky_ui_colour`. |
| `chirky_ui_text_width(api, font, text)` | Measure. |
| `chirky_ui_text_centred(api, font, centre_x, baseline, text, colour)` | Draw centred on a column. |
| `chirky_ui_wrap(api, font, text, width, line, capacity)` | Copy the next line that fits `width` into `line` and return the rest of the text. |
| `chirky_ui_text_wrapped(api, font, x, baseline, width, text, colour, centred)` | Draw a paragraph, return the number of lines. With a transparent colour it only counts them. |
| `chirky_ui_line_height(font)` | 12 or 13: the step between baselines. |
| `chirky_ui_panel(api, x, y, width, height, fill, edge, shadow)` | A panel without filling in the struct. |
| `chirky_ui_card(api, x, y, width, height, fill, edge)` | A panel with the standard shadow. |
| `chirky_ui_button_cap(api, action, x, y, colour)` | One cap; returns its width. |
| `chirky_ui_hint_width` / `chirky_ui_hint` | A button cap followed by what it does. |
| `chirky_ui_hints(api, centre_x, y, hints, count, colour)` | A centred row of hints. |

### Example

```c
#include "chirky_ui.h"

static const struct chirky_ui_colour cream={255,248,228,255},ink={80,53,35,255},
    white={255,255,255,255},teal={40,120,106,255};

static void draw_pause_card(const struct chirky_host_api *api)
{
    int w=200,h=76,x=(api->screen_width-w)/2,y=(api->screen_height-h)/2;
    chirky_ui_card(api,x,y,w,h,cream,white);
    chirky_ui_text_centred(api,CHIRKY_UI_FONT_BOLD,x+w/2,y+h-18,"Paused",ink);
    chirky_ui_text_wrapped(api,CHIRKY_UI_FONT_TEXT,x+10,y+h-34,w-20,
        "Your garden is safe while the game waits.",ink,true);
    const struct chirky_ui_hint hints[]={
        {CHIRKY_BUTTON_PRIMARY,"Continue",teal},{CHIRKY_BUTTON_SECONDARY,"Quit",teal}};
    chirky_ui_hints(api,x+w/2,y+8,hints,2,ink);
}
```

Rules that keep it hard to misuse:

- Every call is a no-op or a measure when it cannot draw; none of them fails.
- There is no font size, scale or stretch argument. One glyph texel is always
  one framebuffer pixel.
- Colours are straight alpha. Opaque is `a = 255`.
- Draw the interface after the scene. Consecutive interface calls share one
  texture, so a whole card is one or two GPU batches; a `fill_rect` or sprite
  between them splits the batch.

## How it is built

```text
assets/ui/source/Nunito.woff2 ─┐
assets/ui/shapes.txt ──────────┼─ tools/build-ui-atlas.sh ─┬─ src/ui_atlas.h        (compiled into both hosts)
                               │   (tools/ui-atlas.swift)   ├─ assets/ui/atlas.png   (the same texels, for review and tests)
                               │                            ├─ assets/ui/atlas-4x.png (preview on grey)
                               │                            └─ assets/ui/manifest.json
```

- `src/ui_atlas.h` (generated) holds one 256x64 coverage atlas, four bits per
  texel (8 KiB in the program), and the glyph and shape tables. A texel is white at one of sixteen
  opacities: clear, solid, or one of fourteen between. There is no colour in the
  atlas; every quad is tinted when drawn.
- `src/ui.h` (portable) turns a call into quads: destination rectangle, source
  rectangle, tint. It contains the UTF-8 decoder, glyph lookup, the 9-slice and
  the cap. It knows nothing about GL.
- `src/ui_gpu.h` (portable, used by both hosts) owns the texture. It expands the
  atlas to RGBA once, on the first interface draw, and sends each quad through
  `rect_renderer_sprite_clipped` with the host's offset and clip. The texture
  survives game switches and is deleted with the renderer.
- Each host adds three thin callbacks that pass its own offset and viewport.
  There is no host-specific layout, so the two hosts emit the same quads.

Nothing is resampled at run time. Glyph quads are always drawn 1:1. The only
stretched quads are the flat middles of panels and caps, which sample a single
texel.

### The font

The font is Nunito (SIL Open Font Licence, `assets/ui/source/OFL.txt`),
rasterised offline straight onto the 320x240 pixel grid. The settings are the
ones the user approved in Buttonbrook after rejecting on/off glyphs:

- `text`: 10 px, weight 700, line height 12. `bold`: 11 px, weight 800, line
  height 13.
- Outlines are stretched a few percent vertically so the x-height is a whole
  number of texels. That keeps the tops of lower-case letters on one row.
  Widths and advances are the font's own, rounded to whole pixels.
- Signs that do not stand on the baseline (`+ = - – — · × ~ < > *`) move up or
  down by less than a texel to where their strokes are sharpest.
- Coverage is quantised to sixteen levels. Glyph edges stay anti-aliased;
  panel and cap masks are hard-edged pixel art.
- The four arrows are hand-drawn 7x7 masks in `assets/ui/shapes.txt`, shared by
  both faces. The hosts' direction labels use them, and at this size a drawn
  arrow reads better than a rasterised one.

### One build command and a manifest

```sh
sh tools/build-ui-atlas.sh          # regenerate the four outputs
sh tools/build-ui-atlas.sh --check  # regenerate into a temporary folder and byte-compare
```

The generator uses CoreText, so it needs a Mac with the Xcode command-line
tools. Everything else, including every test, runs anywhere. CoreText is not
guaranteed to rasterise identically across macOS releases, so the manifest
records the release that produced the approved atlas, and `--check` is a
regeneration check for that release rather than a test `make test` runs.

`assets/ui/manifest.json` records the atlas size, gutter, opacity levels, each
face's size, weight, line height, ascent, descent, cap height and x-height,
every glyph (`code, x, y, w, h, left, top, advance`), every shape rectangle,
the generator's macOS version, and SHA-256 hashes of the sources and outputs.

Do not edit `src/ui_atlas.h` or `assets/ui/atlas.png` by hand. To change a
shape, edit `assets/ui/shapes.txt`; to change the faces, edit the `faces` list
in `tools/ui-atlas.swift`. Then rebuild, look at `atlas-4x.png` and at 1x, run
the tests, and update the approved reference images on purpose.

## ABI change

`CHIRKY_ABI_VERSION` goes from 17 to 18. The three callbacks are appended to
`struct chirky_host_api` and three small types are added (`enum
chirky_ui_font`, `struct chirky_ui_colour`, `struct chirky_ui_panel`), so no
existing field moves, but the host and every game module must be rebuilt
together as for any ABI change. The callbacks are optional in the ABI, as a
group: a game that uses them tests `chirky_ui_available(api)` once. Both hosts
in this repository always provide them.

Line heights are part of the contract (`CHIRKY_UI_TEXT_LINE`,
`CHIRKY_UI_BOLD_LINE` in `include/chirky_ui.h`). Changing a face's size is an
ABI change because it moves every game's layout.

## Identical output on both hosts

The quads are identical by construction: both hosts run `src/ui.h` and
`src/ui_gpu.h` and differ only in the offset they add. The texels are the same
atlas. What the hosts do not share is the GPU's blend arithmetic: an
anti-aliased texel is blended by the GPU, and GLES does not define the rounding
to the last bit. So the tests check two things separately.

- `tests/ui_service.c` (portable C, part of `make test`) composites the quads in
  software with defined integer arithmetic and compares a sample sheet with
  `tests/references/ui-service.ppm` byte for byte. It also checks measuring,
  wrapping, clipping at every edge and the fallback glyph.
- `tests/ui_renderer.c` draws the same sheet through the real renderer
  (`src/ui_gpu.h` and `src/rect_renderer.c`, with the hosts' 16,12 offset) and
  compares the framebuffer with the software result: exact on opaque and clear
  texels, within one step per channel on blended ones. It also checks that
  nothing is drawn outside the viewport and that the atlas is uploaded once.
  `tools/texture-tests.sh` runs it on Mesa GLES2 and builds it for WebGL;
  `tools/texture-browser.cjs` runs the WebGL page in headless Chrome. In
  headless Chrome's software WebGL (SwiftShader) on the development Mac the
  frame was equal to the software result on every channel of every pixel, so
  it also matched the approved image byte for byte.
- `tests/ui_atlas.cjs` checks the manifest against the committed atlas: size,
  one clear texel around every cell, levels, hashes, face metrics, and that the
  PNG and the compiled header hold the same texels and tables.

The approved image of the sample sheet (both faces, every character, clipping
at each edge, panels and caps):

![The interface sample sheet at four times its size](media/ui-service/sample-sheet-4x.png)

To change an approved image on purpose, run the test once with
`CHIRKY_UPDATE_REFERENCES=1`, look at the new image at 1x and enlarged, and
commit it with the change. A failing comparison writes what it drew to
`build/<name>-actual.ppm`.

## First consumer: Rosey Chop

Rosey Chop's title instructions and its result card (won, stung, storm) use the
service. Its in-play HUD and garden are unchanged. `tests/rosey_runtime.c`
renders the screens with the software compositor and compares the title, win
and sting screens with approved images in `tests/references/`. It also checks
that every quad stays inside the viewport at three viewport sizes with
controller, keyboard and unnamed-controller labels.

The game requires the service: `init` fails on a host without it. There is one
drawing path, not an old one kept as a fallback.

Before and after, at three times their size (the 1x files are beside them in
`docs/media/ui-service/`):

| Before (5x7 font, stacked rectangles) | After (interface service) |
| --- | --- |
| ![Title before](media/ui-service/rosey-title-before-3x.png) | ![Title after](media/ui-service/rosey-title-after-3x.png) |
| ![Won before](media/ui-service/rosey-win-before-3x.png) | ![Won after](media/ui-service/rosey-win-after-3x.png) |
| ![Stung before](media/ui-service/rosey-sting-before-3x.png) | ![Stung after](media/ui-service/rosey-sting-after-3x.png) |

`browser-title.png` and `browser-result.png` in the same folder are 1x frames
read back from the browser player's WebGL canvas on a real GPU (Chrome on an
Apple GPU), with keyboard labels. Compared with `tests/references/rosey-title.ppm`
pixel for pixel, the title frame is identical everywhere except the two rows
of button hints, where the labels differ (`N`, `M`, `ESC` against `B`, `Y`,
`SELECT`): the artwork and both anti-aliased lines of text match exactly, and
nothing is drawn outside the viewport. This was a manual check, not a test.

## Cost on the Pi

- One 256x64 RGBA texture (64 KiB of GPU memory), uploaded once on the first
  interface draw.
- One quad per visible glyph; a panel is up to 9 quads, plus up to 8 for the
  ring and 3 for the shadow. The texture batch holds 256 quads.
- Blended pixels are what cost on VC4. Text covers few pixels. A panel's fill
  is blended only because it shares the batch with its corners; a card of
  230x140 is about 32,000 blended pixels, under half the screen once. The
  shadow draws only its visible strip and the ring skips its empty middle.

Not yet measured on a Pi. See the remaining steps.

## Proposed, not implemented

- **Console menus.** `src/console_ui.h` draws Fredoka masks as runs of
  `fill_rect`, pre-mixing each coverage level with a known background colour.
  It could draw through `src/ui.h` instead: add Fredoka's three sizes as more
  faces in the same atlas (the generator already takes a list of faces),
  replace `launcher_text` with `ui_text` and `launcher_round` with `ui_panel`,
  and delete `include/launcher_font.h`. The console already receives a
  `chirky_host_api`, so no new plumbing is needed. This would also let menu
  text sit over artwork, which pre-mixed colours cannot. It changes approved
  console visuals, so it should be its own reviewed change. Until then the
  console keeps Fredoka and games get Nunito.
- **Icons.** Buttonbrook's coloured pictures (heart, gem, sword) are game art
  and belong in a game's own atlas through `draw_sprite`. A shared D-pad mask
  for "move" hints is the one icon that probably belongs here.
- **A translucent fill and progress bars.** Not added because the first
  consumer does not need them.
- **Other games.** Phosphor Run, Bramble Hollow and Circuit Clash still use the
  5x7 font.
- **Regenerating off a Mac.** A FreeType-based generator would run anywhere but
  renders thinner stems than the approved CoreText output, so it would need its
  own visual review.

## Remaining verification

- Run `make` and `make test` on Linux. On the Mac this was developed on,
  `make test` stops at `tests/asset_store.c` for an unrelated reason. The
  steps after it that can build on macOS were run by hand and pass, including
  `tests/platform_runtime.c`. The Linux host, the two benchmark tools,
  `tests/host_runtime.c` and `tests/ui_renderer.c` were compiled for aarch64
  Linux with clang against a Debian sysroot, without warnings, but not linked
  or run.
- Run `sh tools/texture-tests.sh` on Linux for the Mesa GLES2 comparison. Only
  the WebGL half ran here.
- Deploy to a Pi through the dashboard, launch Rosey Chop, take a snapshot of
  the title and a result card, and compare with the references at 1x. Check the
  frame time of a result card on the CRT.
