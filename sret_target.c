#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <string.h>

/* Synthetic large-struct return (AAPCS64 sret via x8).
   The returned bytes mimic libc++ short std::string layout. */
typedef struct { unsigned char bytes[24]; } RetBuf;
static volatile RetBuf g_sink __attribute__((used));

__attribute__((noinline)) RetBuf make_test_key(uint64_t call_id) {
    RetBuf r;
    memset(&r, 0, sizeof(r));
    const char *key = "CALIBRATE_SRET_KEY_01"; /* 21 bytes, short layout */
    size_t n = strlen(key);
    r.bytes[0] = (unsigned char)(n << 1);
    memcpy(&r.bytes[1], key, n);
    r.bytes[23] = (unsigned char)call_id;
    return r;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("SRET_PID=%d\n", getpid());
    printf("SRET_EXPECT_ADDR=%p\n", (void*)&g_sink);
    for (uint64_t i=0;i<300;i++) {
        g_sink = make_test_key(i);
        if (i==0) {
            const char *key = "CALIBRATE_SRET_KEY_01";
            char buf[32]={0}; snprintf(buf,sizeof(buf),"%.*s",(int)(g_sink.bytes[0]>>1),&g_sink.bytes[1]);
            printf("SRET_DECODED=%s expected=%s ok=%d\n",buf,key,strcmp(buf,key)==0);
        }
        usleep(100000);
    }
    return 0;
}
