#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/uinput.h>
#include <linux/input.h>

/* Owned-device input prototype. Only run while our InputLab Activity is foreground.
   Emits a synthetic multitouch press/move/up path over /dev/uinput. */
static int emit(int fd,uint16_t type,uint16_t code,int32_t val){
    struct input_event e; memset(&e,0,sizeof(e)); e.type=type; e.code=code; e.value=val;
    return write(fd,&e,sizeof(e))==(ssize_t)sizeof(e)?0:-1;
}
static int abs_setup(int fd,uint16_t code,int32_t min,int32_t max){
    struct uinput_abs_setup s; memset(&s,0,sizeof(s)); s.code=code; s.absinfo.minimum=min; s.absinfo.maximum=max; s.absinfo.fuzz=0; s.absinfo.flat=0; s.absinfo.resolution=0;
    return ioctl(fd,UI_ABS_SETUP,&s);
}
static int touch_frame(int fd,int x,int y,int active){
    emit(fd,EV_ABS,ABS_MT_SLOT,0);
    emit(fd,EV_ABS,ABS_MT_TRACKING_ID,active?71:-1);
    if(active){
        emit(fd,EV_ABS,ABS_MT_POSITION_X,x); emit(fd,EV_ABS,ABS_MT_POSITION_Y,y);
        emit(fd,EV_ABS,ABS_X,x); emit(fd,EV_ABS,ABS_Y,y);
        emit(fd,EV_ABS,ABS_MT_TOUCH_MAJOR,12); emit(fd,EV_ABS,ABS_MT_PRESSURE,64);
    }
    emit(fd,EV_KEY,BTN_TOUCH,active?1:0);
    emit(fd,EV_SYN,SYN_REPORT,0);
    return 0;
}
int main(int argc,char**argv){
    int x0=argc>1?atoi(argv[1]):400, y0=argc>2?atoi(argv[2]):1700;
    int x1=argc>3?atoi(argv[3]):1500, y1=argc>4?atoi(argv[4]):1400;
    int steps=argc>5?atoi(argv[5]):24;
    int fd=open("/dev/uinput",O_WRONLY|O_NONBLOCK); if(fd<0){fprintf(stderr,"open uinput: %s\n",strerror(errno));return 2;}
    ioctl(fd,UI_SET_EVBIT,EV_KEY); ioctl(fd,UI_SET_KEYBIT,BTN_TOUCH);
    ioctl(fd,UI_SET_EVBIT,EV_ABS);
    ioctl(fd,UI_SET_PROPBIT,INPUT_PROP_DIRECT);
    const uint16_t abs_codes[]={ABS_X,ABS_Y,ABS_MT_SLOT,ABS_MT_POSITION_X,ABS_MT_POSITION_Y,ABS_MT_TRACKING_ID,ABS_MT_TOUCH_MAJOR,ABS_MT_PRESSURE};
    for(size_t i=0;i<sizeof(abs_codes)/sizeof(abs_codes[0]);i++) ioctl(fd,UI_SET_ABSBIT,abs_codes[i]);
    struct uinput_setup us; memset(&us,0,sizeof(us)); snprintf(us.name,UINPUT_MAX_NAME_SIZE,"Caihong Virtual Test Touch");
    us.id.bustype=BUS_USB; us.id.vendor=0x1234; us.id.product=0x5678; us.id.version=1;
    if(ioctl(fd,UI_DEV_SETUP,&us)<0){perror("UI_DEV_SETUP");close(fd);return 3;}
    abs_setup(fd,ABS_X,0,3000); abs_setup(fd,ABS_Y,0,2120);
    abs_setup(fd,ABS_MT_POSITION_X,0,3000); abs_setup(fd,ABS_MT_POSITION_Y,0,2120);
    abs_setup(fd,ABS_MT_SLOT,0,9); abs_setup(fd,ABS_MT_TRACKING_ID,0,65535); abs_setup(fd,ABS_MT_TOUCH_MAJOR,0,255); abs_setup(fd,ABS_MT_PRESSURE,0,255);
    if(ioctl(fd,UI_DEV_CREATE)<0){perror("UI_DEV_CREATE");close(fd);return 4;}
    usleep(1800000);
    printf("UINPUT_READY fd=%d path=(%d,%d)->(%d,%d) steps=%d\n",fd,x0,y0,x1,y1,steps);
    touch_frame(fd,x0,y0,1); usleep(120000);
    for(int i=1;i<=steps;i++){
        int x=x0+(x1-x0)*i/steps, y=y0+(y1-y0)*i/steps;
        emit(fd,EV_ABS,ABS_MT_POSITION_X,x); emit(fd,EV_ABS,ABS_MT_POSITION_Y,y); emit(fd,EV_ABS,ABS_X,x); emit(fd,EV_ABS,ABS_Y,y); emit(fd,EV_SYN,SYN_REPORT,0); usleep(30000);
    }
    usleep(120000); touch_frame(fd,x1,y1,0); usleep(250000);
    ioctl(fd,UI_DEV_DESTROY); close(fd); puts("UINPUT_DONE"); return 0;
}
