#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>
#include <sys/uio.h>

/* Read-only ESP math prototype for our synthetic rooted-owned test target.
   No drawing yet: prints computed boxes/distance/health telemetry. */
typedef struct {
    uint32_t version, frame;
    float player_x, player_y, player_z;
    int32_t health, mana;
    uint32_t entity_count;
    struct { uint32_t id; float x,y,z; int32_t hp; } enemies[4];
} GameState;

typedef struct { uint32_t id; float x,y,z; float depth,dist; int hp; float sx,sy,w,h; } Box;
static int cmp_dist(const void*a,const void*b){float x=((const Box*)a)->dist,y=((const Box*)b)->dist;return x>y?1:x<y?-1:0;}
static int read_remote(pid_t pid, uintptr_t addr, void *buf, size_t len){
    struct iovec local={buf,len}, remote={(void*)addr,len};
    return process_vm_readv(pid,&local,1,&remote,1,0)==(ssize_t)len?0:-1;
}
int main(int argc,char**argv){
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc<3){fprintf(stderr,"usage: %s PID STATE_ADDR\n",argv[0]);return 2;}
    pid_t pid=(pid_t)atoi(argv[1]); uintptr_t addr=(uintptr_t)strtoull(argv[2],NULL,0);
    const int W=3000,H=2120; const float fovH=90.0f*3.14159265f/180.0f; const float fx=(W*0.5f)/tanf(fovH*0.5f);
    GameState g;
    for(int frame=0;frame<100;frame++){
        if(read_remote(pid,addr,&g,sizeof(g))!=0 || g.version!=0x43414948u){printf("READ_LOST frame=%d\n",frame);usleep(100000);continue;}
        Box boxes[4]; int n=0;
        for(uint32_t e=0;e<g.entity_count && e<4;e++){
            float dx=g.enemies[e].x-g.player_x, dy=g.enemies[e].y-g.player_y, dz=g.enemies[e].z-g.player_z;
            if(dz>=-0.01f)continue; /* camera looks toward -Z for this lab */
            Box b={0}; b.id=g.enemies[e].id; b.x=dx;b.y=dy;b.z=dz;b.hp=g.enemies[e].hp;
            b.depth=-dz; b.dist=sqrtf(dx*dx+dy*dy+dz*dz);
            b.sx=W*0.5f-(dx/b.depth)*fx;
            b.sy=H*0.5f-(dy/b.depth)*fx;
            b.h=fx*1.8f/b.depth; b.w=b.h*0.45f;
            boxes[n++]=b;
        }
        qsort(boxes,n,sizeof(Box),cmp_dist);
        if(frame%5==0){
            printf("LIVE tick=%u player=(%.2f,%.2f,%.2f) hp=%d visible=%d\n",g.frame,g.player_x,g.player_y,g.player_z,g.health,n);
            for(int i=0;i<n;i++)printf("  ESP id=%u depth=%.2f dist=%.2f screen=(%.0f,%.0f) box=(%.0fx%.0f) hp=%d\n",boxes[i].id,boxes[i].depth,boxes[i].dist,boxes[i].sx,boxes[i].sy,boxes[i].w,boxes[i].h,boxes[i].hp);
        }
        usleep(100000);
    }
    return 0;
}
