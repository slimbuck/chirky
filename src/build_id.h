#ifndef CHIRKY_BUILD_ID_H
#define CHIRKY_BUILD_ID_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
/* Which build is installed: the top-level "id" of its build.json
   ("464c614", or "464c614+a3f2" from a modified tree). tools/build-manifest.cjs
   writes that file and puts the id near its start, so a host may pass only
   the first few kilobytes. False, and an empty string, when there is no such
   id or it is not one a build tool would write. */
static inline bool build_id_read(const char *json,size_t size,char *out,size_t capacity)
{
    size_t i=0;int depth=0;
    if(capacity)out[0]=0;
    while(i<size) {
        char c=json[i];
        if(c!='"') {
            if(c=='{' || c=='[')depth++;
            else if(c=='}' || c==']')depth--;
            i++;continue;
        }
        size_t start=++i;
        while(i<size && json[i]!='"')i+=json[i]=='\\'?2:1;
        if(i>=size)return false;
        bool key=depth==1 && i-start==2 && !memcmp(json+start,"id",2);
        i++;
        if(!key)continue;
        while(i<size && strchr(" \t\r\n",json[i]))i++;
        if(i>=size || json[i]!=':')continue; /* a value that happens to be "id" */
        do i++; while(i<size && strchr(" \t\r\n",json[i]));
        if(i>=size || json[i]!='"')return false;
        start=++i;
        while(i<size && json[i]!='"') {
            if(!strchr("0123456789abcdef+",json[i]))return false;
            i++;
        }
        if(i>=size || i==start || i-start>=capacity)return false;
        memcpy(out,json+start,i-start);out[i-start]=0;
        return true;
    }
    return false;
}
#endif
