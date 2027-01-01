#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <math.h>
#include <sys/ioctl.h>
#include <sys/uio.h>
#include <linux/uinput.h>
#include <linux/input.h>

/* Unified synthetic combat controller: one uinput stream carries aim delta + recoil compensation.
   Owned target/InputLab only. Camera/recoil feedback is a synthetic in-process model, not a real game. */
typedef struct { uint32_t version,frame; float px,py,pz; int32_t health,mana; uint32_t n; struct{uint32_t id;float x,y,z;int32_t hp;} e[4]; } GS;
static int rd(pid_t pid,uintptr_t a,void*b,size_t n){struct iovec l={b,n},r={(void*)a,n};return process_vm_readv(pid,&l,1,&r,1,0)==(ssize_t)n?0:-1;}
static int ev(int fd,uint16_t t,uint16_t c,int32_t v){struct input_event e;memset(&e,0,sizeof(e));e.type=t;e.code=c;e.value=v;return write(fd,&e,sizeof(e))==(ssize_t)sizeof(e)?0:-1;}
static int aset(int fd,uint16_t c,int32_t lo,int32_t hi){struct uinput_abs_setup s;memset(&s,0,sizeof(s));s.code=c;s.absinfo.minimum=lo;s.absinfo.maximum=hi;return ioctl(fd,UI_ABS_SETUP,&s);}
static int ts(int fd,int x,int y){ev(fd,EV_ABS,ABS_MT_SLOT,0);ev(fd,EV_ABS,ABS_MT_TRACKING_ID,79);ev(fd,EV_ABS,ABS_MT_POSITION_X,x);ev(fd,EV_ABS,ABS_MT_POSITION_Y,y);ev(fd,EV_ABS,ABS_X,x);ev(fd,EV_ABS,ABS_Y,y);ev(fd,EV_ABS,ABS_MT_TOUCH_MAJOR,12);ev(fd,EV_ABS,ABS_MT_PRESSURE,64);ev(fd,EV_KEY,BTN_TOUCH,1);ev(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int tm(int fd,int x,int y){ev(fd,EV_ABS,ABS_MT_POSITION_X,x);ev(fd,EV_ABS,ABS_MT_POSITION_Y,y);ev(fd,EV_ABS,ABS_X,x);ev(fd,EV_ABS,ABS_Y,y);ev(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int te(int fd){ev(fd,EV_ABS,ABS_MT_TRACKING_ID,-1);ev(fd,EV_KEY,BTN_TOUCH,0);ev(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int s2r(float sx,float sy){int rx=(int)lrintf(3000.f-sy*3000.f/2120.f),ry=(int)lrintf(sx*2120.f/3000.f);if(rx<0)rx=0;if(rx>3000)rx=3000;if(ry<0)ry=0;if(ry>2120)ry=2120;return rx*4096+ry;}
static void kick(int idx,double*kx,double*ky,double fx){double v=.48+.22*(double)(idx%10)/9.+.035*sin(idx*.63);double h=.14*sin(idx*.71+.3)+.065*cos(idx*.37);*kx=fx*tan(h*M_PI/180.);*ky=-fx*tan(v*M_PI/180.);}
int main(int argc,char**argv){
 setvbuf(stdout,NULL,_IONBF,0);if(argc<4){fprintf(stderr,"usage: %s PID STATE_ADDR FRAMES [recoil_percent] [shots] [select_mode 0=nearest-world 1=crosshair-FOV] [fov_radius] [hysteresis_factor, 0=off or 1..3]\n",argv[0]);return 2;}pid_t pid=atoi(argv[1]);uintptr_t addr=strtoull(argv[2],NULL,16);int frames=atoi(argv[3]);double rp=argc>4?atof(argv[4]):100;int nshots=argc>5?atoi(argv[5]):20;int selmode=argc>6?atoi(argv[6]):0;double fovr=argc>7?atof(argv[7]):850.0;double hyst=argc>8?atof(argv[8]):1.25;if(frames<1||frames>600)frames=160;if(rp<0||rp>100)rp=100;if(nshots<0||nshots>60)nshots=20;if(selmode!=1)selmode=0;if(fovr<32||fovr>4000)fovr=850;if(hyst!=0&&(hyst<1||hyst>3))hyst=1.25;
  const int W=3000,H=2120;const double fx=(W*.5)/tan(45*M_PI/180),cx=1500,cy=1060,alpha=.24,dead=2.5,maxstep=220;double camx=cx,camy=cy,fingx=cx,fingy=cy;double sumerr=0,sumsq=0,maxerr=0;int samples=0,shots=0,switches=0;uint32_t sel=0,cur_lock=0;
 int fd=open("/dev/uinput",O_WRONLY|O_NONBLOCK);if(fd<0){perror("open uinput");return 3;}ioctl(fd,UI_SET_EVBIT,EV_KEY);ioctl(fd,UI_SET_KEYBIT,BTN_TOUCH);ioctl(fd,UI_SET_EVBIT,EV_ABS);ioctl(fd,UI_SET_PROPBIT,INPUT_PROP_DIRECT);const uint16_t cs[]={ABS_X,ABS_Y,ABS_MT_SLOT,ABS_MT_POSITION_X,ABS_MT_POSITION_Y,ABS_MT_TRACKING_ID,ABS_MT_TOUCH_MAJOR,ABS_MT_PRESSURE};for(size_t i=0;i<sizeof(cs)/sizeof(cs[0]);i++)ioctl(fd,UI_SET_ABSBIT,cs[i]);
 struct uinput_setup us;memset(&us,0,sizeof(us));snprintf(us.name,UINPUT_MAX_NAME_SIZE,"Caihong Combat Arbitration Test");us.id.bustype=BUS_USB;us.id.vendor=0x1234;us.id.product=0x567b;us.id.version=1;if(ioctl(fd,UI_DEV_SETUP,&us)<0){perror("uinput setup");close(fd);return 4;}
 // Axis ranges MUST be set before UI_DEV_CREATE, otherwise Android marks the touch device inoperable.
 aset(fd,ABS_X,0,3000);aset(fd,ABS_Y,0,2120);aset(fd,ABS_MT_POSITION_X,0,3000);aset(fd,ABS_MT_POSITION_Y,0,2120);aset(fd,ABS_MT_SLOT,0,9);aset(fd,ABS_MT_TRACKING_ID,0,65535);aset(fd,ABS_MT_TOUCH_MAJOR,0,255);aset(fd,ABS_MT_PRESSURE,0,255);
 if(ioctl(fd,UI_DEV_CREATE)<0){perror("uinput create");close(fd);return 4;}
  usleep(1800000);int raw=s2r((float)fingx,(float)fingy);ts(fd,raw/4096,raw%4096);printf("COMBAT_DOWN recoil_percent=%.0f shots=%d frames=%d select_mode=%d fov_radius=%.0f hysteresis_factor=%.2f finger=(%.1f,%.1f)\n",rp,nshots,frames,selmode,fovr,hyst,fingx,fingy);
 for(int f=0;f<frames;f++){
  GS g;if(rd(pid,addr,&g,sizeof(g))!=0||g.version!=0x43414948u){fprintf(stderr,"read lost frame=%d\n",f);usleep(50000);continue;}
   double best=1e18,bsx=0,bsy=0;uint32_t bid=0;for(uint32_t i=0;i<g.n&&i<4;i++){double dx=g.e[i].x-g.px,dy=(g.e[i].y+1.0)-g.py,dz=g.e[i].z-g.pz;if(dz>=-.01)continue;double depth=-dz,dist=sqrt(dx*dx+dy*dy+dz*dz),sx=cx-(dx/depth)*fx,sy=cy-(dy/depth)*fx;if(sx<0||sx>=W||sy<0||sy>=H)continue;double score=dist;if(selmode==1){double aimdist=hypot(sx-camx,sy-camy);if(aimdist>fovr)continue;score=aimdist+dist*.06;}if(score<best){best=score;bsx=sx;bsy=sy;bid=g.e[i].id;}}
   // FOV mode hysteresis: keep the current target while valid unless another is >25% better.
   if(selmode==1 && hyst>0 && cur_lock && bid && cur_lock!=bid){for(uint32_t i=0;i<g.n&&i<4;i++){if(g.e[i].id!=cur_lock)continue;double dx=g.e[i].x-g.px,dy=(g.e[i].y+1.0)-g.py,dz=g.e[i].z-g.pz;if(dz>=-.01)break;double depth=-dz,dist=sqrt(dx*dx+dy*dy+dz*dz),sx=cx-(dx/depth)*fx,sy=cy-(dy/depth)*fx,aimdist=hypot(sx-camx,sy-camy);if(sx>=0&&sx<W&&sy>=0&&sy<H&&aimdist<=fovr){double lscore=aimdist+dist*.06;if(lscore<=best*hyst){bid=cur_lock;bsx=sx;bsy=sy;}}break;}}
   if(bid&&bid!=cur_lock){if(cur_lock)switches++;cur_lock=bid;}
  double kx=0,ky=0,shot=0;if(f>=6&&shots<nshots&&((f-6)%2)==0){kick(shots,&kx,&ky,fx);shot=1;shots++;sel=bid;}
  if(bid){double ex=bsx-camx,ey=bsy-camy;double err=sqrt(ex*ex+ey*ey);if(f>=6){sumerr+=err;sumsq+=err*err;samples++;if(err>maxerr)maxerr=err;}
   if(fabs(ex)<dead)ex=0;if(fabs(ey)<dead)ey=0;double ax=ex*alpha,ay=ey*alpha,mag=sqrt(ax*ax+ay*ay);if(mag>maxstep){ax*=maxstep/mag;ay*=maxstep/mag;}
   double compx=-rp/100.0*kx,compy=-rp/100.0*ky;double dx=ax+compx,dy=ay+compy;fingx+=dx;fingy+=dy;if(fingx<0)fingx=0;if(fingx>W-1)fingx=W-1;if(fingy<0)fingy=0;if(fingy>H-1)fingy=H-1;
   camx+=ax+compx+kx;camy+=ay+compy+ky;raw=s2r((float)fingx,(float)fingy);tm(fd,raw/4096,raw%4096);
   if(shot||f%10==0)printf("COMBAT_FRAME %03d target=%u shot=%d aim=(%+.1f,%+.1f) raw_kick=(%+.1f,%+.1f) comp=(%+.1f,%+.1f) finger=(%.1f,%.1f) cam=(%.1f,%.1f) track_err=%.1f\n",f,bid,(int)shot,ax,ay,kx,ky,compx,compy,fingx,fingy,camx,camy,err);
  }
  usleep(50000);
 }
 te(fd);usleep(200000);ioctl(fd,UI_DEV_DESTROY);close(fd);printf("COMBAT_UP recoil_percent=%.0f shots_fired=%d frames=%d select_mode=%d fov_radius=%.0f hysteresis_factor=%.2f final_target=%u target_switches=%d mean_track_err=%.2fpx rmse=%.2fpx max_err=%.2fpx final_finger=(%.1f,%.1f) final_cam=(%.1f,%.1f)\n",rp,shots,frames,selmode,fovr,hyst,sel,switches,samples?sumerr/samples:0,samples?sqrt(sumsq/samples):0,maxerr,fingx,fingy,camx,camy);return 0;
}
