#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/uio.h>

/* Read-only decoder for a 24-byte libc++ std::string object (LP64 little endian). */
static int rr(pid_t pid,uintptr_t addr,void*buf,size_t len){
    struct iovec l={buf,len},r={(void*)addr,len};
    ssize_t n=process_vm_readv(pid,&l,1,&r,1,0);
    if(n!=(ssize_t)len){fprintf(stderr,"READ_FAILED addr=%p len=%zu got=%zd\n",(void*)addr,len,n);return -1;}
    return 0;
}
int main(int argc,char**argv){
    if(argc<3){fprintf(stderr,"usage: %s PID SRET_ADDR\n",argv[0]);return 2;}
    pid_t pid=(pid_t)atoi(argv[1]);uintptr_t addr=(uintptr_t)strtoull(argv[2],NULL,0);
    unsigned char o[24]; if(rr(pid,addr,o,sizeof(o)))return 3;
    printf("OBJECT addr=%p bytes=", (void*)addr); for(int i=0;i<24;i++)printf("%02x",o[i]); printf("\n");
    unsigned n; unsigned char *data;
    if((o[0]&1)==0){n=o[0]>>1;data=o+1;}
    else{
        unsigned long long cap; memcpy(&cap,o,8); cap&=~1ULL; memcpy(&n,o+8,4);
        uintptr_t ptr; memcpy(&ptr,o+16,8);
        printf("LAYOUT=long cap=%llu size=%u ptr=%p\n",cap,n,(void*)ptr);
        if(n>1048576){fprintf(stderr,"implausible size\n");return 4;}
        data=malloc(n+1); if(!data||rr(pid,ptr,data,n))return 5;
    }
    if((o[0]&1)==0)printf("LAYOUT=short size=%u\n",n);
    if(n>22&&(o[0]&1)==0){fprintf(stderr,"invalid short size\n");return 4;}
    printf("STRING length=%u value=\"%.*s\"\n",n,(int)n,data);
    if((o[0]&1)==0)return 0; free(data);return 0;
}
