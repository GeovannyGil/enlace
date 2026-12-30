// Maintainer tool only. Never ship the signing key or use the pairing key.
#include <stdlib.h>
#include <sys/stat.h>
#include "../motor/release.h"
#ifdef ENLACE_RELEASE
#include "../motor/channel.h"
#endif
static int write_new(const char *path,const void *data,size_t n) {
    FILE *f=fopen(path,"wbx");
    if(!f) return 0;
    int ok=fwrite(data,1,n,f)==n;
    return fclose(f)==0 && ok;
}
int main(int argc,char **argv) {
    if(argc<3 || hydro_init()!=0) return 1;
    umask(0077);
    hydro_sign_keypair keys;
    if(argc==3 && !strcmp(argv[1],"init")) {
        hydro_sign_keygen(&keys);
        if(!write_new(argv[2],&keys,sizeof keys)) return 1;
        printf("// Public key of this release channel.\nstatic const uint8_t channel_key[32]={");
        for(int i=0;i<32;i++) printf("%s%u",i?",":"",keys.pk[i]);
        puts("};");
        hydro_memzero(&keys,sizeof keys);
        return 0;
    }
    if(argc!=6 || strcmp(argv[1],"sign")) return 1;
    FILE *f=fopen(argv[2],"rb");
    if(!f || fread(&keys,1,sizeof keys,f)!=sizeof keys || fgetc(f)!=EOF) return 1;
    fclose(f);
#ifdef ENLACE_RELEASE
    if(memcmp(keys.pk,channel_key,sizeof keys.pk)!=0) return 1;
#endif
    Release r={.magic="ENLACE01"};
    char *end;
    r.version=strtoull(argv[3],&end,10);
    if(*end || !r.version || r.version>999999999 || strlen(argv[4])>sizeof r.target) return 1;
    memcpy(r.target,argv[4],strlen(argv[4]));
    if(!digest_file(argv[5],r.digest)) return 1;
    int rc=hydro_sign_create(r.signature,&r,64,SIGN_CONTEXT,keys.sk);
    hydro_memzero(&keys,sizeof keys);
    return rc!=0 || fwrite(&r,1,sizeof r,stdout)!=sizeof r;
}
