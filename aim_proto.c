#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>
#include <sys/uio.h>

/* Read-only aim-assist MATH prototype against own synthetic target.
   Prints predicted virtual cursor positions only; does not inject input. */
typedef struct {
    uint32_t version, frame;
    float player_x, player_y, player_z;
    int32_t health, mana;
    uint32_t entity_count;
    struct { uint32_t id; float x,y,z; int32_t hp; } enemies[4];
} GameState;

typedef struct { uint32_t id; float sx,sy,dist,dz; int hp; int on_screen; } Target;

static int read_remote(pid_t pid, uintptr_t addr, void *buf, size_t len){
    struct iovec local={buf,len}, remote={(void*)addr,len};
    return process_vm_readv(pid,&local,1,&remote,1,0)==(ssize_t)len?0:-1;
}

int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc<3){fprintf(stderr,"usage: %s PID STATE_ADDR\n",argv[0]);return 2;}
    pid_t pid=(pid_t)atoi(argv[1]); uintptr_t addr=(uintptr_t)strtoull(argv[2],NULL,0);
    const int W=3000,H=2120;
    const float fov=90.0f*3.14159265f/180.0f, fx=(W*0.5f)/tanf(fov*0.5f);
    const float cx=W*0.5f, cy=H*0.5f;
    const float alpha=0.25f, deadzone=3.0f;
    float mouse_x=cx, mouse_y=cy;
    GameState g;
    for(int frame=0;frame<160;frame++){
        if(read_remote(pid,addr,&g,sizeof(g))!=0 || g.version!=0x43414948u){printf("READ_LOST frame=%d\n",frame);usleep(50000);continue;}
        Target best={0}; float bestdist=1e9f; int count=0;
        for(uint32_t e=0;e<g.entity_count && e<4;e++){
            float dx=g.enemies[e].x-g.player_x, dy=(g.enemies[e].y+1.0f)-g.player_y, dz=g.enemies[e].z-g.player_z;
            if(dz>=-0.01f)continue;
            float depth=-dz; float dist=sqrtf(dx*dx+dy*dy+dz*dz);
            float sx=cx-(dx/depth)*fx;
            float sy=cy-(dy/depth)*fx;
            int on=(sx>=0 && sx<W && sy>=0 && sy<H);
            printf("TARGET id=%u screen=(%.0f,%.0f) dist=%.1f on_screen=%d\n",g.enemies[e].id,sx,sy,dist,on);
            if(on){count++; if(dist<bestdist){bestdist=dist;best.id=g.enemies[e].id;best.sx=sx;best.sy=sy;best.dist=dist;best.dz=dz;best.hp=g.enemies[e].hp;best.on_screen=1;}}
        }
        if(best.on_screen){
            float ex=best.sx-mouse_x, ey=best.sy-mouse_y;
            if(fabsf(ex)<deadzone)ex=0; if(fabsf(ey)<deadzone)ey=0;
            float nx=mouse_x+ex*alpha, ny=mouse_y+ey*alpha;
            if(frame%5==0)printf("AIM frame=%u onscreen=%d selected=%u delta=(%.1f,%.1f) cursor=(%.1f,%.1f)->smoothed_cursor=(%.1f,%.1f) distance=%.1f\n",g.frame,count,best.id,ex,ey,mouse_x,mouse_y,nx,ny,best.dist);
            mouse_x=nx; mouse_y=ny;
        } else if(frame%5==0) printf("AIM frame=%u onscreen=0 no_target cursor=(%.1f,%.1f)\n",g.frame,mouse_x,mouse_y);
        usleep(50000);
    }
    return 0;
}
