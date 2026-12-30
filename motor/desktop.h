// All rectangles are half-open. Native origins may be negative. The network
// sees only non-negative offsets within the virtual desktop.
enum { DISPLAY_LIMIT = 6 };
typedef struct { int x,y,w,h,seam; } Display;
static Display screens[DISPLAY_LIMIT];
static int display_count,desktop_x,desktop_y;

static int add_display(int x,int y,int w,int h) {
    if(w<64 || w>65536 || h<64 || h>65536) return 0;
    for(int i=0;i<display_count;i++) {
        Display d=screens[i];
        if(d.x==x && d.y==y && d.w==w && d.h==h) return 1;
    }
    if(display_count==DISPLAY_LIMIT) return 0;
    screens[display_count++]=(Display){x,y,w,h,1};
    return 1;
}
static int finish_desktop(int win) {
    if(!display_count) return 0;
    desktop_x=screens[0].x; desktop_y=screens[0].y;
    for(int i=1;i<display_count;i++) {
        if(screens[i].x<desktop_x) desktop_x=screens[i].x;
        if(screens[i].y<desktop_y) desktop_y=screens[i].y;
    }
    width=height=0;
    for(int i=0;i<display_count;i++) {
        Display *d=&screens[i];
        int64_t x=(int64_t)d->x-desktop_x, y=(int64_t)d->y-desktop_y;
        if(x+d->w>65536 || y+d->h>65536) return 0;
        d->x=(int)x; d->y=(int)y;
        if(d->x+d->w>width) width=d->x+d->w;
        if(d->y+d->h>height) height=d->y+d->h;
        // Stable top-to-bottom order independent of the primary display.
        for(int j=i;j>0 && screens[j-1].y>screens[j].y;j--) {
            Display tmp=screens[j-1]; screens[j-1]=screens[j]; screens[j]=tmp;
        }
    }
    // A neighboring display on the route to the peer owns that entire
    // side. Do not treat an exposed strip at an internal joint as an exit.
    for(int i=0;i<display_count;i++) {
        Display *d=&screens[i];
        for(int j=0;j<display_count;j++) {
            Display other=screens[j];
            if(other.y>=d->y+d->h || other.y+other.h<=d->y) continue;
            if(win ? other.x+other.w<=d->x : other.x>=d->x+d->w) d->seam=0;
        }
    }
    printf("ENLACE DESKTOP | displays=%d width=%d height=%d\n",display_count,width,height);
    return 1;
}
static const Display *seam_at(int y) {
    for(int i=0;i<display_count;i++) {
        const Display *d=&screens[i];
        if(d->seam && d->y<=y && y<d->y+d->h) return d;
    }
    return NULL;
}
static const Display *park_display(int *y) {
    const Display *d=seam_at(*y);
    if(d) return d;
    for(int i=0;i<display_count;i++) if(screens[i].seam) {
        *y=screens[i].y+screens[i].h/2;
        return &screens[i];
    }
    *y=screens[0].y+screens[0].h/2;
    return screens;
}
int32_t el_display(int32_t i,int32_t field) {
    if(i<0 || i>=display_count) return 0;
    Display d=screens[i];
    switch(field) {
        case 0: return d.w;
        case 1: return d.h;
        case 2: return d.x;
        case 3: return d.y;
        default: return d.seam;
    }
}
