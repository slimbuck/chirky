#ifndef CHIRKY_SAVE_STORE_H
#define CHIRKY_SAVE_STORE_H
#include <stdbool.h>
#include <stddef.h>
size_t save_store_read(void *unused,const char *game,const char *key,void *data,size_t capacity);
bool save_store_write(void *unused,const char *game,const char *key,const void *data,size_t size);
/* For the developer's link, not for games. list writes "name size\n" for each
   of a game's records and returns the length written. */
size_t save_store_list(void *unused,const char *game,char *out,size_t capacity);
bool save_store_clear(void *unused,const char *game,const char *key);
#endif
