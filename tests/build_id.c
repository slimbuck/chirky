/* The console reads which build is installed from build.json. */
#include "build_id.h"
#include <assert.h>
#include <stdio.h>
static bool read(const char *json,char *out,size_t capacity)
{
    return build_id_read(json,strlen(json),out,capacity);
}
int main(void)
{
    char id[32];
    assert(read("{\n  \"version\": 2,\n  \"target\": \"pi\",\n  \"id\": \"464c614+a3f2\",\n  \"files\": {}\n}\n",id,sizeof(id)));
    assert(!strcmp(id,"464c614+a3f2"));
    assert(read("{\"id\":\"464c614\"}",id,sizeof(id)) && !strcmp(id,"464c614"));
    /* Only the build's own id: not a game or a file that is called "id". */
    assert(read("{\"games\":{\"id\":{\"source\":\"00\"}},\"note\":\"id\",\"id\":\"abc1234\"}",id,sizeof(id)) && !strcmp(id,"abc1234"));
    assert(read("{\"text\":\"a \\\" quote, then \\\"id\\\": \\\"0000000\\\"\",\"id\":\"abc1234\"}",id,sizeof(id)) && !strcmp(id,"abc1234"));
    assert(!read("{\"games\":{\"id\":\"abc1234\"}}",id,sizeof(id)) && !id[0]);
    /* Nothing a build tool would not write reaches the screen or status.json. */
    assert(!read("{\"id\":\"not hex\"}",id,sizeof(id)) && !id[0]);
    assert(!read("{\"id\":\"\"}",id,sizeof(id)));
    assert(!read("{\"id\":7}",id,sizeof(id)));
    assert(!read("{\"id\":\"464c614+a3f2\"}",id,8) && !id[0]);
    /* A file cut short, as when a host reads only its start. */
    assert(read("{\"version\":2,\"id\":\"464c614\",\"files\":{\"a",id,sizeof(id)) && !strcmp(id,"464c614"));
    assert(!read("{\"version\":2,\"id\":\"464c6",id,sizeof(id)) && !id[0]);
    assert(!read("",id,sizeof(id)));
    assert(!build_id_read("{\"id\":\"464c614\"}",5,id,sizeof(id)));
    puts("build id: ok");
    return 0;
}
