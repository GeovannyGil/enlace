// Win32 low-level hooks run on the thread that pumps the message queue.
#include <timeapi.h>
static int timer_active,old_priority;
static HHOOK mouse_hook,keyboard_hook;
static POINT anchor;
static int edge_armed;
static LRESULT CALLBACK keyboard_proc(int n,WPARAM msg,LPARAM arg) {
    KBDLLHOOKSTRUCT *k=(KBDLLHOOKSTRUCT*)arg;
    if(n<0 || !captured || (k->flags&LLKHF_INJECTED))
        return CallNextHookEx(NULL,n,msg,arg);
    int down=!(k->flags&LLKHF_UP);
    if(k->vkCode==VK_F12) {
        if(down) enqueue(6,anchor.y,0);
    } else {
        // Hook timestamps and GetTickCount share the millisecond uptime clock.
        // Ignore implausible values and clock quantization at the low end.
        DWORD age=GetTickCount()-k->time;
        if(age<5000 && age>hook_ms) hook_ms=age;
        enqueue(4,(int)k->vkCode,down);
    }
    return 1;
}
static int can_cross(void) {
    const int held[]={VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_SHIFT,VK_CONTROL,VK_MENU,VK_LWIN,VK_RWIN};
    for(unsigned i=0;i<sizeof held/sizeof *held;i++)
        if(GetAsyncKeyState(held[i])&0x8000) return 0;
    return 1;
}
static LRESULT CALLBACK mouse_proc(int n,WPARAM msg,LPARAM arg) {
    MSLLHOOKSTRUCT *m=(MSLLHOOKSTRUCT*)arg;
    if(n<0 || (m->flags&LLMHF_INJECTED)) return CallNextHookEx(NULL,n,msg,arg);
    if(!captured) {
        if(msg==WM_MOUSEMOVE) {
            int y=m->pt.y-desktop_y;
            const Display *d=seam_at(y);
            int x=m->pt.x-desktop_x;
            if(!d || x>d->x+4) edge_armed=1;
            if(d && edge_armed && x<=d->x+1) {
                POINT before;
                int left=desktop_x+d->x;
                if(GetCursorPos(&before) && (before.x>m->pt.x ||
                   (x<=d->x && before.x==left && before.y==m->pt.y)) &&
                   before.y>=desktop_y+d->y && before.y<desktop_y+d->y+d->h && can_cross()) {
                    edge_armed=0; enqueue(1,y,0);
                }
            }
        }
        return CallNextHookEx(NULL,n,msg,arg);
    }
    switch(msg) {
    case WM_MOUSEMOVE: {
        POINT p;
        if(GetCursorPos(&p)) {
            int dx=m->pt.x-p.x,dy=m->pt.y-p.y;
            if((dx||dy) && (m->pt.x!=anchor.x || m->pt.y!=anchor.y)) enqueue(2,dx,dy);
        }
        break;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: enqueue(5,1,msg==WM_LBUTTONDOWN); break;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: enqueue(5,2,msg==WM_RBUTTONDOWN); break;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: enqueue(5,3,msg==WM_MBUTTONDOWN); break;
    case WM_MOUSEWHEEL: enqueue(3,0,(short)HIWORD(m->mouseData)); break;
    case WM_MOUSEHWHEEL: enqueue(3,(short)HIWORD(m->mouseData),0); break;
    default: return CallNextHookEx(NULL,n,msg,arg);
    }
    return 1;
}
static BOOL CALLBACK collect_display(HMONITOR monitor,HDC dc,LPRECT rect,LPARAM data) {
    (void)monitor; (void)dc; (void)data;
    return add_display(rect->left,rect->top,rect->right-rect->left,rect->bottom-rect->top);
}
static int system_init(int role) {
    if(role!=1) return 0;
    if(!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
        SetProcessDPIAware();
    // Keep the capture anchor on a physical monitor, even in an L-shaped layout.
    anchor=(POINT){GetSystemMetrics(SM_CXSCREEN)/2,GetSystemMetrics(SM_CYSCREEN)/2};
    return EnumDisplayMonitors(NULL,NULL,collect_display,0) && finish_desktop(1);
}
int32_t el_start(void) {
    mouse_hook=SetWindowsHookExW(WH_MOUSE_LL,mouse_proc,GetModuleHandleW(NULL),0);
    if(!mouse_hook) { fputs("Could not enable mouse capture.\n",stderr); return 0; }
    live=1; edge_armed=1;
    return 1;
}
static void system_capture(int enable,int y) {
    // No keyboard hook exists on the Windows desktop while routing locally.
    if(enable) {
        keyboard_hook=SetWindowsHookExW(WH_KEYBOARD_LL,keyboard_proc,GetModuleHandleW(NULL),0);
        if(!keyboard_hook) { done=1; return; }
        // A bounded scheduling hint for the input loop while routing remotely.
        old_priority=GetThreadPriority(GetCurrentThread());
        if(old_priority==THREAD_PRIORITY_NORMAL)
            priority_raised=SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_ABOVE_NORMAL)!=0;
        // Match the precision request to the period of active control.
        timer_active=(timeBeginPeriod(1)==TIMERR_NOERROR);
        SetCursorPos(anchor.x,anchor.y);
    } else {
        if(priority_raised) (void)SetThreadPriority(GetCurrentThread(),old_priority);
        if(timer_active) { timeEndPeriod(1); timer_active=0; }
        if(keyboard_hook) UnhookWindowsHookEx(keyboard_hook);
        keyboard_hook=NULL;
        // A fast swipe can reach zero on the very next hardware report.
        // The parking move itself is enough to rearm the edge.
        const Display *d=park_display(&y);
        edge_armed=SetCursorPos(desktop_x+d->x+10,desktop_y+y)!=0;
    }
}
static void system_stop(void) { UnhookWindowsHookEx(mouse_hook); }
static void system_wait(int us) {
    DWORD r=MsgWaitForMultipleObjectsEx(1,&readable,(us+999)/1000,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    if(r==WAIT_OBJECT_0) {
        WSANETWORKEVENTS events;
        WSAEnumNetworkEvents(fd,readable,&events);
    }
    MSG m;
    while(PeekMessageW(&m,NULL,0,0,PM_REMOVE)) {
        if(m.message==WM_QUIT) done=1;
        TranslateMessage(&m); DispatchMessageW(&m);
        if(head!=tail) break;
    }
}
static void system_inject(int kind,int a,int b) {
    INPUT in={0};
    if(kind==2) {
        // Aim at the center of a pixel in the full virtual desktop.
        in.mi.dx=(LONG)(((int64_t)a*65536+32768)/width);
        in.mi.dy=(LONG)(((int64_t)b*65536+32768)/height);
        in.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
    } else if(kind==4) {
        in.type=INPUT_KEYBOARD; in.ki.wVk=(WORD)a;
        if(!b) in.ki.dwFlags|=KEYEVENTF_KEYUP;
        if(a==VK_RCONTROL || a==VK_RMENU || a==VK_LWIN || a==VK_RWIN ||
           (a>=VK_PRIOR && a<=VK_DOWN) || a==VK_DELETE || a==VK_INSERT || a==VK_DIVIDE)
            in.ki.dwFlags|=KEYEVENTF_EXTENDEDKEY;
    } else if(kind==5) {
        const DWORD flags[]={0,MOUSEEVENTF_LEFTDOWN,MOUSEEVENTF_RIGHTDOWN,MOUSEEVENTF_MIDDLEDOWN};
        in.mi.dwFlags=flags[a]<<(b?0:1);
    } else if(kind==3) {
        if(a&&b) { system_inject(3,a,0); a=0; }
        in.mi.dwFlags=a?MOUSEEVENTF_HWHEEL:MOUSEEVENTF_WHEEL;
        in.mi.mouseData=(DWORD)(a?a:b);
    } else return;
    if(!SendInput(1,&in,sizeof in)) {
        fputs("Windows rejected an input event. Returning to local control.\n",stderr); done=1;
    }
}
