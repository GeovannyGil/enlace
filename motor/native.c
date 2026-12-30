// Narrow OS boundary. The Blood loop owns all session and routing decisions.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#endif
#include <time.h>
#include <stdio.h>
#include <signal.h>
#include <stdint.h>
#include <inttypes.h>
#include <string.h>
#include "vendor/hydrogen.h"

typedef struct { int32_t kind,a,b; } Input;
static volatile sig_atomic_t done;
static int live, captured, width=1920, height=1080;
static int keys[256], buttons[4];
static Input queue[256];
static unsigned head,tail;
static uint8_t secret[hydro_secretbox_KEYBYTES];
static const char *context;
enum { HEADER=72, MAX_PACKET=HEADER+16*16, EXTRA=hydro_secretbox_HEADERBYTES };
#ifdef _WIN32
static SOCKET fd;
static WSAEVENT readable;
#else
static int fd;
#endif

uint64_t el_now(void) {
#ifdef _WIN32
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f);
    return (q.QuadPart/f.QuadPart)*1000000+(q.QuadPart%f.QuadPart)*1000000/f.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec*1000000+ts.tv_nsec/1000;
#endif
}
int32_t el_width(void) { return width; }
int32_t el_height(void) { return height; }
// Aggregate timing only. Never log coordinates or key events.
typedef struct {
    uint64_t samples,gaps,delayed,excess,burst,inject_us,numbered;
} Timing;
void el_report(const Timing *t) {
    printf("ENLACE RX | muestras=%" PRIu64 " con_reloj=%" PRIu64
           " saltos_seq=%" PRIu64 " retrasos_12ms=%" PRIu64
           " extra_max_us=%" PRIu64 " lote_max=%" PRIu64
           " inyeccion_max_us=%" PRIu64 "\n",
           t->samples,t->numbered,t->gaps,t->delayed,t->excess,t->burst,t->inject_us);
}
void el_status(int32_t code) {
    switch (code) {
    case 1: puts("Enlace 0.3. Conectado. Cruza el borde interior de la pantalla. F12 para recuperar el control."); break;
    case 2: puts("Sin respuesta por 500 ms. Se devuelve el control local. Reinicia ambos extremos."); break;
    case 3: puts("Sin pareja tras 60 s. Comprueba IP, clave y firewall."); break;
    case 4: puts("Eco activo sin captura. Ctrl+C para terminar."); break;
    }
}
static void finish(int sig) { (void)sig; done=1; }
static void enqueue(int kind,int a,int b) {
    if (tail-head>=256) { done=1; return; }
    queue[tail++%256]=(Input){kind,a,b};
}
static void system_inject(int kind,int a,int b);
static void system_capture(int enable,int y);
static void system_stop(void);
static void system_wait(int us);
static int system_init(int role);
void el_capture(int32_t enable,int32_t y) {
    captured=enable;
    system_capture(enable,y);
    puts(enable?"Control remoto activo. F12 para volver.":"Control local.");
}
void el_inject(int32_t kind,int32_t a,int32_t b) {
    if(kind==4 && a>=0 && a<256) keys[a]=b;
    if(kind==5 && a>=1 && a<=3) buttons[a]=b;
    system_inject(kind,a,b);
}
void el_release(void) {
    for(int k=0;k<256;k++) if(keys[k]) { keys[k]=0; system_inject(4,k,0); }
    for(int k=1;k<=3;k++) if(buttons[k]) { buttons[k]=0; system_inject(5,k,0); }
}
void el_stop(void) {
    if(live) {
        if(captured) el_capture(0,height/2);
        el_release();
        system_stop();
    }
#ifdef _WIN32
    closesocket(fd); WSACloseEvent(readable); WSACleanup();
#else
    close(fd);
#endif
    hydro_memzero(secret,sizeof secret);
}

