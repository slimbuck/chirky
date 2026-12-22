#ifndef CHIRKY_ASSET_PLATFORM_H
#define CHIRKY_ASSET_PLATFORM_H

#include <stdbool.h>

struct asset_platform;

struct asset_platform *asset_platform_create(void);
bool asset_platform_start(struct asset_platform *platform,
                          void *(*worker)(void *),void *context);
bool asset_platform_async(const struct asset_platform *platform);
/* True while the file at `path` is still on its way to this machine's
   storage. The store leaves its load queued, the asset LOADING, and asks
   again when the asset's state is next read. Only a browser has such files:
   it fetches a game's large files after the game has started. */
bool asset_platform_awaited(const struct asset_platform *platform,const char *path);
void asset_platform_lock(struct asset_platform *platform);
void asset_platform_unlock(struct asset_platform *platform);
void asset_platform_signal(struct asset_platform *platform);
void asset_platform_wait(struct asset_platform *platform);
void asset_platform_join(struct asset_platform *platform);
void asset_platform_destroy(struct asset_platform *platform);

#endif
