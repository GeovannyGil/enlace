// Public 64-bit Quartz and CoreFoundation ABI. Resolve the frameworks at
// startup so the network diagnostic can also run outside a GUI session.
#include <dlfcn.h>
#include <stdbool.h>
#include <pthread/qos.h>
typedef void *Ref;
typedef struct { double x,y; } Point;
typedef struct { Point origin,size; } Rect;
typedef Ref (*TapCallback)(Ref,uint32_t,Ref,void*);
typedef void (*ReadCallback)(Ref,unsigned long,void*);
static Ref tap,loop_ref,mode,source,watch,watch_source;
static Point cursor;
static int edge_armed, physical_buttons;
static uint64_t clicks_at[4];
static int clicks[4];
static Point last_click[4];
#define QUARTZ(F) \
 F(uint32_t,CGMainDisplayID,(void)) \
 F(int,CGGetActiveDisplayList,(uint32_t,uint32_t*,uint32_t*)) \
 F(Rect,CGDisplayBounds,(uint32_t)) \
 F(Ref,CGEventTapCreate,(uint32_t,uint32_t,uint32_t,uint64_t,TapCallback,void*)) \
 F(void,CGEventTapEnable,(Ref,bool)) \
 F(int64_t,CGEventGetIntegerValueField,(Ref,uint32_t)) \
 F(void,CGEventSetIntegerValueField,(Ref,uint32_t,int64_t)) \
 F(uint64_t,CGEventGetFlags,(Ref)) \
 F(void,CGEventSetFlags,(Ref,uint64_t)) \
 F(Point,CGEventGetLocation,(Ref)) \
 F(void,CGEventPost,(uint32_t,Ref)) \
 F(Ref,CGEventCreateKeyboardEvent,(Ref,uint16_t,bool)) \
 F(Ref,CGEventCreateMouseEvent,(Ref,uint32_t,Point,uint32_t)) \
 F(Ref,CGEventCreateScrollWheelEvent2,(Ref,uint32_t,uint32_t,int32_t,int32_t,int32_t)) \
 F(int,CGWarpMouseCursorPosition,(Point)) \
 F(int,CGAssociateMouseAndMouseCursorPosition,(bool)) \
 F(int,CGDisplayHideCursor,(uint32_t)) \
 F(int,CGDisplayShowCursor,(uint32_t)) \
 F(bool,CGPreflightPostEventAccess,(void))
#define CORE(F) \
 F(Ref,CFRunLoopGetCurrent,(void)) \
 F(Ref,CFMachPortCreateRunLoopSource,(Ref,Ref,long)) \
 F(void,CFRunLoopAddSource,(Ref,Ref,Ref)) \
 F(int32_t,CFRunLoopRunInMode,(Ref,double,unsigned char)) \
 F(Ref,CFFileDescriptorCreate,(Ref,int,unsigned char,ReadCallback,Ref)) \
 F(Ref,CFFileDescriptorCreateRunLoopSource,(Ref,Ref,long)) \
 F(void,CFFileDescriptorEnableCallBacks,(Ref,unsigned long)) \
 F(void,CFFileDescriptorInvalidate,(Ref)) \
 F(void,CFRelease,(Ref))
#define DECLARE(result,name,params) static result (*name)params;
QUARTZ(DECLARE)
CORE(DECLARE)