uint64_t el_open(int32_t role,const uint8_t *ip,size_t len) {
    setvbuf(stdout,NULL,_IONBF,0);
    if(hydro_init()!=0) { fputs("Error de inicializacion.\n",stderr); return 0; }
    if(!role) {
        hydro_secretbox_keygen(secret);
#ifndef _WIN32
        umask(0077);
#endif
        FILE *out=fopen("enlace.key","wbx");
        if(!out) { fputs("No se pudo crear enlace.key. No se sobrescriben claves.\n",stderr); return 0; }
        if(fwrite(secret,1,sizeof secret,out)!=sizeof secret || fclose(out)!=0) {
            fputs("Error escribiendo enlace.key.\n",stderr); return 0;
        }
        hydro_memzero(secret,sizeof secret);
        puts("enlace.key creado. Copia el mismo archivo de forma privada al otro equipo.");
        return 0;
    }
    char host[16]={0};
    if(!len||len>=sizeof host) { fputs("Se requiere IPv4.\n",stderr); return 0; }
    memcpy(host,ip,len);
    FILE *in=fopen("enlace.key","rb");
    if(!in || fread(secret,1,sizeof secret,in)!=sizeof secret || fgetc(in)!=EOF) {
        fputs("Falta enlace.key valido en el directorio actual.\n",stderr); return 0;
    }
    fclose(in);
    if(role<=2 && !system_init(role)) { fputs("Comprueba el modo de sistema y la pantalla principal.\n",stderr); return 0; }
    signal(SIGINT,finish); signal(SIGTERM,finish);
#ifdef _WIN32
    WSADATA w;
    if(WSAStartup(MAKEWORD(2,2),&w)!=0) return 0;
#endif
    // Different contexts prevent a probe from being used for input.
    context=role>2?"ELPROBE1":"ELINPUT1";
    struct sockaddr_in me={0},peer={0};
    me.sin_family=peer.sin_family=AF_INET;
    me.sin_port=htons(40310+role);
    peer.sin_port=htons(40310+(role%2?role+1:role-1));
    fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(inet_pton(AF_INET,host,&peer.sin_addr)!=1 ||
       bind(fd,(struct sockaddr*)&me,sizeof me)!=0 ||
       connect(fd,(struct sockaddr*)&peer,sizeof peer)!=0) {
        fputs("No se pudo abrir UDP. Comprueba la IPv4 y el puerto.\n",stderr); return 0;
    }
#ifdef _WIN32
    readable=WSACreateEvent();
    if(WSAEventSelect(fd,readable,FD_READ)!=0) return 0;
#else
    if(fcntl(fd,F_SETFL,O_NONBLOCK)!=0) return 0;
#endif
    if(role<=2) puts("Esperando a la pareja... Ctrl+C para terminar en local.");
    uint64_t id;
    hydro_random_buf(&id,sizeof id);
    return id?id:1;
}

void el_send(const void *data) {
    uint8_t box[MAX_PACKET+EXTRA];
    uint64_t count;
    memcpy(&count,(const uint8_t*)data+40,8);
    if(count>16) return;
    size_t len=HEADER+16*count;
    if(hydro_secretbox_encrypt(box,data,len,0,context,secret)==0)
        send(fd,(const char*)box,(int)(len+EXTRA),0);
}
int32_t el_recv(void *data) {
    uint8_t box[MAX_PACKET+EXTRA+1],plain[MAX_PACKET];
    int n=(int)recv(fd,(char*)box,sizeof box,0);
    if(n<HEADER+EXTRA || n>MAX_PACKET+EXTRA) return 0;
    if(hydro_secretbox_decrypt(plain,box,n,0,context,secret)!=0) return 0;
    uint64_t count;
    memcpy(&count,plain+40,8);
    if(count>16 || n!=HEADER+EXTRA+16*count) return 0;
    memset(data,0,MAX_PACKET);
    memcpy(data,plain,n-EXTRA);
    return 1;
}
int32_t el_poll(Input *event,int32_t us) {
    if(!done && head==tail) system_wait(us);
    if(done) { *event=(Input){7,0,0}; return 1; }
    if(head==tail) return 0;
    *event=queue[head++%256]; return 1;
}

#ifdef _WIN32
#include "windows.h.inc"
#elif defined(__APPLE__)
#include "mac.h.inc"
#else
// Linux runs the transport diagnostic only.
static int system_init(int role) { return 0; }
int32_t el_start(void) { return 0; }
static void system_wait(int us) {
    struct pollfd p={fd,POLLIN,0}; poll(&p,1,(us+999)/1000);
}
static void system_inject(int kind,int a,int b) {}
static void system_capture(int enable,int y) {}
static void system_stop(void) {}
#endif
