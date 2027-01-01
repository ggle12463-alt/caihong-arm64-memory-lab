#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <math.h>

/* Owned synthetic arena for target-switch/hysteresis benchmarks.
   Two equal-depth targets oscillate on opposite sides of the crosshair and cross twice per cycle.
   Schema is identical to mem_target GameState so combat_uinput can read it read-only. */
typedef struct { uint32_t version,frame; float px,py,pz; int32_t health,mana; uint32_t n; struct{uint32_t id;float x,y,z;int32_t hp;} e[4]; } GS;
static volatile GS g_state __attribute__((used)) = {
    0x43414948u,0, 0.0f,72.25f,340.75f, 100,44,2,
    {{0x2001u,0.0f,71.25f,240.75f,100},{0x2002u,0.0f,71.25f,240.75f,80},{0,0,0,0,0},{0,0,0,0,0}}
};
int main(void){
    setvbuf(stdout,NULL,_IONBF,0);printf("ARENA_PID=%d\nARENA_STATE_ADDR=%p\n",getpid(),(void*)&g_state);
    for(int t=0;t<1200;t++){
        double a=8.0*sin(t*0.10),b=-a;
        g_state.frame=(uint32_t)t;g_state.e[0].x=(float)a;g_state.e[1].x=(float)b;
        if(t%10==0)printf("ARENA_TICK=%d A_screen_x=%.1f B_screen_x=%.1f\n",t,1500.0-a/100.0*1500.0,1500.0-b/100.0*1500.0);
        usleep(100000);
    }return 0;
}
