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
#include <linux/uinput.h>
#include <linux/input.h>

/* External-input recoil compensation prototype for the owned InputLab window.
   Synthetic taughtable recoil pattern -> inverse virtual-touch drag. No real game access. */
typedef struct { double v_deg,h_deg; } Kick;
static Kick kick_for_shot(int i){Kick k;k.v_deg=.48+.22*(double)(i%10)/9.0+.035*sin(i*.63);k.h_deg=.14*sin(i*.71+.3)+.065*cos(i*.37);return k;}
static int emit(int fd,uint16_t type,uint16_t code,int32_t val){struct input_event e;memset(&e,0,sizeof(e));e.type=type;e.code=code;e.value=val;return write(fd,&e,sizeof(e))==(ssize_t)sizeof(e)?0:-1;}
static int abs_setup(int fd,uint16_t code,int32_t min,int32_t max){struct uinput_abs_setup s;memset(&s,0,sizeof(s));s.code=code;s.absinfo.minimum=min;s.absinfo.maximum=max;return ioctl(fd,UI_ABS_SETUP,&s);}
static int touch_start(int fd,int x,int y){emit(fd,EV_ABS,ABS_MT_SLOT,0);emit(fd,EV_ABS,ABS_MT_TRACKING_ID,77);emit(fd,EV_ABS,ABS_MT_POSITION_X,x);emit(fd,EV_ABS,ABS_MT_POSITION_Y,y);emit(fd,EV_ABS,ABS_X,x);emit(fd,EV_ABS,ABS_Y,y);emit(fd,EV_ABS,ABS_MT_TOUCH_MAJOR,12);emit(fd,EV_ABS,ABS_MT_PRESSURE,64);emit(fd,EV_KEY,BTN_TOUCH,1);emit(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int touch_move(int fd,int x,int y){emit(fd,EV_ABS,ABS_MT_POSITION_X,x);emit(fd,EV_ABS,ABS_MT_POSITION_Y,y);emit(fd,EV_ABS,ABS_X,x);emit(fd,EV_ABS,ABS_Y,y);emit(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int touch_end(int fd){emit(fd,EV_ABS,ABS_MT_TRACKING_ID,-1);emit(fd,EV_KEY,BTN_TOUCH,0);emit(fd,EV_SYN,SYN_REPORT,0);return 0;}
static int screen_to_raw(float sx,float sy){int rx=(int)lrintf(3000.0f-sy*3000.0f/2120.0f);int ry=(int)lrintf(sx*2120.0f/3000.0f);if(rx<0)rx=0;if(rx>3000)rx=3000;if(ry<0)ry=0;if(ry>2120)ry=2120;return rx*4096+ry;}
int main(int argc,char**argv){
 setvbuf(stdout,NULL,_IONBF,0); double percent=0;const char*mode=argc>1?argv[1]:"help";
 if(strcmp(mode,"help")==0){puts("usage: recoil_uinput off|reduce PERCENT|zero [rounds] [rpm]   (owned InputLab only)");return 0;}
 if(strcmp(mode,"off")==0)percent=0;else if(strcmp(mode,"zero")==0)percent=100;else if(strcmp(mode,"reduce")==0){if(argc<3){fprintf(stderr,"reduce needs PERCENT\n");return 2;}percent=atof(argv[2]);if(percent<0||percent>100){fprintf(stderr,"bad percent\n");return 2;}}else{fprintf(stderr,"unknown mode\n");return 2;}
 int rounds=argc>3?atoi(argv[3]):30;double rpm=argc>4?atof(argv[4]):600;if(rounds<1||rounds>120)rounds=30;if(rpm<60||rpm>1800)rpm=600;double interval_us=60000000.0/rpm;
 const double fx=(3000.0*.5)/tan(45*M_PI/180),cx=1500,cy=1060;double raw_v=0,raw_h=0,comp_x=0,comp_y=0;
 int fd=open("/dev/uinput",O_WRONLY|O_NONBLOCK);if(fd<0){perror("open uinput");return 3;}
 ioctl(fd,UI_SET_EVBIT,EV_KEY);ioctl(fd,UI_SET_KEYBIT,BTN_TOUCH);ioctl(fd,UI_SET_EVBIT,EV_ABS);ioctl(fd,UI_SET_PROPBIT,INPUT_PROP_DIRECT);
 const uint16_t codes[]={ABS_X,ABS_Y,ABS_MT_SLOT,ABS_MT_POSITION_X,ABS_MT_POSITION_Y,ABS_MT_TRACKING_ID,ABS_MT_TOUCH_MAJOR,ABS_MT_PRESSURE};for(size_t i=0;i<sizeof(codes)/sizeof(codes[0]);i++)ioctl(fd,UI_SET_ABSBIT,codes[i]);
 struct uinput_setup us;memset(&us,0,sizeof(us));snprintf(us.name,UINPUT_MAX_NAME_SIZE,"Caihong Recoil Input Test");us.id.bustype=BUS_USB;us.id.vendor=0x1234;us.id.product=0x567a;us.id.version=1;if(ioctl(fd,UI_DEV_SETUP,&us)<0){perror("setup");close(fd);return 4;}
 abs_setup(fd,ABS_X,0,3000);abs_setup(fd,ABS_Y,0,2120);abs_setup(fd,ABS_MT_POSITION_X,0,3000);abs_setup(fd,ABS_MT_POSITION_Y,0,2120);abs_setup(fd,ABS_MT_SLOT,0,9);abs_setup(fd,ABS_MT_TRACKING_ID,0,65535);abs_setup(fd,ABS_MT_TOUCH_MAJOR,0,255);abs_setup(fd,ABS_MT_PRESSURE,0,255);if(ioctl(fd,UI_DEV_CREATE)<0){perror("create");close(fd);return 5;}
 usleep(1800000);int z=screen_to_raw(cx,cy),rx=z/4096,ry=z%4096;touch_start(fd,rx,ry);printf("RECOIL_UINPUT_DOWN mode=%s percent=%.1f rounds=%d rpm=%.1f start_screen=(%.1f,%.1f) raw=(%d,%d)\n",mode,percent,rounds,rpm,cx,cy,rx,ry);
 for(int i=0;i<rounds;i++){
  Kick k=kick_for_shot(i);raw_v+=k.v_deg;raw_h+=k.h_deg;
  double dx_raw=fx*tan(raw_h*M_PI/180.0),dy_raw=-fx*tan(raw_v*M_PI/180.0); // visual camera kick offset
  double finger_x=cx-percent/100.0*dx_raw, finger_y=cy-percent/100.0*dy_raw; // inverse drag on screen
  if(finger_x<0)finger_x=0;if(finger_x>2999)finger_x=2999;if(finger_y<0)finger_y=0;if(finger_y>2119)finger_y=2119;
  comp_x=-percent/100.0*dx_raw;comp_y=-percent/100.0*dy_raw;z=screen_to_raw((float)finger_x,(float)finger_y);rx=z/4096;ry=z%4096;touch_move(fd,rx,ry);
  printf("RECOIL_UINPUT_SHOT %02d raw_cam=(%+.1f,%+.1f)px input=(%+.1f,%+.1f)px finger_screen=(%.1f,%.1f) raw=(%d,%d)\n",i+1,dx_raw,dy_raw,comp_x,comp_y,finger_x,finger_y,rx,ry);
  usleep((useconds_t)interval_us);
 }
 touch_end(fd);usleep(200000);ioctl(fd,UI_DEV_DESTROY);close(fd);printf("RECOIL_UINPUT_UP mode=%s percent=%.1f rounds=%d final_finger=(%.1f,%.1f) comp=(%+.1f,%+.1f)px\n",mode,percent,rounds,cx+comp_x,cy+comp_y,comp_x,comp_y);return 0;
}
