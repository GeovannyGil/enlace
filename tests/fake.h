// Linked only by integration.py in a temporary copy of the package.
// Records synthetic output, never reads or injects physical keystrokes.
static int role_id, step;
static uint64_t start_us;
static int system_init(int role) {
    role_id=role;
    if(role==2) { width=1440; height=900; }
    return 1;
}
int32_t el_start(void) { live=1; start_us=el_now(); return 1; }
static void system_capture(int on,int y) { printf("capture %d %d\n",on,y); }
static void system_inject(int kind,int a,int b) {
    if(kind==4 && b && key_repeat) printf("repeat %d\n",a);
    printf("inject %d %d %d\n",kind,a,b);
}
static void system_stop(void) {}
static void system_wait(int us) {
    static const Input win[]={
        // A fast reversal at the seam must not immediately release capture.
        {1,540,0},{2,12,0},{2,-23,20},{4,162,1},{4,67,1},{4,67,0},{4,162,0},
        {4,164,1},{4,32,1},{4,32,0},{4,164,0},
        {4,164,1},{4,9,1},{4,9,0},{4,160,1},{4,9,1},{4,9,0},{4,160,0},{4,164,0},
        {4,91,1},{4,91,0},{4,91,1},{4,32,1},{4,32,0},{4,91,0},
        {4,160,1},{4,164,1},{4,77,1},{4,77,0},{4,164,0},{4,160,0},
        {4,164,1},{4,8,1},{4,8,1},{4,8,0},{4,164,0},
        {4,162,1},{4,160,1},{4,39,1},{4,39,0},{4,160,0},{4,162,0},
        {4,161,1},{4,36,1},{4,36,0},{4,161,0},
        {5,1,1},{2,-25,10},{5,1,0},{3,0,120},{2,100,0}
    };
    static const Input mac[]={
        {1,450,0},{2,40,4},{3,-12,42},{4,58,1},{4,49,1},{4,49,0},{4,58,0},
        {4,58,1},{4,56,1},{4,123,1},{4,123,0},{4,56,0},{4,58,0},
        {4,55,1},{4,56,1},{4,46,1},{4,46,0},{4,56,0},{4,55,0},{4,55,1}
    };
    struct pollfd p={fd,POLLIN,0};
    poll(&p,1,(us+999)/1000);
    if(!live) return;
    int ms=(int)((el_now()-start_us)/1000);
    if(role_id==1 && step<(int)(sizeof win/sizeof *win) && ms>=80+step*8) {
        Input e=win[step++]; enqueue(e.kind,e.a,e.b);
    }
    if(role_id==1 && step==(int)(sizeof win/sizeof *win) && ms>=580) {
        // F12 must release immediately, even inside the seam guard.
        step++; enqueue(1,540,0); enqueue(6,540,0);
    }
    if(role_id==1 && step==(int)(sizeof win/sizeof *win)+1 && ms>=650) { step++; enqueue(1,540,0); }
    if(role_id==2 && step<(int)(sizeof mac/sizeof *mac) && ms>=740+step*10) {
        Input e=mac[step++]; enqueue(e.kind,e.a,e.b);
    }
    // Simulate a loss of connectivity with Command held.
    if(role_id==2 && ms>1100) done=1;
}
