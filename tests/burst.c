// Deterministic receive-side fixture. No sockets, timers, or platform input.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
    uint64_t origin,echo,serial,ack,first,count;
    int32_t width,height,x,y,sx,sy,events[64];
} Packet;
typedef struct { uint64_t samples,gaps,delayed,excess,burst,inject_us,numbered,timestamps,queue_peak,ingress_extra,loop_peak,late_ingress,elapsed_us,over_25,over_50,requests;
    uint64_t updates,flow_us,longest,freezes,stale,source_gaps;
    uint64_t before_socket,after_socket,mixed,unclassified,pre_us,post_us,smoothed,settled; } Timing;
static uint64_t now=100000, n, waits;
static int jitter,cut;
static uint64_t tick;
uint64_t el_now(void) { return now; }
uint64_t el_open(int role,const void *ip,size_t len) { jitter=getenv("TEST_JITTER")!=NULL; cut=getenv("INTERRUPT")!=NULL; return 42; }
int el_start(void) { return 1; }
void el_stop(void) {}
int el_width(void) { return 1920; }
int el_height(void) { return 1080; }
int el_display(int index,int field) { return 0; }
void el_send(const void *data) {
    const Packet *p=data;
    if(p->count) printf("transition %d %d\n",p->events[0],p->events[1]);
}
void el_capture(int enable,int y) {}
void el_release(void) {}
void el_status(int code) {}
void el_latency_report(uint64_t n,uint64_t median,uint64_t p95,uint64_t p99,
                       uint64_t peak,uint64_t over,uint64_t pending) { puts("unexpected RTT"); }
void el_link_report(const Timing *fast,const Timing *slow) { puts("unexpected test"); }
void el_report(const Timing *t) {
    if(jitter) {
        printf("batch=%llu peak=%llu over25=%llu over50=%llu requests=%llu smoothed=%llu settled=%llu\n",
            (unsigned long long)t->burst,(unsigned long long)t->ingress_extra,
            (unsigned long long)t->over_25,(unsigned long long)t->over_50,(unsigned long long)t->requests,
            (unsigned long long)t->smoothed,(unsigned long long)t->settled);
        return;
    }
    if(t->queue_peak!=23000 || t->ingress_extra!=0 || t->loop_peak!=24000) puts("timing mismatch");
    printf("burst=%llu delayed=%llu excess=%llu\n",
        (unsigned long long)t->burst,(unsigned long long)t->delayed,(unsigned long long)t->excess);
}
void el_inject(int kind,int a,int b) {
    printf("event %d %d %d\n",kind,a,b);
}
void el_tx_report(const void *t) {}
int el_smoothing(void) { return !getenv("DIRECT"); }
int32_t el_socket_delay(uint64_t at) {
    if(jitter) return 0;
    return (n>=2 && n<=25) ? (int32_t)(25-n)*1000 : 0;
}
int el_recv(Packet *p) {
    if(jitter) {
        // Three arrival stalls, each followed by 31 absolute positions.
        if(n>=95 || n>=1+waits*31) return 0;
        n++;
        *p=(Packet){.origin=10,.echo=42,.width=1920,.height=1080,
            .serial=(4294967296ULL+n*4000)*65536+n,.x=100+n,.y=80,.first=2};
        if(n==1) { p->first=1; p->count=1; p->events[0]=1; }
        if(n==95) { p->ack=1; p->count=1; p->events[0]=2; }
        if(cut && n>=33) {
            p->first=2; p->count=2;
            p->events[0]=5; p->events[1]=1; p->events[2]=133; p->events[3]=80;
            p->events[4]=5; p->events[5]=-1; p->events[6]=135; p->events[7]=80;
            if(n==95) { p->count=3; p->events[8]=2; }
        }
        return 1;
    }
    if(n==26 || (n==1 && waits==0) || (n==25 && waits<2)) return 0;
    n++;
    memset(p,0,sizeof *p);
    p->origin=10; p->echo=42; p->width=1920; p->height=1080;
    p->serial=(4294967296ULL+n*1000)*65536+n;
    p->x=100+n; p->y=80;
    if(n==1) {
        p->first=1; p->count=1; p->events[0]=1;
    } else if(n==26) {
        p->first=4; p->count=1; p->events[0]=2;
    } else {
        p->first=2;
        if(n>=8) {
            p->count=1; p->events[0]=5; p->events[1]=1;
            p->events[2]=108; p->events[3]=80;
        }
        if(n>=12) {
            p->count=2; p->events[4]=5; p->events[5]=-1;
            p->events[6]=112; p->events[7]=80;
        }
    }
    return 1;
}
int el_poll(int32_t *e,int us) {
    if(jitter) {
        if(n==95) { e[0]=7; return 1; }
        // Wake twice before the deadline and exactly at 4 and 8 milliseconds.
        if(!cut && waits>0 && tick<4) {
            const int step[]={3999,1,3999,1};
            now+=step[tick++];
            return 0;
        }
        const int gaps[]={131351,34000,69000,12000};
        // Interrupt the first correction at 2 ms, before the next step.
        now+=(cut && waits==1) ? 2000 : gaps[waits]-(tick ? 8000 : 0);
        waits++; tick=0;
        return 0;
    }
    // Hold the receiver for 24 ms, then release 24 datagrams at once.
    waits++; now+=waits==1?24000:1000;
    if(n==26) { e[0]=7; return 1; }
    return 0;
}
