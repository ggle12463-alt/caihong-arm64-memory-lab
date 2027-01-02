#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <math.h>
#include <sys/uio.h>

/* Read-only MaskGun 4.02 (Unity 2022.3.62f3 IL2CPP) diagnostic probe.
   No game calls, no writes to the target process. Intended for the owned test tablet only. */
static int rd(pid_t pid, uintptr_t a, void *b, size_t n) {
  struct iovec l={b,n}, r={(void*)a,n};
  ssize_t k=process_vm_readv(pid,&l,1,&r,1,0);
  return k==(ssize_t)n?0:-1;
}
static uintptr_t rptr(pid_t pid,uintptr_t a){uintptr_t v=0;rd(pid,a,&v,sizeof(v));return v;}
static int finite3(float x,float y,float z){return isfinite(x)&&isfinite(y)&&isfinite(z)&&fabsf(x)<100000.0f&&fabsf(y)<100000.0f&&fabsf(z)<100000.0f;}
static int looks_ptr(uintptr_t p){return p>0x10000 && p<0x0000ffffffffffffULL;}
int main(int argc,char**argv){
  setvbuf(stdout,NULL,_IONBF,0);
  pid_t pid=argc>1?atoi(argv[1]):-1;if(pid<=1){fprintf(stderr,"usage: maskgun_probe PID\n");return 2;}
  FILE*f=fopen("/proc/pid/maps","r");char path[128];snprintf(path,sizeof(path),"/proc/%d/maps",pid);f=fopen(path,"r");if(!f){perror("maps");return 3;}
  char line[1024];uintptr_t base=0;
  while(fgets(line,sizeof(line),f)){unsigned long s,e,off;char perm[8],dev[32];unsigned long ino;char pathname[512]="";int n=sscanf(line,"%lx-%lx %7s %lx %31s %lu %511[^\n]",&s,&e,perm,&off,dev,&ino,pathname);if(n>=6&&strstr(line,"libil2cpp.so")){uintptr_t b=s-off;if(!base||b<base)base=b;}}
  fclose(f);if(!base){fprintf(stderr,"libil2cpp.so not mapped\n");return 4;}
  printf("MASKGUN_PID=%d\nIL2CPP_BASE=%#lx\n",pid,(unsigned long)base);
  uintptr_t gm_type=rptr(pid,base+0x4aa3848);printf("GameManager_TypeInfo_slot=%#lx value=%#lx\n",(unsigned long)(base+0x4aa3848),(unsigned long)gm_type);
  uintptr_t nc_type=rptr(pid,base+0x4aa6260);printf("NetworkCharacter_TypeInfo_slot=%#lx value=%#lx\n",(unsigned long)(base+0x4aa6260),(unsigned long)nc_type);
  if(looks_ptr(gm_type)){
    uintptr_t sf=rptr(pid,gm_type+0xb8);uintptr_t inst=rptr(pid,sf);bool ingame=false;rd(pid,inst+0xc8,&ingame,1);
    printf("GameManager_class=%#lx static_fields=%#lx Instance=%#lx IsInGame=%d\n",(unsigned long)gm_type,(unsigned long)sf,(unsigned long)inst,(int)ingame);
    if(looks_ptr(gm_type)){uintptr_t name=rptr(pid,gm_type+0x10);char buf[128]={0};if(rd(pid,name,buf,127)==0)printf("class_name_guess=%s\n",buf);}
  }
  if(!looks_ptr(nc_type)){puts("NetworkCharacter class pointer not valid yet");return 0;}
  uintptr_t sf=rptr(pid,nc_type+0xb8);uint32_t sfsize=0;rd(pid,nc_type+0xbc+0x10,&sfsize,4);
  printf("NetworkCharacter_class=%#lx static_fields=%#lx static_size_hint=%u\n",(unsigned long)nc_type,(unsigned long)sf,sfsize);
  /* Read target mappings again; scan writable private anonymous/Unity heap chunks for a klass backlink. */
  f=fopen(path,"r");if(!f)return 3;unsigned chunks=0,matches=0;uint8_t*buf=malloc(4u<<20);if(!buf)return 5;
  while(fgets(line,sizeof(line),f)){
    unsigned long s,e,off;char perm[8],dev[32];unsigned long ino;char pathname[512]="";int n=sscanf(line,"%lx-%lx %7s %lx %31s %lu %511[^\n]",&s,&e,perm,&off,dev,&ino,pathname);
    if(n<6||perm[0]!='r'||perm[1]!='w'||e<=s)continue;size_t len=e-s;if(len>512u<<20)continue;
    /* Skip file-backed mappings; keep anonymous and named anonymous arenas. */
    if(pathname[0]=='/' )continue;
    for(uintptr_t cur=s;cur<e;){
      size_t want=(e-cur)>(4u<<20)?(4u<<20):(size_t)(e-cur);ssize_t got=process_vm_readv(pid,&(struct iovec){buf,want},1,&(struct iovec){(void*)cur,want},1,0);
      if(got>0){chunks++;for(ssize_t i=0;i+8<=(ssize_t)got;i+=8){uintptr_t v;memcpy(&v,buf+i,8);if(v!=nc_type)continue;uintptr_t obj=cur+i;uint8_t aibot=0,vis=0;float rp[3]={0},lp[3]={0};uintptr_t hp=rptr(pid,obj+0x250),tr=rptr(pid,obj+0xd0),ps=rptr(pid,obj+0x258);rd(pid,obj+0x90,&aibot,1);rd(pid,obj+0x298,&vis,1);rd(pid,obj+0xd8,rp,12);rd(pid,obj+0x140,lp,12);
        if(!finite3(rp[0],rp[1],rp[2]))continue;matches++;
        printf("NC[%u] obj=%#lx aibot=%u visible=%u real=(%.3f,%.3f,%.3f) last=(%.3f,%.3f,%.3f) transform=%#lx health=%#lx shooting=%#lx\n",matches-1,(unsigned long)obj,aibot,vis,rp[0],rp[1],rp[2],lp[0],lp[1],lp[2],(unsigned long)tr,(unsigned long)hp,(unsigned long)ps);
      }}cur+=(got>0?(size_t)got:4096);
    }
  }
  fclose(f);printf("SCAN chunks=%u readable_chars=%u nc_matches=%u\n",chunks,matches,matches);return 0;
}
