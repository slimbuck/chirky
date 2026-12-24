/* Fixture game module for tests/host_runtime.c: it draws nothing and counts
   the calls the host makes. The host test reaches `frame_fixture` through
   dlsym. */
#include <stdlib.h>
#include "chirky.h"
#include "frame_fixture.h"

__attribute__((visibility("default"))) struct frame_fixture frame_fixture;

/* What a C++ module's static objects do: an exit handler under the module's
   own handle. The console's unload must run it (src/platform/linux/module_end.c);
   the host test looks for the mark it leaves. */
extern int __cxa_atexit(void (*handler)(void *), void *argument, void *module);
extern void *__dso_handle __attribute__((visibility("hidden")));
static void ended(void *unused) { (void)unused; setenv(FRAME_FIXTURE_ENDED, "1", 1); }

static bool init(const struct chirky_host_api *host, const char *config_path)
{
    (void)host; (void)config_path;
    __cxa_atexit(ended, NULL, &__dso_handle);
    frame_fixture.inits++;
    return true;
}
static void update(const struct chirky_input *input) { (void)input; frame_fixture.updates++; }
static void render(void) { frame_fixture.renders++; }
static void shutdown(void) {}

/* The host asks for the entry point once per launch, before init(), so every
   launch starts from the same fixture state. */
__attribute__((visibility("default"))) const struct chirky_game_api *chirky_game_entry(void)
{
    static const struct chirky_game_api api = {CHIRKY_ABI_VERSION, init, shutdown, update, render};
    frame_fixture = (struct frame_fixture){0};
    return &api;
}
