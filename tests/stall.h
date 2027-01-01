// Linux test adapter only. Hold or discard outbound encrypted updates during
// a simulated outage. Both event loops and their clocks continue running.
#include <assert.h>
#include <stdlib.h>
static int scenario;
static uint64_t hold_until,hold_start;
static unsigned held;
static uint8_t backlog[256][MAX_PACKET+EXTRA];
static size_t sizes[256];

static void stall_send(const uint8_t *box,size_t len) {
    if(hold_until) {
        uint64_t now=el_now();
        if(now<hold_until) {
            assert(held<256);
            if(scenario==2) {
                sizes[held]=len;
                memcpy(backlog[held],box,len+EXTRA);
            }
            held++;
            return;
        }
        uint64_t requested=hold_until-hold_start;
        hold_until=0;
        if(scenario==2)
            for(unsigned i=0;i<held;i++) send_packet(backlog[i],sizes[i]);
        send_packet(box,len);
        printf("resume %" PRIu64 " %" PRIu64 " %" PRIu64 " %u\n",
               requested,hold_start,now,held);
        held=0;
        return;
    }
    send_packet(box,len);
}
