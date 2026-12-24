CC ?= cc
.DEFAULT_GOAL := all
NODE ?= node

CPPFLAGS += -D_GNU_SOURCE -Iinclude -Isrc -Isrc/platform/linux
CFLAGS += -std=c11 -O2 -Wall -Wextra -Wpedantic
LDLIBS += -pthread -ldl -Wl,--no-as-needed -l:libdrm.so.2 -l:libgbm.so.1 -l:libEGL.so.1 -l:libGLESv2.so.2 -lm

TARGET := build/chirky-host
CORE_SOURCES := src/asset_store.c src/runtime.c src/console.c src/link.c
PLATFORM_SOURCES := src/platform/linux/asset_platform.c src/platform/linux/audio_mixer.c src/platform/linux/director_client.c src/platform/linux/save_store.c src/platform/linux/link_socket.c
LINUX_HEADERS := $(wildcard src/platform/linux/*.h)
SOURCES := src/platform/linux/host.c src/platform/linux/input_bindings.c src/rect_renderer.c $(CORE_SOURCES) $(PLATFORM_SOURCES)
GAME_SOURCES := $(wildcard games/*/game.c)
GAME_TARGETS := $(patsubst games/%/game.c,build/games/%.so,$(GAME_SOURCES))
# A game is one module, written in C (games/<id>/game.c and the .c files
# beside it) or in C++ (games/<id>/game.cpp and every .cpp below it).
CXX ?= c++
CXX_GAME_SOURCES := $(wildcard games/*/game.cpp)
GAME_TARGETS += $(patsubst games/%/game.cpp,build/games/%.so,$(CXX_GAME_SOURCES))
# No fused multiply-add: the same arithmetic from every compiler and target,
# so a picture or a recorded run made with one can be compared with another's.
GAME_CXXFLAGS := -std=c++17 -O3 -ffp-contract=off -fno-math-errno -Wall -Wextra -fvisibility=hidden -pthread

.PHONY: all clean test benchmark performance-benchmark web pi pi-toolchain pi-test play play-test play-test-web play-record

EMSDK ?= $(HOME)/.cache/chirky/emsdk-$(shell cat .emscripten-version)
EMCC ?= $(if $(wildcard $(EMSDK)/upstream/emscripten/emcc),$(EMSDK)/upstream/emscripten/emcc,emcc)
WEB_FLAGS = -D_GNU_SOURCE -Iinclude -Isrc -std=c11 -O2 -Wall -Wextra -sGL_PREINITIALIZED_CONTEXT=1 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1 -sFORCE_FILESYSTEM=1 -sEXPORTED_RUNTIME_METHODS=FS,ccall,HEAPU8 --no-entry
WEB_COMMON = src/platform/web/host.c src/platform/web/asset_platform.c src/rect_renderer.c $(CORE_SOURCES)
WEB_HEADERS = $(wildcard include/*.h src/*.h src/platform/web/*.h)
WEB_TARGETS = $(patsubst games/%/game.c,build/web/%.wasm,$(wildcard games/*/game.c)) $(patsubst games/%/game.cpp,build/web/%.wasm,$(wildcard games/*/game.cpp))
EMXX ?= $(patsubst %emcc,%em++,$(EMCC))
.SECONDEXPANSION:

web: bb-town-build build/web/launcher.js $(WEB_TARGETS)
	$(NODE) tools/web-assets.js

.PHONY: texture-tests-web
texture-tests-web: check-web-toolchain
	EMCC="$(EMCC)" TEXTURE_TEST_DIR=build/texture-tests sh tools/texture-tests.sh --web

.PHONY: check-web-toolchain
check-web-toolchain:
	python3 tools/check-web-toolchain.py "$(EMCC)"

build/web/launcher.js $(WEB_TARGETS): | check-web-toolchain

build/web/launcher.js: $(WEB_COMMON) $(WEB_HEADERS) .emscripten-version
	mkdir -p $(@D)
	$(EMCC) $(WEB_FLAGS) -sMAIN_MODULE=1 $(WEB_COMMON) -o $@

build/web/%.wasm: games/%/game.c $$(wildcard games/$$*/*.c games/$$*/*.h) $(WEB_HEADERS) .emscripten-version
	mkdir -p $(@D)
	$(EMCC) -D_GNU_SOURCE -Iinclude -std=c11 -O2 -Wall -Wextra -fvisibility=hidden -sSIDE_MODULE=2 -sEXPORTED_FUNCTIONS=_chirky_game_entry $(wildcard games/$*/*.c) -o $@

# A C++ game: every .cpp below its folder, as for the Pi. The browser has
# one thread.
build/web/%.wasm: games/%/game.cpp $$(shell find games/$$* -name '*.cpp' -o -name '*.h') $(WEB_HEADERS) .emscripten-version
	mkdir -p $(@D)
	$(EMXX) -D_GNU_SOURCE -Iinclude $(filter-out -pthread,$(GAME_CXXFLAGS)) -sSIDE_MODULE=2 -sEXPORTED_FUNCTIONS=_chirky_game_entry $(shell find games/$* -name '*.cpp') -o $@

all: bb-town-build $(TARGET) build/chirky-link $(GAME_TARGETS)

# Buttonbrook's story is data (games/bb-town/assets/story.json). Every build
# first has the game layer read it on this machine, so a story the game would
# refuse fails here and reaches no console, and makes the town's files again
# when the story's buildings are no longer the ones they were made from.
# "make bb-town" does both whatever has changed (tools/bb-town/town.cjs).
.PHONY: bb-town bb-town-build
bb-town:
	$(NODE) tools/bb-town/town.cjs
bb-town-build:
	$(NODE) tools/bb-town/town.cjs --build

$(TARGET): $(SOURCES) $(wildcard include/*.h src/*.h) $(LINUX_HEADERS)
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SOURCES) -o $@.next $(LDLIBS)
	mv $@.next $@

# The relay an SSH session runs to carry the link (src/platform/linux/link_relay.c).
build/chirky-link: src/platform/linux/link_relay.c
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@

.SECONDEXPANSION:
build/games/%.so: games/%/game.c $$(wildcard games/$$*/*.c games/$$*/*.h) $(wildcard include/*.h)
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude -fPIC -shared $(filter %.c,$^) -lm -o $@.next
	mv $@.next $@

# One compiler run for the whole module. GL comes from the host's process.
build/games/%.so: games/%/game.cpp $$(shell find games/$$* -name '*.cpp' -o -name '*.h') $(wildcard include/*.h)
	mkdir -p $(@D)
	$(CXX) -D_GNU_SOURCE -Iinclude $(GAME_CXXFLAGS) -fPIC -shared $(filter %.cpp,$^) -lm -o $@.next
	mv $@.next $@

# The Pi build, made on this machine: `make pi` cross-compiles the console and
# every game into build/pi, laid out as an installed console, and writes its
# build.json. `make` above stays the build for the machine it runs on.
# The compiler is the zig release named in .zig-version (its clang, linker
# and C library for 64-bit Arm Linux); the Pi's display libraries and GLES
# headers are a copy from a Pi. tools/setup.sh puts both in ~/.cache/chirky.
ZIG ?= $(HOME)/.cache/chirky/zig-$(shell cat .zig-version)/zig
PI_LIBS ?= $(HOME)/.cache/chirky/pi-libs
# glibc 2.36 is Debian 12's, so a build also starts on a Pi that is one
# release behind. cortex_a53 is the Pi 3 and the Pi Zero 2. zig defines
# NDEBUG whenever it optimises; -UNDEBUG keeps every assert, as `make` does.
PI_TARGET := -target aarch64-linux-gnu.2.36 -mcpu=cortex_a53 -UNDEBUG
PI_CC = "$(ZIG)" cc $(PI_TARGET)
PI_CXX = "$(ZIG)" c++ $(PI_TARGET)
PI_CPPFLAGS := -D_GNU_SOURCE -Iinclude -Isrc -Isrc/platform/linux -isystem $(PI_LIBS)/include
PI_CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic
# The libraries by file: their names carry versions the Pi has no
# development links for.
PI_LDLIBS = -pthread -ldl -Wl,--no-as-needed $(PI_LIBS)/lib/libdrm.so.2 $(PI_LIBS)/lib/libgbm.so.1 $(PI_LIBS)/lib/libEGL.so.1 $(PI_LIBS)/lib/libGLESv2.so.2 -lm
# Every module made here ends with this file: zig links no start file to run
# a module's own exit handlers when the console unloads it (the file says more).
PI_MODULE_END := build/pi-objects/module_end.o
PI_OUT := build/pi
PI_GAME_TARGETS := $(patsubst build/games/%,$(PI_OUT)/build/games/%,$(GAME_TARGETS))

pi: bb-town-build pi-toolchain $(PI_OUT)/build/chirky-host $(PI_OUT)/build/chirky-link $(PI_GAME_TARGETS)
	$(NODE) tools/pi-package.cjs

pi-toolchain:
	@$(NODE) tools/pi-toolchain.cjs "$(ZIG)" "$(PI_LIBS)"

$(PI_OUT)/build/chirky-host: $(SOURCES) $(wildcard include/*.h src/*.h) $(LINUX_HEADERS) .zig-version | pi-toolchain
	mkdir -p $(@D)
	$(PI_CC) $(PI_CPPFLAGS) $(PI_CFLAGS) -s $(SOURCES) -o $@.next $(PI_LDLIBS)
	mv $@.next $@

# The relay an SSH session runs to carry the link (src/platform/linux/link_relay.c).
$(PI_OUT)/build/chirky-link: src/platform/linux/link_relay.c .zig-version | pi-toolchain
	mkdir -p $(@D)
	$(PI_CC) $(PI_CFLAGS) -D_GNU_SOURCE -s $< -o $@.next
	mv $@.next $@

$(PI_MODULE_END): src/platform/linux/module_end.c .zig-version | pi-toolchain
	mkdir -p $(@D)
	$(PI_CC) $(PI_CFLAGS) -fPIC -c $< -o $@

$(PI_OUT)/build/games/%.so: games/%/game.c $$(wildcard games/$$*/*.c games/$$*/*.h) $(wildcard include/*.h) $(PI_MODULE_END) .zig-version | pi-toolchain
	mkdir -p $(@D)
	$(PI_CC) $(PI_CPPFLAGS) $(PI_CFLAGS) -s -fPIC -shared $(filter %.c,$^) $(PI_MODULE_END) -lm -o $@.next
	mv $@.next $@

# One compiler run for the whole module. GL comes from the host's process.
$(PI_OUT)/build/games/%.so: games/%/game.cpp $$(shell find games/$$* -name '*.cpp' -o -name '*.h') $(wildcard include/*.h) $(PI_MODULE_END) .zig-version | pi-toolchain
	mkdir -p $(@D)
	$(PI_CXX) -D_GNU_SOURCE -Iinclude -isystem $(PI_LIBS)/include $(GAME_CXXFLAGS) -s -fPIC -shared $(filter %.cpp,$^) $(PI_MODULE_END) -lm -o $@.next
	mv $@.next $@

clean:
	rm -rf build

# EGL pbuffer benchmark; leaves the running CRT host and its input untouched.
benchmark: build/games/rosey-chop.so
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections tools/render_benchmark.c src/rect_renderer.c $(PLATFORM_SOURCES) -pthread -Wl,--gc-sections -ldl -l:libEGL.so.1 -l:libGLESv2.so.2 -o build/render-benchmark
	./build/render-benchmark

# Build only: the explicit supervisor command temporarily takes over the CRT.
performance-benchmark: build/performance-benchmark $(GAME_TARGETS)

build/performance-benchmark: tools/performance_benchmark.c $(SOURCES) $(wildcard src/*.h include/*.h) $(LINUX_HEADERS)
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections tools/performance_benchmark.c src/platform/linux/input_bindings.c $(CORE_SOURCES) $(PLATFORM_SOURCES) -Wl,--gc-sections -ldl $(LDLIBS) -o $@

# Scripted play without a Pi or a display (docs/scripted-play.md). The player
# is the shared console and runtime with a software renderer, loading every
# game as a module through the same entry point the Pi uses.
# References must be the same bytes on every machine, so this build pins what
# compilers and C libraries are free to vary: no fused multiply-add, the Pi's
# unsigned plain char, and correctly rounded float maths (portable_math.h).
PLAY := build/chirky-play
PLAY_CFLAGS := -D_GNU_SOURCE -Iinclude -Isrc $(CFLAGS) -ffp-contract=off -funsigned-char
PLAY_SOURCES := src/platform/headless/host.c src/platform/headless/renderer.c src/platform/web/asset_platform.c $(CORE_SOURCES)
# A game that draws through the GPU service (gpu=1) cannot run here.
GPU_GAMES := $(patsubst games/%/game.conf,%,$(shell grep -ls '^gpu=1' games/*/game.conf))
PLAY_GAMES := $(filter-out $(GPU_GAMES),$(patsubst games/%/game.c,%,$(GAME_SOURCES)))
PLAY_MODULES := $(patsubst %,build/play/games/%.so,$(PLAY_GAMES))
$(PLAY): $(PLAY_SOURCES) $(wildcard include/*.h src/*.h src/platform/headless/*.h)
	mkdir -p $(@D)
	$(CC) $(PLAY_CFLAGS) $(PLAY_SOURCES) -ldl -lm -o $@
build/play/games/%.so: games/%/game.c $$(wildcard games/$$*/*.c games/$$*/*.h) $(wildcard include/*.h) src/platform/headless/portable_math.h
	mkdir -p $(@D)
	$(CC) $(PLAY_CFLAGS) -include src/platform/headless/portable_math.h -fPIC -shared $(filter %.c,$^) -lm -o $@

# make play GAME=phosphor-run INPUT=30:0,2:start,120:right CAPTURE=every:30
# SAFE=0,0 is the browser's whole 320x240 picture; SAFE=11,9 a Pi calibrated to 298x222.
OUT ?= build/play/run
play: $(PLAY) $(PLAY_MODULES)
	$(PLAY) $(if $(GAME),--game=$(GAME)) $(if $(INPUT),--input=$(INPUT)) $(if $(FRAMES),--frames=$(FRAMES)) $(if $(CAPTURE),--capture=$(CAPTURE)) $(if $(SAFE),--safe=$(SAFE)) $(if $(NAME),--name=$(NAME)) $(if $(BUILD),--build=$(BUILD)) --out=$(OUT)
	$(NODE) tools/play.cjs png $(OUT)

# Every scenario in tests/play against its approved reference.
play-test: $(PLAY) $(PLAY_MODULES)
	@for s in tests/play/*/*/scenario.conf; do d=$${s%/scenario.conf}; \
		$(PLAY) --scenario=$$d --out=build/play/check/$${d#tests/play/} >/dev/null; [ $$? -le 1 ] || exit 2; done
	$(NODE) tools/play.cjs check tests/play build/play/check
	$(NODE) --test tests/play_harness.test.cjs

# The same player and scenarios as WebAssembly under Node: the browser's
# compiler, C library and 32-bit data model against the same references.
PLAY_WEB_FLAGS = $(filter-out -Wpedantic,$(PLAY_CFLAGS))
play-test-web: check-web-toolchain
	mkdir -p build/play/web/games
	@for g in $(PLAY_GAMES); do \
		$(EMCC) $(PLAY_WEB_FLAGS) -include src/platform/headless/portable_math.h -fvisibility=hidden -sSIDE_MODULE=2 \
			-sEXPORTED_FUNCTIONS=_chirky_game_entry games/$$g/*.c -o build/play/web/games/$$g.so || exit 2; done
	$(EMCC) $(PLAY_WEB_FLAGS) -sMAIN_MODULE=1 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=node $(PLAY_SOURCES) -o build/play/web/chirky-play.js
	@for s in tests/play/*/*/scenario.conf; do d=$${s%/scenario.conf}; \
		$(NODE) build/play/web/chirky-play.js --scenario=$$d --modules=build/play/web/games --out=build/play/check-web/$${d#tests/play/} >/dev/null; [ $$? -le 1 ] || exit 2; done
	$(NODE) tools/play.cjs check tests/play build/play/check-web

# Deliberately approve what a scenario looks like now: make play-record SCENARIO=<group>/<name>
play-record: $(PLAY) $(PLAY_MODULES)
	@test -f tests/play/$(SCENARIO)/scenario.conf || { echo "usage: make play-record SCENARIO=<group>/<name>, with tests/play/<group>/<name>/scenario.conf"; exit 2; }
	@for run in first second; do $(PLAY) --scenario=tests/play/$(SCENARIO) --out=build/play/record/$$run >/dev/null; [ $$? -le 1 ] || exit 2; done
	$(NODE) tools/play.cjs record tests/play/$(SCENARIO) build/play/record/first build/play/record/second

# The C tests of the portable code and the Linux host. Each is one program:
# its name here, and below what it is compiled from. `make test` builds and
# runs them on this machine; `make pi-test` builds the same programs for a
# Pi and runs them there. To add a test, add its name here and a TEST_ line.
C_TESTS := circuit-clash circuit-workbench ui-service rosey-runtime console link build-id runtime save-store \
	asset-store asset-awaited audio-mixer audio-samples texture-splash platform-runtime trace profile \
	gpu-timing director-client splash-runtime launcher-runtime host-runtime phosphor-runtime robot-runtime \
	bramble-runtime
TEST_circuit-clash := tests/circuit_clash.c
TEST_circuit-workbench := tests/circuit_workbench.c
TEST_ui-service := tests/ui_service.c
TEST_rosey-runtime = tests/rosey_runtime.c $(wildcard games/rosey-chop/*.c) -lm
TEST_console := tests/console.c src/console.c
TEST_link := tests/link.c src/link.c src/console.c
TEST_build-id := tests/build_id.c
TEST_runtime := tests/runtime.c src/runtime.c
TEST_save-store := tests/save_store.c src/platform/linux/save_store.c
TEST_asset-store := tests/asset_store.c src/asset_store.c src/platform/linux/asset_platform.c -pthread
TEST_asset-awaited := tests/asset_awaited.c src/asset_store.c
TEST_audio-mixer := tests/audio_mixer.c -pthread -ldl
TEST_audio-samples := tests/audio_samples.c src/asset_store.c src/platform/linux/asset_platform.c -pthread -ldl
TEST_texture-splash := tests/texture_splash.c
TEST_platform-runtime := tests/platform_runtime.c src/asset_store.c src/platform/linux/asset_platform.c -pthread -ldl -lm
TEST_trace := tests/trace.c
TEST_profile := tests/profile.c
TEST_gpu-timing := tests/gpu_timing.c
TEST_director-client := tests/director_client.c src/platform/linux/director_client.c -pthread
TEST_splash-runtime := tests/splash_runtime.c
TEST_launcher-runtime := tests/launcher_runtime.c
# $(GLES) is the one library a test links that the two builds name differently.
TEST_host-runtime = -ffunction-sections -fdata-sections tests/host_runtime.c src/platform/linux/input_bindings.c src/rect_renderer.c $(CORE_SOURCES) $(PLATFORM_SOURCES) -pthread -Wl,--gc-sections -ldl $(GLES)
TEST_phosphor-runtime = -Igames/phosphor-run tests/phosphor_runtime.c $(wildcard games/phosphor-run/*.c) -lm
TEST_robot-runtime := -Igames/phosphor-run tests/robot_runtime.c games/phosphor-run/robot.c -lm
TEST_bramble-runtime = tests/bramble_runtime.c $(wildcard games/bramble-hollow/*.c) src/asset_store.c src/platform/linux/asset_platform.c -pthread -lm
# What a test is given, where it takes anything: paths under the folder the
# tests run in, which holds build/games and build/tests/frame-module.so.
ARGS_platform-runtime := build/games
ARGS_host-runtime := build

define c_test
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TEST_$(1)) -o /tmp/$(1)-test
	/tmp/$(1)-test $(addprefix $(CURDIR)/,$(ARGS_$(1)))

endef
define pi_c_test
	$(PI_CC) $(PI_CPPFLAGS) $(PI_CFLAGS) $(TEST_$(1)) -o $(PI_TEST_OUT)/bin/$(1)

endef

test: GLES := -l:libGLESv2.so.2
test: $(GAME_TARGETS) play-test
	mkdir -p build/tests
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared tests/frame_module.c -o build/tests/frame-module.so
	$(foreach name,$(C_TESTS),$(call c_test,$(name)))
	$(NODE) --test tests/circuit_art.cjs
	python3 tests/circuit_sounds.py
	$(NODE) --test tests/workbench_audio.cjs
	$(NODE) --test workshop/character-tuning.test.js
	$(NODE) --test tests/launcher_art.cjs
	$(NODE) --test tests/ui_atlas.cjs
	python3 tests/profile_report.py
	python3 tests/performance_analysis.py
	python3 tests/gpu_profiler.py
	$(NODE) --test workshop/editors.test.js workshop/link.test.js workshop/live.test.js workshop/launcher.test.js workshop/devices.test.js workshop/deploy.test.js workshop/provision.test.js workshop/play.test.js workshop/robot-preview.test.js tests/robot_asset.test.cjs tests/architecture.test.cjs tests/director_server.test.mjs tests/game_catalog.test.cjs tests/player_audio.cjs tests/player_input.cjs tests/build_manifest.cjs tests/build_store.cjs tests/install.test.cjs tests/web_package.cjs tests/bb-town/story.test.cjs tests/bb-town/speed.test.cjs
	sh tests/service_install.sh
	python3 tests/provision.py

# The same C tests, built here for a Pi and run on one, in a folder of their
# own beside the console's (never in it): make pi-test DEVICE=<name>.
# The device is one the workshop's configuration lists.
PI_TEST_OUT := build/pi-test
pi-test: GLES = $(PI_LIBS)/lib/libGLESv2.so.2
pi-test: pi
	@test -n "$(DEVICE)" || { echo "usage: make pi-test DEVICE=<name>"; exit 2; }
	mkdir -p $(PI_TEST_OUT)/bin
	$(PI_CC) $(PI_CPPFLAGS) $(PI_CFLAGS) -fPIC -shared tests/frame_module.c $(PI_MODULE_END) -o $(PI_TEST_OUT)/frame-module.so
	$(foreach name,$(C_TESTS),$(call pi_c_test,$(name)))
	$(NODE) tools/pi-test.cjs $(DEVICE) $(foreach name,$(C_TESTS),$(name):$(ARGS_$(name)))

# Local development tool: same robot evaluator and renderer, outside the public package.
.PHONY: robot-preview
robot-preview: build/robot-preview/preview.js
build/robot-preview/preview.js: tools/phosphor-preview.c games/phosphor-run/robot.c games/phosphor-run/robot.h src/rect_renderer.c $(WEB_HEADERS) .emscripten-version | check-web-toolchain
	mkdir -p $(@D)
	$(EMCC) $(WEB_FLAGS) tools/phosphor-preview.c games/phosphor-run/robot.c src/rect_renderer.c -o $@

.PHONY: robot-review
.PHONY: animation-workbench
animation-workbench: build/animation-workbench/circuit-clash/preview.js
build/animation-workbench/circuit-clash/preview.js: tools/circuit-workbench.c games/circuit-clash/game.c $(wildcard games/circuit-clash/*.h) $(WEB_HEADERS) .emscripten-version | check-web-toolchain
	mkdir -p $(@D)
	$(EMCC) $(WEB_FLAGS) tools/circuit-workbench.c -o $@

robot-review:
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections tools/robot-review.c games/phosphor-run/robot.c src/rect_renderer.c -Wl,--gc-sections -l:libEGL.so.1 -l:libGLESv2.so.2 -lm -o build/robot-review
	./build/robot-review build/robot-gpu-review.ppm
