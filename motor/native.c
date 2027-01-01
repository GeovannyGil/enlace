// Narrow OS boundary. The Blood loop owns all session and routing decisions.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <qos2.h>
#include <timeapi.h>
static int link_timer;
#else
#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/uio.h>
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
#include "desktop.h"
static int keys[256], buttons[4], key_repeat;
static Input queue[256];
static uint64_t enqueued_at[256],input_queue_peak;
static uint32_t hook_ms;
static int priority_raised;
static unsigned head,tail;
static uint8_t secret[hydro_secretbox_KEYBYTES];
static const char *context;
enum { HEADER=72, MAX_PACKET=HEADER+16*16, EXTRA=hydro_secretbox_HEADERBYTES };
#ifdef _WIN32
static SOCKET fd;
static WSAEVENT readable;

// qWAVE is optional. Request a non-adaptive WMM multimedia flow only for
// the connected input socket. Never change system policy or reserve bandwidth.
static HMODULE qwave;
static HANDLE qos;
static BOOL (WINAPI *qos_close)(HANDLE);
static void prefer_interactive_traffic(void) {
    qwave=LoadLibraryExW(L"qwave.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!qwave) return;
    BOOL (WINAPI *create)(PQOS_VERSION,PHANDLE)=(void*)GetProcAddress(qwave,"QOSCreateHandle");
    BOOL (WINAPI *add)(HANDLE,SOCKET,PSOCKADDR,QOS_TRAFFIC_TYPE,DWORD,PQOS_FLOWID)=
        (void*)GetProcAddress(qwave,"QOSAddSocketToFlow");
    qos_close=(void*)GetProcAddress(qwave,"QOSCloseHandle");
    QOS_VERSION version={1,0};
    QOS_FLOWID flow=0;
    HANDLE handle=NULL;
    if(!create || !add || !qos_close || !create(&version,&handle)) return;
    if(add(handle,fd,NULL,QOSTrafficTypeAudioVideo,QOS_NON_ADAPTIVE_FLOW,&flow))
        qos=handle;
    else
        qos_close(handle);
}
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
    uint64_t timestamps,queue_peak,ingress_extra,loop_peak,late_ingress,elapsed_us,over_25,over_50,requests;
    uint64_t updates,flow_us,longest,freezes,stale,source_gaps;
    uint64_t before_socket,after_socket,mixed,unclassified,pre_us,post_us,smoothed,settled;
    uint64_t key_downs,key_stamps,key_late,key_extra,key_queue,key_post;
} Timing;
int32_t el_smoothing(void) {
    const char *value=getenv("ENLACE_SMOOTH");
    return value && !strcmp(value,"1");
}
typedef struct {
    uint64_t pressed,acked,over25,over50,total,peak,loop_peak,stalls,send_peak;
} SenderTiming;
void el_tx_report(const SenderTiming *t) {
    printf("ENLACE TX | key_downs=%" PRIu64 " acked=%" PRIu64
           " ack_25ms=%" PRIu64 " ack_50ms=%" PRIu64 " ack_mean_us=%" PRIu64
           " ack_max_us=%" PRIu64 " loop_max_us=%" PRIu64 " loop_25ms=%" PRIu64
           " send_max_us=%" PRIu64 " hook_max_ms=%" PRIu32
           " input_queue_max_us=%" PRIu64 " priority_raised=%d\n",
           t->pressed,t->acked,t->over25,t->over50,t->acked?t->total/t->acked:0,
           t->peak,t->loop_peak,t->stalls,t->send_peak,hook_ms,input_queue_peak,priority_raised);
}
void el_report(const Timing *t) {
    if(t->key_downs) {
        printf("ENLACE KEYS | key_downs=%" PRIu64 " timed=%" PRIu64
               " extra_25ms=%" PRIu64 " extra_max_us=%" PRIu64
               " queue_max_us=%" PRIu64 " post_max_us=%" PRIu64 "\n",
               t->key_downs,t->key_stamps,t->key_late,t->key_extra,t->key_queue,t->key_post);
    }
    printf("ENLACE RX | samples=%" PRIu64 " timed=%" PRIu64
           " seq_gaps=%" PRIu64 " delays_12ms=%" PRIu64
           " extra_max_us=%" PRIu64 " batch_max=%" PRIu64
           " inject_max_us=%" PRIu64 " timestamps=%" PRIu64
           " queue_max_us=%" PRIu64 " ingress_extra_us=%" PRIu64
           " loop_max_us=%" PRIu64 " ingress_12ms=%" PRIu64
           " duration_ms=%" PRIu64 " ingress_25ms=%" PRIu64
           " ingress_50ms=%" PRIu64 " pace_requests=%" PRIu64
           " smoothed=%" PRIu64 " settled=%" PRIu64 "\n",
           t->samples,t->numbered,t->gaps,t->delayed,t->excess,t->burst,t->inject_us,
           t->timestamps,t->queue_peak,t->ingress_extra,t->loop_peak,t->late_ingress,
           t->elapsed_us/1000,t->over_25,t->over_50,t->requests,t->smoothed,t->settled);
}
static void print_flow(const char *mode,const Timing *t) {
    printf("ENLACE FLOW | mode=%s duration_ms=%" PRIu64 " updates=%" PRIu64
           " gaps_50ms=%" PRIu64 " worst_us=%" PRIu64 " stale_ms=%" PRIu64
           " source_50ms=%" PRIu64 " ingress_50ms=%" PRIu64
           " stamps=%" PRIu64 " pace_requests=%" PRIu64
           " before_socket=%" PRIu64 " after_socket=%" PRIu64
           " mixed=%" PRIu64 " unknown=%" PRIu64
           " before_ms=%" PRIu64 " after_ms=%" PRIu64 "\n",
           mode,t->flow_us/1000,t->updates,t->freezes,t->longest,t->stale/1000,
           t->source_gaps,t->over_50,t->timestamps,t->requests,
           t->before_socket,t->after_socket,t->mixed,t->unclassified,
           t->pre_us/1000,t->post_us/1000);
}
void el_latency_report(uint64_t n,uint64_t median,uint64_t p95,uint64_t p99,
                       uint64_t peak,uint64_t over,uint64_t pending) {
    printf("ENLACE RTT | samples=%" PRIu64 " p50_us=%" PRIu64 " p95_us=%" PRIu64
           " p99_us=%" PRIu64 " max_us=%" PRIu64 " rtt_50ms=%" PRIu64
           " pending=%d\n",n,median,p95,p99,peak,over,pending!=0);
}
void el_link_report(const Timing *fixed,const Timing *controlled) {
    print_flow("fixed",fixed);
    print_flow("adaptive",controlled);
}
static void stop_link_timer(void) {
#ifdef _WIN32
    if(link_timer) { timeEndPeriod(1); link_timer=0; }
#endif
}
#define ENLACE_VERSION "0.8.1"
static struct {
    int waiting, last_error;
    unsigned sent, received, authenticated, errors;
} startup;
static int socket_error(void) {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}
static void record_socket_error(void) {
    int error=socket_error();
#ifdef _WIN32
    if(error==WSAEWOULDBLOCK || error==WSAEINTR) return;
#else
    if(error==EAGAIN || error==EWOULDBLOCK || error==EINTR) return;
#endif
    startup.errors++;
    startup.last_error=error;
}
static void report_wait(void) {
    printf("ENLACE WAIT | sent=%u received=%u authenticated=%u errors=%u last_error=%d\n",
           startup.sent,startup.received,startup.authenticated,startup.errors,startup.last_error);
    if(startup.authenticated)
        puts("Handshake incomplete. Check that both peers are running the same version.");
    else if(startup.received)
        puts("Packets arrived but none authenticated. Check that both folders use the same enlace.key.");
    else
        puts("No packets from the configured peer. Compare local and peer addresses on both computers, then check network and firewall permissions.");
    puts("Still waiting. Press Ctrl+C locally to stop.");
    startup.sent=startup.received=startup.authenticated=startup.errors=0;
    startup.last_error=0;
}
void el_status(int32_t code) {
    switch (code) {
    case 1: startup.waiting=0; puts("Enlace " ENLACE_VERSION " connected. Cross the inner edge. Press F12 on the sender to return."); break;
    case 2: puts("No response for 500 ms. Returning to local control. Restart both peers."); break;
    case 3: report_wait(); break;
    case 5:
#ifdef _WIN32
        link_timer=(timeBeginPeriod(1)==TIMERR_NOERROR);
#endif
        puts("Comparing fixed and adaptive motion for 24 seconds. Cross the edge to cancel.");
        break;
    case 6: stop_link_timer(); puts("Network check finished. See ENLACE FLOW on the Mac."); break;
    case 7: stop_link_timer(); puts("Network check canceled."); break;
    case 4: puts("Echo active without input capture. Press Ctrl+C to stop."); break;
    }
}
static void finish(int sig) { (void)sig; done=1; }
static void enqueue(int kind,int a,int b) {
    if (tail-head>=256) { done=1; return; }
    if(kind==4) enqueued_at[tail%256]=el_now();
    queue[tail++%256]=(Input){kind,a,b};
}
static void system_inject(int kind,int a,int b);
static void system_capture(int enable,int y);
static void system_stop(void);
static void system_wait(int us);
static int system_init(int role);
void el_capture(int32_t enable,int32_t y) {
    if(enable) { input_queue_peak=0; hook_ms=0; priority_raised=0; }
    captured=enable;
    system_capture(enable,y);
    puts(enable?"Remote control active. Press F12 to return.":"Local control.");
}
void el_inject(int32_t kind,int32_t a,int32_t b) {
    if(kind==4 && a>=0 && a<256) {
        key_repeat=b && keys[a];
        keys[a]=b;
    }
    if(kind==5 && a>=1 && a<=3) buttons[a]=b;
    system_inject(kind,a,b);
}
void el_release(void) {
    for(int k=0;k<256;k++) if(keys[k]) { keys[k]=0; system_inject(4,k,0); }
    for(int k=1;k<=3;k++) if(buttons[k]) { buttons[k]=0; system_inject(5,k,0); }
}
void el_stop(void) {
    stop_link_timer();
    if(live) {
        if(captured) el_capture(0,height/2);
        el_release();
        system_stop();
    }
#ifdef _WIN32
    if(qos) qos_close(qos);
    if(qwave) FreeLibrary(qwave);
    closesocket(fd); WSACloseEvent(readable); WSACleanup();
#else
    close(fd);
#endif
    hydro_memzero(secret,sizeof secret);
}

