#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/uio.h>
#include <sys/types.h>

/* Read-only prototype for owned synthetic target. Never writes target memory. */
typedef struct {
    uint32_t version, frame;
    float player_x, player_y, player_z;
    int32_t health, mana;
    uint32_t entity_count;
    struct { uint32_t id; float x,y,z; int32_t hp; } enemies[4];
} GameState;

static int read_remote(pid_t pid, uintptr_t addr, void *buf, size_t len) {
    struct iovec local={buf,len}, remote={(void*)addr,len};
    ssize_t n=process_vm_readv(pid,&local,1,&remote,1,0);
    return n==(ssize_t)len ? 0 : -1;
}

int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    printf("SCANNER_BUILD=sig4-v3\n");
    if(argc<2){fprintf(stderr,"usage: %s PID\n",argv[0]);return 2;}
    pid_t pid=(pid_t)atoi(argv[1]);
    if(argc>=4){
        unsigned long long base=strtoull(argv[2],NULL,0);
        size_t len=(size_t)strtoull(argv[3],NULL,0);
        if(len==0 || len>(4u<<20))len=4u<<20;
        unsigned char *direct=malloc(len);
        if(!direct)return 4;
        if(read_remote(pid,(uintptr_t)base,direct,len)!=0){
            fprintf(stderr,"DIRECT_READ_FAILED base=%p len=%zu errno=%d\n",(void*)(uintptr_t)base,len,errno);
            free(direct);return 6;
        }
        printf("DIRECT_HEAD base=%p bytes=",(void*)(uintptr_t)base);
        for(size_t h=0;h<32 && h<len;h++)printf("%02x",direct[h]);
        printf("\n");
        int found=0;
        for(size_t i=0;i+sizeof(GameState)<=len;i++){
            if(memcmp(direct+i,"HIAC",4)==0){
                GameState gs; memcpy(&gs,direct+i,sizeof(gs));
                if(gs.entity_count<=4 && gs.health>=-100 && gs.health<=10000 && gs.mana>=0 && gs.mana<=100000){
                    printf("STATE candidate at %p frame=%u pos=(%.2f,%.2f,%.2f) hp=%d mana=%d entities=%u\n",(void*)(uintptr_t)(base+i),gs.frame,gs.player_x,gs.player_y,gs.player_z,gs.health,gs.mana,gs.entity_count);
                    for(uint32_t e=0;e<gs.entity_count;e++)printf("  entity[%u] id=%u pos=(%.2f,%.2f,%.2f) hp=%d\n",e,gs.enemies[e].id,gs.enemies[e].x,gs.enemies[e].y,gs.enemies[e].z,gs.enemies[e].hp);
                    found++;
                }
            }
        }
        printf("DIRECT_SCAN_DONE base=%p len=%zu matches=%d\n",(void*)(uintptr_t)base,len,found);
        free(direct);return found?0:5;
    }
    char path[64]; snprintf(path,sizeof(path),"/proc/%d/maps",pid);
    FILE *m=fopen(path,"r"); if(!m){perror("maps");return 3;}
    char *mapname=path; /* path now points to maps for this own process only */
    char *line=NULL; size_t cap=0; ssize_t got;
    const unsigned char state_sig[8]={'H','I','A','C',0,0,0,0};
    const char *magic="CAIHONG_READONLY_MEMORY_LAB_DEMO_V1";
    size_t magic_len=strlen(magic);
    unsigned long long scanned=0, errors=0; int regions=0, matches=0;
    const size_t bufcap=4u<<20;
    unsigned char *buf=malloc(bufcap); if(!buf)return 4;
    while((got=getline(&line,&cap,m))>=0){
        unsigned long start=0,end=0; char perms[8]={0}; unsigned long offset=0; char name[512]="";
        int n=sscanf(line,"%lx-%lx %7s %lx %*s %*s %511[^\n]",&start,&end,perms,&offset,name);
        /* Game-state heaps are writable private mappings. Restrict the first
           prototype to rw-p regions to avoid device/vvar read failures. */
        if(n<3 || perms[0]!='r' || perms[1]!='w' || perms[3]!='p' ||
           (end-start)<sizeof(GameState) || (end-start)>(64ul<<20)) continue;
        char label[600]; if(n>=5 && name[0]){snprintf(label,sizeof(label),"%s",name);}else snprintf(label,sizeof(label),"[anon]");
        unsigned long size=end-start; regions++;
        for(unsigned long pos=start;pos+sizeof(GameState)<=end;){
            size_t remaining=(size_t)(end-pos);
            size_t want=remaining<bufcap?remaining:bufcap;
            if(read_remote(pid,(uintptr_t)pos,buf,want)!=0){errors++;pos+=want;continue;}
            scanned+=want;
            for(size_t i=0;i+sizeof(GameState)<=want;i++){
                if(memcmp(buf+i,magic,magic_len)==0){printf("MAGIC string at %p region %s\n",(void*)(pos+i),label);matches++;}
                if(memcmp(buf+i,state_sig,4)==0){
                    GameState gs; memcpy(&gs,buf+i,sizeof(gs));
                    if(gs.entity_count<=4 && gs.health>=-100 && gs.health<=10000 && gs.mana>=0 && gs.mana<=100000){
                        printf("STATE candidate at %p region=%s frame=%u pos=(%.2f,%.2f,%.2f) hp=%d mana=%d entities=%u\n",(void*)(pos+i),label,gs.frame,gs.player_x,gs.player_y,gs.player_z,gs.health,gs.mana,gs.entity_count);
                        for(uint32_t e=0;e<gs.entity_count;e++)printf("  entity[%u] id=%u pos=(%.2f,%.2f,%.2f) hp=%d\n",e,gs.enemies[e].id,gs.enemies[e].x,gs.enemies[e].y,gs.enemies[e].z,gs.enemies[e].hp);
                        matches++;
                    }
                }
            }
            if(want==remaining)break;
            pos+=want-sizeof(GameState)+1;
        }
    }
    printf("SCAN_DONE pid=%d regions=%d scanned_bytes=%llu matches=%d read_errors=%llu\n",pid,regions,scanned,matches,errors);
    free(buf);free(line);fclose(m);return matches?0:5;
}
