/* A file that is still on its way (asset_platform_awaited: a browser fetching
   a game's large file after the game has started) leaves its asset LOADING,
   and the asset loads when its state is read after the file has arrived.
   The platform here is the browser's kind: no worker, loads run in the caller. */
#include "../src/asset_platform.h"
#include "../src/asset_store.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct asset_platform { bool active; };
static const char *awaited_path;
static unsigned asked;

struct asset_platform *asset_platform_create(void) { return calloc(1, sizeof(struct asset_platform)); }
bool asset_platform_start(struct asset_platform *platform, void *(*worker)(void *), void *context)
{ (void)worker; (void)context; return platform != NULL; }
bool asset_platform_async(const struct asset_platform *platform) { (void)platform; return false; }
bool asset_platform_awaited(const struct asset_platform *platform, const char *path)
{ (void)platform; asked++; return awaited_path && !strcmp(path, awaited_path); }
void asset_platform_lock(struct asset_platform *platform) { (void)platform; }
void asset_platform_unlock(struct asset_platform *platform) { (void)platform; }
void asset_platform_signal(struct asset_platform *platform) { (void)platform; }
void asset_platform_wait(struct asset_platform *platform) { (void)platform; }
void asset_platform_join(struct asset_platform *platform) { (void)platform; }
void asset_platform_destroy(struct asset_platform *platform) { free(platform); }

int main(void)
{
    char late[] = "/tmp/chirky-awaited-XXXXXX", small[] = "/tmp/chirky-awaited-XXXXXX";
    int descriptor = mkstemp(small);
    assert(descriptor >= 0 && write(descriptor, "now", 3) == 3 && !close(descriptor));
    descriptor = mkstemp(late);
    assert(descriptor >= 0 && !close(descriptor) && !unlink(late));

    struct asset_store *store = asset_store_create();
    assert(store);
    awaited_path = late;
    /* The file is not there yet: loading, not failed, and nothing to read. */
    chirky_asset big = asset_store_request(store, late, CHIRKY_ASSET_BLOB);
    assert(big && asset_store_state(store, big) == CHIRKY_ASSET_LOADING);
    assert(!asset_store_view(store, big).data);
    /* Other assets load meanwhile. */
    chirky_asset other = asset_store_request(store, small, CHIRKY_ASSET_BLOB);
    assert(other && asset_store_state(store, other) == CHIRKY_ASSET_READY);
    assert(asset_store_view(store, other).size == 3 && asset_store_state(store, big) == CHIRKY_ASSET_LOADING);
    /* It arrives: the next read of its state loads it. */
    FILE *file = fopen(late, "wb");
    assert(file && fwrite("arrived", 1, 7, file) == 7 && !fclose(file));
    assert(asset_store_state(store, big) == CHIRKY_ASSET_LOADING);
    awaited_path = NULL;
    assert(asset_store_state(store, big) == CHIRKY_ASSET_READY);
    struct chirky_asset_view view = asset_store_view(store, big);
    assert(view.size == 7 && !memcmp(view.data, "arrived", 7));
    /* Once loaded, the platform is not asked about it again. */
    unsigned before = asked;
    assert(asset_store_state(store, big) == CHIRKY_ASSET_READY && asked == before);
    asset_store_release(store, big);
    asset_store_release(store, other);

    /* A file that was awaited and never came fails like any missing file. */
    assert(!unlink(late));
    awaited_path = late;
    chirky_asset never = asset_store_request(store, late, CHIRKY_ASSET_BLOB);
    assert(never && asset_store_state(store, never) == CHIRKY_ASSET_LOADING);
    awaited_path = NULL;
    assert(asset_store_state(store, never) == CHIRKY_ASSET_FAILED);
    asset_store_release(store, never);
    asset_store_destroy(store);
    unlink(small);
    puts("Asset store: an awaited file stays loading, then loads or fails when it is no longer awaited.");
    return 0;
}