uint64_t el_open(int32_t role,const uint8_t *ip,size_t len) {
    setvbuf(stdout,NULL,_IONBF,0);
    if(hydro_init()!=0) { fputs("Initialization failed.\n",stderr); return 0; }
    if(!role) {
        hydro_secretbox_keygen(secret);
#ifndef _WIN32
        umask(0077);
#endif
        FILE *out=fopen("enlace.key","wbx");
        if(!out) { fputs("Could not create enlace.key. Existing keys are never overwritten.\n",stderr); return 0; }
        if(fwrite(secret,1,sizeof secret,out)!=sizeof secret || fclose(out)!=0) {
            fputs("Failed to write enlace.key.\n",stderr); return 0;
        }
        hydro_memzero(secret,sizeof secret);
        puts("Created enlace.key. Transfer it privately to the other computer.");
        return 0;
    }
    char host[16]={0};
    if(!len||len>=sizeof host) { fputs("An IPv4 address is required.\n",stderr); return 0; }
    memcpy(host,ip,len);
    FILE *in=fopen("enlace.key","rb");
    if(!in || fread(secret,1,sizeof secret,in)!=sizeof secret || fgetc(in)!=EOF) {
        fputs("Missing or invalid enlace.key in the working directory.\n",stderr); return 0;
    }
    fclose(in);
    if(role<=2 && !system_init(role)) { fputs("Check the platform mode and the display layout.\n",stderr); return 0; }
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
    if(inet_pton(AF_INET,host,&peer.sin_addr)!=1) {
        fputs("Invalid peer IPv4 address.\n",stderr); return 0;
    }
    fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(bind(fd,(struct sockaddr*)&me,sizeof me)!=0) {
        fprintf(stderr,"Cannot bind UDP port %u (error %d). Is Enlace already running?\n",
                (unsigned)ntohs(me.sin_port),socket_error());
        return 0;
    }
    if(connect(fd,(struct sockaddr*)&peer,sizeof peer)!=0) {
        fprintf(stderr,"Cannot open UDP to %s (error %d). Check the network route.\n",host,socket_error());
        return 0;
    }
    if(role<=2) {
        char local[16]="unknown";
#ifdef _WIN32
        int size=sizeof me;
#else
        socklen_t size=sizeof me;
#endif
        if(getsockname(fd,(struct sockaddr*)&me,&size)==0)
            inet_ntop(AF_INET,&me.sin_addr,local,sizeof local);
        printf("ENLACE START | version=" ENLACE_VERSION " local=%s:%u peer=%s:%u\n",
               local,(unsigned)ntohs(me.sin_port),host,(unsigned)ntohs(peer.sin_port));
        startup.waiting=1;
    }
#ifdef _WIN32
    if(role==1) {
        prefer_interactive_traffic();
        puts(qos ? "Windows UDP priority request accepted." : "Windows UDP priority unavailable. Using best effort.");
    }
    readable=WSACreateEvent();
    if(WSAEventSelect(fd,readable,FD_READ)!=0) return 0;
#else
    if(fcntl(fd,F_SETFL,O_NONBLOCK)!=0) return 0;
#endif
    if(role<=2) {
        // Best effort. Socket buffer limits and timestamp support vary.
        int bytes=256*1024;
        (void)setsockopt(fd,SOL_SOCKET,SO_RCVBUF,(const char*)&bytes,sizeof bytes);
#if !defined(_WIN32) && defined(SO_TIMESTAMP) && defined(SCM_TIMESTAMP)
        int enable=1;
        (void)setsockopt(fd,SOL_SOCKET,SO_TIMESTAMP,&enable,sizeof enable);
#endif
#ifdef __APPLE__
        int service=NET_SERVICE_TYPE_RD;
        (void)setsockopt(fd,SOL_SOCKET,SO_NET_SERVICE_TYPE,&service,sizeof service);
#endif
    }
    if(role<=2) puts("Waiting for peer... Press Ctrl+C locally to stop.");
    uint64_t id;
    hydro_random_buf(&id,sizeof id);
    return id?id:1;
}

