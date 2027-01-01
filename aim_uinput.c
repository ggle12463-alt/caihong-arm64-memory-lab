#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/uio.h>
#include <linux/uinput.h>
#include <linux/input.h>

/* Closed-loop synthetic-target aim-to-touch prototype. Runs only against our
   owned mem_target and foreground InputLab. No real game interaction. */
typedef struct {
    uint32_t version, frame; float px,py,pz; int32_t health,mana; uint32_t entity_count;
    struct { uint32_t id; float x,y,z; int32_t hp; } enemies[4];
} GameState;
static int read_remote(pid_t pid,uintptr_t addr,void*b,size_t n){struct iovec l={b,n},r={(void*)addr,n};return process_vm_readv(pid,&l,1,&r,1,0)==(ssize_t)n?0:-1;}
static int emit(int fd,uint16_t type,uint16_t code,int32_t val){struct input_event e;memset(&e,0,sizeof(e));e.type=type;e.code=code;e.value=val;return write(fd,&e,sizeof(e))==(ssize_t)sizeof(e)?0:-1;}
static int abs_setup(int fd,uint16_t code,int32_t min,int32_t max){struct uinput_abs_setup s;memset(&s,0,sizeof(s));s.code=code;s.absinfo.minimum=min;s.absinfo.maximum=max;return ioctl(fd,UI_ABS_SETUP,&s);}
static int touch_start(int fd,int x,int y){emit(fd,EV_ABS,ABS_MT_SLOT,0);emit(fd,EV_ABS,ABS_MT_TRACKING_ID,73);emit(fd,EV_ABS,ABS_MT_POSITION_X,x);emit(fd,EV_ABS,ABS_MT_POSITION_Y,y);emit(fd,EV_ABS,ABS_X,x);emit(fd,EV_ABS,ABS_Y,y);emit(fd,EV_ABS,ABS_MT_TOUCH_MAJOR,12);emit(fd,EV_ABS,ABS_MT_PRESSURE,64);emit(fd,EV_KEY,BTN_TOUCH,1);emit(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int touch_move(int fd,int x,int y){emit(fd,EV_ABS,ABS_MT_POSITION_X,x);emit(fd,EV_ABS,ABS_MT_POSITION_Y,y);emit(fd,EV_ABS,ABS_X,x);emit(fd,EV_ABS,ABS_Y,y);emit(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int touch_end(int fd){emit(fd,EV_ABS,ABS_MT_TRACKING_ID,-1);emit(fd,EV_KEY,BTN_TOUCH,0);emit(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int screen_to_raw(float sx,float sy){float ry=sx*2120.0f/3000.0f;float rx=3000.0f-sy*3000.0f/2120.0f;int ix=(int)lrintf(rx),iy=(int)lrintf(ry);if(ix<0)ix=0;if(ix>3000)ix=3000;if(iy<0)iy=0;if(iy>2120)iy=2120;return ix*4096+iy;}
int main(int argc,char**argv){
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc<4){fprintf(stderr,"usage: %s PID STATE_ADDR FRAMES\n",argv[0]);return 2;}
    pid_t pid=(pid_t)atoi(argv[1]);uintptr_t addr=(uintptr_t)strtoull(argv[2],NULL,0);int frames=atoi(argv[3]);if(frames<1||frames>600)frames=120;
    const int W=3000,H=2120;const float fov=90.0f*3.14159265f/180.0f,fx=(W*0.5f)/tanf(fov*0.5f),cx=W*0.5f,cy=H*0.5f,alpha=0.25f,dead=3.0f;
    float mx=cx,my=cy;
    int fd=open("/dev/uinput",O_WRONLY|O_NONBLOCK);if(fd<0){fprintf(stderr,"open uinput: %s\n",strerror(errno));return 3;}
    ioctl(fd,UI_SET_EVBIT,EV_KEY);ioctl(fd,UI_SET_KEYBIT,BTN_TOUCH);ioctl(fd,UI_SET_EVBIT,EV_ABS);ioctl(fd,UI_SET_PROPBIT,INPUT_PROP_DIRECT);
    const uint16_t codes[]={ABS_X,ABS_Y,ABS_MT_SLOT,ABS_MT_POSITION_X,ABS_MT_POSITION_Y,ABS_MT_TRACKING_ID,ABS_MT_TOUCH_MAJOR,ABS_MT_PRESSURE};for(size_t i=0;i<sizeof(codes)/sizeof(codes[0]);i++)ioctl(fd,UI_SET_ABSBIT,codes[i]);
    struct uinput_setup us;memset(&us,0,sizeof(us));snprintf(us.name,UINPUT_MAX_NAME_SIZE,"Caihong Aim Loop Test");us.id.bustype=BUS_USB;us.id.vendor=0x1234;us.id.product=0x5679;us.id.version=1;
    if(ioctl(fd,UI_DEV_SETUP,&us)<0){perror("UI_DEV_SETUP");close(fd);return 4;}
    abs_setup(fd,ABS_X,0,3000);abs_setup(fd,ABS_Y,0,2120);abs_setup(fd,ABS_MT_POSITION_X,0,3000);abs_setup(fd,ABS_MT_POSITION_Y,0,2120);abs_setup(fd,ABS_MT_SLOT,0,9);abs_setup(fd,ABS_MT_TRACKING_ID,0,65535);abs_setup(fd,ABS_MT_TOUCH_MAJOR,0,255);abs_setup(fd,ABS_MT_PRESSURE,0,255);
    if(ioctl(fd,UI_DEV_CREATE)<0){perror("UI_DEV_CREATE");close(fd);return 5;}
    usleep(1800000);
    int raw=screen_to_raw(mx,my);int rx=raw/4096,ry=raw%4096;touch_start(fd,rx,ry);printf("AIM_TOUCH_DOWN screen=(%.1f,%.1f) raw=(%d,%d)\n",mx,my,rx,ry);
    GameState g;int errors=0,updates=0,target_switches=0,missed=0;uint32_t selected=0;
    float prevsx=0,prevsy=0,vx=0,vy=0;
    for(int f=0;f<frames;f++){
        if(read_remote(pid,addr,&g,sizeof(g))!=0||g.version!=0x43414948u){errors++;usleep(50000);continue;}
        struct { uint32_t id; float dist,sx,sy; } cand[4]; int nc=0;
        for(uint32_t e=0;e<g.entity_count&&e<4;e++){
            float dx=g.enemies[e].x-g.px,dy=(g.enemies[e].y+1.0f)-g.py,dz=g.enemies[e].z-g.pz;if(dz>=-0.01f)continue;float depth=-dz;float dist=sqrtf(dx*dx+dy*dy+dz*dz);float sx=cx-(dx/depth)*fx,sy=cy-(dy/depth)*fx;
            if(sx>=0&&sx<W&&sy>=0&&sy<H){cand[nc].id=g.enemies[e].id;cand[nc].dist=dist;cand[nc].sx=sx;cand[nc].sy=sy;nc++;}
        }
        int pick=-1;float best=1e9f;
        for(int i=0;i<nc;i++){if(cand[i].dist<best){best=cand[i].dist;pick=i;}}
        // Hysteresis: keep current target while valid unless another is >25% closer.
        if(selected && pick>=0){for(int i=0;i<nc;i++){if(cand[i].id==selected && cand[i].dist<=best*1.25f){pick=i;break;}}}
        if(pick>=0){
            uint32_t tid=cand[pick].id;float tsx=cand[pick].sx,tsy=cand[pick].sy,tdist=cand[pick].dist;
            if(tid!=selected){if(selected!=0)target_switches++;vx=0;vy=0;prevsx=tsx;prevsy=tsy;selected=tid;}
            float rvx=(tsx-prevsx),rvy=(tsy-prevsy);
            if(fabsf(rvx)<120&&fabsf(rvy)<120){vx=0.65f*vx+0.35f*rvx;vy=0.65f*vy+0.35f*rvy;}else{vx=0;vy=0;}
            prevsx=tsx;prevsy=tsy;
            float lead=2.2f;float ax=tsx+vx*lead,ay=tsy+vy*lead;
            if(ax<0)ax=0;if(ax>W-1)ax=W-1;if(ay<0)ay=0;if(ay>H-1)ay=H-1;
            float ex=ax-mx,ey=ay-my;if(fabsf(ex)<dead)ex=0;if(fabsf(ey)<dead)ey=0;
            float err=sqrtf(ex*ex+ey*ey);float adapt=0.12f+0.18f*fminf(1.0f,err/520.0f);if(err<8)adapt=0.08f;
            float stepx=ex*adapt,stepy=ey*adapt;float maxstep=190.0f;float mag=sqrtf(stepx*stepx+stepy*stepy);if(mag>maxstep){stepx*=maxstep/mag;stepy*=maxstep/mag;}
            mx+=stepx;my+=stepy;if(mx<0)mx=0;if(mx>W-1)mx=W-1;if(my<0)my=0;if(my>H-1)my=H-1;
            raw=screen_to_raw(mx,my);rx=raw/4096;ry=raw%4096;touch_move(fd,rx,ry);updates++;
            if(f%5==0)printf("AIM_V2_MOVE frame=%d target=%u predicted=(%.1f,%.1f) err=(%.1f,%.1f) alpha=%.3f cmd=(%.1f,%.1f) screen=(%.1f,%.1f) raw=(%d,%d) switches=%d\n",f,tid,ax,ay,ex,ey,adapt,stepx,stepy,mx,my,rx,ry,target_switches);
        } else {missed++;vx=vy=0;if(f%5==0)printf("AIM_V2_HOLD frame=%d onscreen=0 cursor=(%.1f,%.1f)\n",f,mx,my);}
        usleep(50000);
    }
    touch_end(fd);usleep(250000);ioctl(fd,UI_DEV_DESTROY);close(fd);printf("AIM_V2_UP updates=%d read_errors=%d missed=%d switches=%d final_screen=(%.1f,%.1f) last_target=%u\n",updates,errors,missed,target_switches,mx,my,selected);return 0;
}
