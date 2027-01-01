#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>

/* Owned-device synthetic target for read-only memory scanning research. */
typedef struct {
    uint32_t version;
    uint32_t frame;
    float player_x, player_y, player_z;
    int32_t health;
    int32_t mana;
    uint32_t entity_count;
    struct { uint32_t id; float x,y,z; int32_t hp; } enemies[4];
} GameState;

static volatile GameState g_state __attribute__((used)) = {
    0x43414948u, 0,
    -128.5f, 72.25f, 340.75f,
    92, 44, 4,
    {{0x1001u, 12.5f, 70.0f, 8.25f, 100},
     {0x1002u, -22.0f, 71.5f, 44.0f, 80},
     {0x1003u, 500.0f, 68.0f, -150.0f, 100},
     {0x1004u, 17.25f, 80.5f, 99.0f, 60}}
};
static const char g_magic[] __attribute__((used)) = "CAIHONG_READONLY_MEMORY_LAB_DEMO_V1";

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("TARGET_PID=%d\n", getpid());
    printf("TARGET_STATE_ADDR=%p\n", (void*)&g_state);
    printf("TARGET_MAGIC_ADDR=%p\n", (const void*)g_magic);
    for (int tick=0; tick<600; tick++) {
        g_state.frame = (uint32_t)tick;
        g_state.player_x += 0.25f;
        g_state.health = 92 - (tick % 5);
        if (tick % 20 == 0) {
            printf("TICK=%d frame=%u x=%.2f health=%d enemies=%u\n", tick, g_state.frame, g_state.player_x, g_state.health, g_state.entity_count);
        }
        usleep(100000);
    }
    return 0;
}