static void send_packet(const uint8_t *box,size_t len) {
    int n=(int)send(fd,(const char*)box,(int)(len+EXTRA),0);
    if(startup.waiting) {
        if(n<0) record_socket_error();
        else startup.sent++;
    }
}
void el_send(const void *data) {
    uint8_t box[MAX_PACKET+EXTRA];
    uint64_t count;
    memcpy(&count,(const uint8_t*)data+40,8);
    if(count>16) return;
    size_t len=HEADER+16*count;
    if(hydro_secretbox_encrypt(box,data,len,0,context,secret)==0)
        send_packet(box,len);
}
static int32_t queue_age=-1;
static uint64_t queue_sampled;
int32_t el_socket_delay(uint64_t now) {
    // Pair the wall clock socket timestamp with the monotonic read clock.
    // Include validation and scheduling between recvmsg and Blood dispatch.
    if(queue_age<0 || now<queue_sampled || now-queue_sampled>=1000000) return -1;
    uint64_t total=(uint64_t)queue_age+now-queue_sampled;
    return total<1000000?(int32_t)total:-1;
}
static int receive_packet(uint8_t *box,size_t capacity) {
    queue_age=-1;
#if !defined(_WIN32) && defined(SO_TIMESTAMP) && defined(SCM_TIMESTAMP)
    struct iovec io={box,capacity};
    union { struct cmsghdr align; char bytes[CMSG_SPACE(sizeof(struct timeval))]; } control;
    struct msghdr message={0};
    message.msg_iov=&io;
    message.msg_iovlen=1;
    message.msg_control=control.bytes;
    message.msg_controllen=sizeof control.bytes;
    int n=(int)recvmsg(fd,&message,0);
    if(n<0) return -1;
    if(message.msg_flags & MSG_TRUNC) return (int)capacity;
    for(struct cmsghdr *c=CMSG_FIRSTHDR(&message);c;c=CMSG_NXTHDR(&message,c)) {
        if(c->cmsg_level!=SOL_SOCKET || c->cmsg_type!=SCM_TIMESTAMP ||
           c->cmsg_len<CMSG_LEN(sizeof(struct timeval))) continue;
        struct timeval arrival,now;
        memcpy(&arrival,CMSG_DATA(c),sizeof arrival);
        uint64_t start=el_now();
        if(gettimeofday(&now,NULL)!=0) break;
        queue_sampled=el_now();
        if(queue_sampled-start>1000) break;
        int64_t us=(now.tv_sec-arrival.tv_sec)*1000000LL+now.tv_usec-arrival.tv_usec;
        if(us>=0 && us<1000000) queue_age=(int32_t)us;
        break;
    }
    return n;
#else
    return (int)recv(fd,(char*)box,(int)capacity,0);
#endif
}
int32_t el_recv(void *data) {
    uint8_t box[MAX_PACKET+EXTRA+1],plain[MAX_PACKET];
    int n=receive_packet(box,sizeof box);
    if(startup.waiting) {
        if(n<0) record_socket_error();
        else startup.received++;
    }
    if(n<HEADER+EXTRA || n>MAX_PACKET+EXTRA) return 0;
    if(hydro_secretbox_decrypt(plain,box,n,0,context,secret)!=0) return 0;
    if(startup.waiting) startup.authenticated++;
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
    *event=queue[head%256];
    if(event->kind==4) {
        uint64_t delay=el_now()-enqueued_at[head%256];
        if(delay>input_queue_peak) input_queue_peak=delay;
        enqueued_at[head%256]=0;
    }
    head++;
    return 1;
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
