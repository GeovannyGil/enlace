// A signed two-slot updater. Never interpret a remote URL, command or path.
#include "release.h"
#include "channel.h"
#include <stdlib.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#include <direct.h>
#include <io.h>
#define TARGET "enlace.exe"
#define SECOND_SLOT "enlace-b.exe"
#define ROLE "win"
#define RMDIR _rmdir
#else
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#define RMDIR rmdir
#ifdef __APPLE__
#define ROLE "mac"
#ifdef __aarch64__
#define TARGET "enlace-mac"
#define SECOND_SLOT "enlace-mac-b"
#else
#define TARGET "enlace-mac-intel"
#define SECOND_SLOT "enlace-mac-intel-b"
#endif
#else
#define ROLE "probe"
#define TARGET "enlace-linux"
#define SECOND_SLOT "enlace-linux-b"
#endif
#endif

#define RELEASES "https://github.com/GeovannyGil/enlace/releases/"
static const char *const bins[]={"./" TARGET,"./" SECOND_SLOT};
static const char *const sigs[]={"./" TARGET ".sig","./" SECOND_SLOT ".sig"};
static char directory[64],temp_sig[96],temp_bin[96];
static Release remote;

static int descriptor(const char *path,Release *r) {
    FILE *f=fopen(path,"rb");
    if(!f) return 0;
    int ok=fread(r,1,sizeof *r,f)==sizeof *r && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    const char target[16]=TARGET;
    return ok && !memcmp(r->magic,"ENLACE01",8) &&
        !memcmp(r->target,target,sizeof target) && r->version>=3000 &&
        r->version<=999999999 &&
        hydro_sign_verify(r->signature,r,64,SIGN_CONTEXT,channel_key)==0;
}
static int matches(const char *file,const Release *r) {
    uint8_t digest[hydro_hash_BYTES];
    return digest_file(file,digest) && hydro_equal(digest,r->digest,sizeof digest);
}
uint64_t el_installed(int32_t slot) {
    Release r;
    if(slot<0 || slot>1 || !descriptor(sigs[slot],&r) || !matches(bins[slot],&r)) return 0;
    return r.version;
}
int32_t el_update_init(void) {
    return hydro_init()==0;
}
static int fetch(const char *url,const char *out,int metadata) {
    const char *limit=metadata?"128":"16777216";
    const char *seconds=metadata?"5":"25";
#ifdef _WIN32
    char curl[MAX_PATH];
    unsigned n=GetSystemDirectoryA(curl,MAX_PATH);
    if(!n || n>MAX_PATH-12) return 0;
    strcat(curl,"\\curl.exe");
    return _spawnl(_P_WAIT,curl,"curl.exe","-q","-fsSL","--proto","=https",
        "--proto-redir","=https","--connect-timeout","3","--max-time",seconds,
        "--max-filesize",limit,"-o",out,url,(char*)NULL)==0;
#else
    pid_t child=fork();
    if(child==0) {
        execl("/usr/bin/curl","curl","-q","-fsSL","--proto","=https",
            "--proto-redir","=https","--connect-timeout","3","--max-time",seconds,
            "--max-filesize",limit,"-o",out,url,(char*)NULL);
        _exit(127);
    }
    if(child<0) return 0;
    int status;
    while(waitpid(child,&status,0)<0) if(errno!=EINTR) return 0;
    return WIFEXITED(status) && WEXITSTATUS(status)==0;
#endif
}
uint64_t el_latest(void) {
    char name[64];
    snprintf(name,sizeof name,".enlace-update-%08x%08x",
             (unsigned)hydro_random_u32(),(unsigned)hydro_random_u32());
#ifdef _WIN32
    if(_mkdir(name)!=0) return 0;
#else
    if(mkdir(name,0700)!=0) return 0;
#endif
    strcpy(directory,name);
    snprintf(temp_sig,sizeof temp_sig,"%s/version.sig",name);
    snprintf(temp_bin,sizeof temp_bin,"%s/engine.part",name);
    if(!fetch(RELEASES "latest/download/" TARGET ".sig",temp_sig,1) ||
       !descriptor(temp_sig,&remote)) return 0;
    return remote.version;
}
static int replace(const char *src,const char *dst) {
#ifdef _WIN32
    return MoveFileExA(src,dst,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    return rename(src,dst)==0;
#endif
}
int32_t el_install(int32_t slot) {
    if(slot<0 || slot>1 || !remote.version || !directory[0]) return 0;
    unsigned v=(unsigned)remote.version;
    char url[256];
    snprintf(url,sizeof url,RELEASES "download/v%u.%u.%u/" TARGET,
        v/1000000,v/1000%1000,v%1000);
    if(!fetch(url,temp_bin,0) || !matches(temp_bin,&remote)) return 0;
#ifndef _WIN32
    if(chmod(temp_bin,0700)!=0) return 0;
#endif
    // Never touch the active slot. An interrupted pair of renames is
    // invalid until the signature and binary match on a future startup.
    if(!replace(temp_bin,bins[slot]) || !replace(temp_sig,sigs[slot])) return 0;
    return el_installed(slot)==v;
}
void el_clean(void) {
    if(!directory[0]) return;
    remove(temp_bin); remove(temp_sig); RMDIR(directory); directory[0]=0;
}
int32_t el_execute(int32_t slot,const uint8_t *address,size_t len) {
    if(!len || len>15 || !el_installed(slot)) return 0;
    char ip[16]={0};
    memcpy(ip,address,len);
    if(strspn(ip,"0123456789.")!=len) return 0;
    fflush(stdout);
#ifdef _WIN32
    return _spawnl(_P_WAIT,bins[slot],bins[slot],ROLE,ip,(char*)NULL)!=-1;
#else
    execl(bins[slot],bins[slot],ROLE,ip,(char*)NULL);
    return 0;
#endif
}