static int system_init(int role) {
    if(role!=2) return 0;
    Ref lib=dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics",RTLD_NOW);
    if(!lib) return 0;
#define LOAD(result,name,params) if(!(name=dlsym(lib,#name))) { fprintf(stderr,"Missing %s\n",#name); return 0; }
    QUARTZ(LOAD)
    lib=dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation",RTLD_NOW);
    if(!lib) return 0;
    CORE(LOAD)
    Ref *mode_ptr=dlsym(lib,"kCFRunLoopDefaultMode");
    if(!mode_ptr) return 0;
    mode=*mode_ptr;
    uint32_t ids[DISPLAY_LIMIT+1],n=0;
    if(CGGetActiveDisplayList(DISPLAY_LIMIT+1,ids,&n)!=0 || n>DISPLAY_LIMIT) return 0;
    for(uint32_t i=0;i<n;i++) {
        Rect r=CGDisplayBounds(ids[i]);
        if(!add_display((int)r.origin.x,(int)r.origin.y,(int)r.size.x,(int)r.size.y)) return 0;
    }
    return finish_desktop(0);
}
static uint64_t modifier(int k) {
    switch(k) {
        case 54: case 55: return 1ULL<<20;
        case 56: case 60: return 1ULL<<17;
        case 58: case 61: return 1ULL<<19;
        case 59: case 62: return 1ULL<<18;
        case 57: return 1ULL<<16;
        default: return 0;
    }
}
enum { TAG=0x454c4e31, USER_DATA=42, AUTO_REPEAT=8, KEYCODE=9, DX=4, DY=5, POINT_Y=96, POINT_X=97 };
static Ref event_callback(Ref proxy,uint32_t type,Ref e,void *user) {
    (void)proxy;(void)user;
    if(type>=0xfffffffeu) { done=1; return e; }
    if(!e || CGEventGetIntegerValueField(e,USER_DATA)==TAG) return e;
    Point p=CGEventGetLocation(e);
    if(type==1||type==3||type==25) physical_buttons++;
    if((type==2||type==4||type==26) && physical_buttons>0) physical_buttons--;
    if(!captured) {
        if(type==5) {
            int y=(int)(p.y-desktop_y);
            const Display *d=seam_at(y);
            double x=p.x-desktop_x;
            if(!d || x<d->x+d->w-5) edge_armed=1;
            if(d && edge_armed && x>=d->x+d->w-1 &&
               CGEventGetIntegerValueField(e,DX)>0 &&
               !physical_buttons && !(CGEventGetFlags(e)&0x1e0000)) {
                edge_armed=0; enqueue(1,y,0);
            }
        }
        return e;
    }
    switch(type) {
    case 5: case 6: case 7: case 27:
        enqueue(2,(int)CGEventGetIntegerValueField(e,DX),(int)CGEventGetIntegerValueField(e,DY)); break;
    case 1: case 2: enqueue(5,1,type==1); break;
    case 3: case 4: enqueue(5,2,type==3); break;
    case 25: case 26: enqueue(5,3,type==25); break;
    case 22: {
        int x=(int)CGEventGetIntegerValueField(e,POINT_X);
        int y=(int)CGEventGetIntegerValueField(e,POINT_Y);
        if(!x&&!y) {
            x=10*(int)CGEventGetIntegerValueField(e,12);
            y=10*(int)CGEventGetIntegerValueField(e,11);
        }
        enqueue(3,-x*3,y*3); break;
    }
    case 10: case 11: case 12: {
        int k=(int)CGEventGetIntegerValueField(e,KEYCODE);
        if(k==111) { if(type==10) enqueue(6,(int)p.y,0); break; }
        int down=type==12?!!(CGEventGetFlags(e)&modifier(k)):type==10;
        enqueue(4,k,down); break;
    }
    default: return e;
    }
    return NULL;
}
static void notify_read(Ref ref,unsigned long flags,void *info) {
    (void)ref; (void)flags; (void)info;
    // CFFileDescriptor is one-shot. Rearm at the next wait after recv.
}
int32_t el_start(void) {
    if(!CGPreflightPostEventAccess()) {
        fputs("Allow Accessibility for your terminal or Enlace and restart.\n",stderr); return 0;
    }
    uint64_t mask=0;
    const int types[]={1,2,3,4,5,6,7,10,11,12,22,25,26,27};
    for(unsigned i=0;i<sizeof types/sizeof *types;i++) mask|=1ULL<<types[i];
    tap=CGEventTapCreate(1,0,0,mask,event_callback,NULL);
    if(!tap) { fputs("Check Accessibility and Input Monitoring permissions.\n",stderr); return 0; }
    loop_ref=CFRunLoopGetCurrent();
    source=CFMachPortCreateRunLoopSource(NULL,tap,0);
    watch=CFFileDescriptorCreate(NULL,fd,0,notify_read,NULL);
    if(!source || !watch) return 0;
    watch_source=CFFileDescriptorCreateRunLoopSource(NULL,watch,0);
    if(!watch_source) return 0;
    CFRunLoopAddSource(loop_ref,source,mode);
    CFRunLoopAddSource(loop_ref,watch_source,mode);
    // A hint to the OS scheduler. The loop still sleeps on input or UDP.
    (void)pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE,0);
    CGEventTapEnable(tap,true);
    edge_armed=1; live=1;
    return 1;
}
static void system_wait(int us) {
    if(!live) { struct pollfd p={fd,POLLIN,0}; poll(&p,1,(us+999)/1000); return; }
    CFFileDescriptorEnableCallBacks(watch,1);
    CFRunLoopRunInMode(mode,us/1000000.0,1);
}
static void system_capture(int enable,int y) {
    if(enable) {
        CGDisplayHideCursor(CGMainDisplayID());
        CGAssociateMouseAndMouseCursorPosition(false);
    } else {
        const Display *d=park_display(&y);
        int parked=CGWarpMouseCursorPosition((Point){desktop_x+d->x+d->w-11,desktop_y+y})==0;
        CGAssociateMouseAndMouseCursorPosition(true);
        CGDisplayShowCursor(CGMainDisplayID());
        edge_armed=parked;
    }
}
static void system_stop(void) {
    CGEventTapEnable(tap,false);
    CFFileDescriptorInvalidate(watch);
    CFRelease(watch_source); CFRelease(watch); CFRelease(source); CFRelease(tap);
}
static void system_inject(int kind,int a,int b) {
    Ref e=NULL;
    if(kind==2) {
        cursor=(Point){desktop_x+a,desktop_y+b};
        int type=buttons[1]?6:buttons[2]?7:buttons[3]?27:5;
        e=CGEventCreateMouseEvent(NULL,type,cursor,buttons[2]?1:buttons[3]?2:0);
    } else if(kind==4) {
        e=CGEventCreateKeyboardEvent(NULL,(uint16_t)a,b!=0);
        if(e && b && key_repeat) CGEventSetIntegerValueField(e,AUTO_REPEAT,1);
    } else if(kind==5) {
        int type=a==1?1:a==2?3:25;
        e=CGEventCreateMouseEvent(NULL,type+!b,cursor,a-1);
        if(b) {
            uint64_t now=el_now();
            double dx=cursor.x-last_click[a].x,dy=cursor.y-last_click[a].y;
            clicks[a]=(now-clicks_at[a]<400000 && dx*dx+dy*dy<25)?clicks[a]+1:1;
            clicks_at[a]=now; last_click[a]=cursor;
        }
        if(e) CGEventSetIntegerValueField(e,1,clicks[a]);
    } else if(kind==3) {
        e=CGEventCreateScrollWheelEvent2(NULL,0,2,b/3,-a/3,0);
    }
    if(!e) { done=1; return; }
    uint64_t flags=0;
    for(int k=54;k<=62;k++) if(keys[k]) flags|=modifier(k);
    CGEventSetFlags(e,flags);
    CGEventSetIntegerValueField(e,USER_DATA,TAG);
    CGEventPost(0,e);
    CFRelease(e);
}
