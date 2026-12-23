#include "save_store.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(void)
{
    char root[]="/tmp/chirky-saves-XXXXXX";assert(mkdtemp(root));assert(chdir(root)==0);
    char bytes[32]={0};
    assert(!save_store_read(NULL,"game","best",bytes,sizeof(bytes)));
    assert(save_store_write(NULL,"game","best","ABC",3));
    assert(save_store_read(NULL,"game","best",bytes,sizeof(bytes))==3 && !memcmp(bytes,"ABC",3));
    assert(!save_store_read(NULL,"game","best",bytes,2));
    assert(!save_store_read(NULL,"other-game","best",bytes,sizeof(bytes)));
    assert(!save_store_write(NULL,"../bad","best","BAD",3));
    assert(!save_store_write(NULL,"game","../../best","BAD",3));
    assert(!save_store_write(NULL,"game","best",bytes,65537));
    assert(save_store_write(NULL,"game","best","DEF",3));
    assert(save_store_read(NULL,"game","best",bytes,sizeof(bytes))==3 && !memcmp(bytes,"DEF",3));
    /* What the link lists and clears: whole records by name, nothing else. */
    char listed[128];
    assert(!save_store_list(NULL,"other-game",listed,sizeof(listed)) && !save_store_list(NULL,"../bad",listed,sizeof(listed)));
    assert(save_store_write(NULL,"game","second","12345",5));
    FILE *partial=fopen("saves/game/best.tmp","w");assert(partial);fputs("half",partial);fclose(partial);
    size_t length=save_store_list(NULL,"game",listed,sizeof(listed));
    assert(length==strlen(listed) && strstr(listed,"best 3\n") && strstr(listed,"second 5\n") && !strstr(listed,"tmp"));
    assert(length==strlen("best 3\nsecond 5\n"));
    assert(!save_store_clear(NULL,"game","../../best") && !save_store_clear(NULL,"game","absent"));
    assert(save_store_clear(NULL,"game","second") && !save_store_read(NULL,"game","second",bytes,sizeof(bytes)));
    assert(save_store_list(NULL,"game",listed,sizeof(listed))==strlen("best 3\n") && !strcmp(listed,"best 3\n"));
    assert(unlink("saves/game/best.tmp")==0);
    assert(save_store_clear(NULL,"game","best") && !save_store_list(NULL,"game",listed,sizeof(listed)));
    assert(rmdir("saves/game")==0);assert(rmdir("saves")==0);
    assert(chdir("/")==0);assert(rmdir(root)==0);
    puts("Save store: persisted replacement, namespace isolation, bounds, invalid paths, listing and clearing passed.");
}
