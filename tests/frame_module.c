/* Fixture game module for tests/host_runtime.c: it draws nothing and counts
   the calls the host makes. The host test reaches `frame_fixture` through
   dlsym. */
#include "chirky.h"
#include "frame_fixture.h"

__attribute__((visibility("default"))) struct frame_fixture frame_fixture;

static bool init(const struct chirky_host_api *host, const char *config_path)
{
    (void)host; (void)config_path;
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
