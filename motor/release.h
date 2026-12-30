// Stable format for the signed release descriptor. The supported machines
// are all little-endian. Sign the platform and version along with the hash.
#ifndef ENLACE_RELEASE_H
#define ENLACE_RELEASE_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "vendor/hydrogen.h"
typedef struct {
    char magic[8];
    uint64_t version; // major * 1000000 + minor * 1000 + patch
    char target[16];
    uint8_t digest[hydro_hash_BYTES];
    uint8_t signature[hydro_sign_BYTES];
} Release;
_Static_assert(sizeof(Release)==128,"release format");
#define MAX_BINARY (16*1024*1024)
#define SIGN_CONTEXT "ELREL001"
static int digest_file(const char *path,uint8_t out[hydro_hash_BYTES]) {
    FILE *f=fopen(path,"rb");
    if(!f) return 0;
    hydro_hash_state state;
    int ok=hydro_hash_init(&state,"ELBIN001",NULL)==0;
    uint8_t block[16384];
    size_t n,total=0;
    while(ok && (n=fread(block,1,sizeof block,f))>0) {
        total+=n;
        ok=total<=MAX_BINARY && hydro_hash_update(&state,block,n)==0;
    }
    ok=ok && total>0 && !ferror(f) && hydro_hash_final(&state,out,hydro_hash_BYTES)==0;
    fclose(f);
    return ok;
}
#endif
