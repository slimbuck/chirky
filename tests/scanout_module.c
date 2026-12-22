/* Fixture game module for tests/host_runtime.c. Built twice by `make test`:
   as is, it accepts the host's direct-presentation offer; with
   -DSCANOUT_FIXTURE_PLAIN it is the same module without the optional export.
   The host test reaches `scanout_fixture` through dlsym to script requests
   and to count the callbacks the host makes. */
#include "chirky.h"
#include "scanout_fixture.h"

#include <unistd.h>

CHIRKY_SCANOUT_EXPORT struct scanout_fixture scanout_fixture = {.request = CHIRKY_SCANOUT_NONE};

#ifndef SCANOUT_FIXTURE_PLAIN
void chirky_scanout_v1(struct chirky_scanout *scanout)
{
    struct scanout_fixture *f = &scanout_fixture;
    f->offer = scanout;
    f->connects++;
    f->connected_before_init = f->inits == 0;
    f->width = scanout->width; f->height = scanout->height;
    f->left = scanout->left; f->top = scanout->top;
    f->initial_request = scanout->request;
}
#endif

static bool init(const struct chirky_host_api *host, const char *config_path)
{
    (void)host; (void)config_path;
    struct scanout_fixture *f = &scanout_fixture;
    f->inits++;
    for (unsigned slot = 0; slot < CHIRKY_SCANOUT_SLOTS; ++slot) f->fds[slot] = -1;
    if (f->offer == NULL) return true;
    for (unsigned slot = 0; slot < SCANOUT_FIXTURE_EXPORTED; ++slot)
        f->fds[slot] = f->offer->export_fd(f->offer->context, slot, &f->pitch[slot],
                                           &f->modifier[slot]);
    uint32_t pitch; uint64_t modifier;
    f->out_of_range_fd = f->offer->export_fd(f->offer->context, CHIRKY_SCANOUT_SLOTS,
                                             &pitch, &modifier);
    f->missing_output_fd = f->offer->export_fd(f->offer->context, 0, NULL, &modifier);
    return true;
}

static void update(const struct chirky_input *input)
{
    (void)input;
    scanout_fixture.updates++;
    if (scanout_fixture.offer != NULL) scanout_fixture.offer->request = scanout_fixture.request;
}

static void render(void) { scanout_fixture.renders++; }

static void shutdown(void)
{
    struct scanout_fixture *f = &scanout_fixture;
    for (unsigned slot = 0; slot < CHIRKY_SCANOUT_SLOTS; ++slot) {
        if (f->fds[slot] >= 0) close(f->fds[slot]);
        f->fds[slot] = -1;
    }
    f->offer = NULL;
}

/* The host asks for the entry point once per launch, before the offer and
   init(), so every launch starts from the same fixture state. */
CHIRKY_SCANOUT_EXPORT const struct chirky_game_api *chirky_game_entry(void)
{
    static const struct chirky_game_api api = {CHIRKY_ABI_VERSION, init, shutdown, update, render};
    scanout_fixture = (struct scanout_fixture){.request = CHIRKY_SCANOUT_NONE};
    return &api;
}
