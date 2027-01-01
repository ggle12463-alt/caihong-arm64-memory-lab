#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

/* Owned-lab recoil compensation model. No real game access.
   Modes: off / reduce PERCENT / zero.
   External input compensation is modeled against a deterministic 30-round pattern.
   A real game needs per-weapon/sensitivity calibration; this is a synthetic proof. */
typedef struct { double v_deg, h_deg; } Kick;

static Kick kick_for_shot(int i) {
    /* Synthetic taughtable pattern: rising vertical climb + horizontal sway. */
    Kick k;
    k.v_deg = 0.48 + 0.22 * (double)(i % 10) / 9.0 + 0.035 * sin(i * 0.63);
    k.h_deg = 0.14 * sin(i * 0.71 + 0.3) + 0.065 * cos(i * 0.37);
    return k;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    double percent = 0.0;
    const char *mode = "off";
    if (argc >= 2) mode = argv[1];
    if (strcmp(mode, "help") == 0) {
        puts("usage: recoil_proto off | reduce PERCENT | zero   [rounds] [rpm]");
        puts("  PERCENT: 0..100 external downward compensation strength");
        puts("  rounds default 30 (1..120), rpm default 600");
        return 0;
    }
    if (strcmp(mode, "off") == 0) percent = 0.0;
    else if (strcmp(mode, "zero") == 0) percent = 100.0;
    else if (strcmp(mode, "reduce") == 0) {
        if (argc < 3) { fprintf(stderr, "reduce needs PERCENT 0..100\n"); return 2; }
        percent = atof(argv[2]);
        if (percent < 0.0 || percent > 100.0) { fprintf(stderr, "PERCENT out of range\n"); return 2; }
    } else { fprintf(stderr, "unknown mode: %s\n", mode); return 2; }
    int rounds = argc >= 4 ? atoi(argv[3]) : 30;
    double rpm = argc >= 5 ? atof(argv[4]) : 600.0;
    if (rounds < 1 || rounds > 120) rounds = 30;
    if (rpm < 60.0 || rpm > 1800.0) rpm = 600.0;
    double interval_ms = 60000.0 / rpm;
    const double fov_h_deg = 90.0, screen_w = 3000.0;
    const double fx = (screen_w * 0.5) / tan(fov_h_deg * 0.5 * M_PI / 180.0);
    double raw_v = 0, raw_h = 0, comp_v = 0, comp_h = 0;
    double peak_raw_v = 0, peak_res_v = 0;
    printf("RECOIL_LAB_START mode=%s percent=%.1f rounds=%d rpm=%.1f interval_ms=%.3f\n", mode, percent, rounds, rpm, interval_ms);
    for (int i = 0; i < rounds; i++) {
        Kick k = kick_for_shot(i);
        raw_v += k.v_deg; raw_h += k.h_deg;
        double cv = -k.v_deg * percent / 100.0;
        double ch = -k.h_deg * percent / 100.0;
        comp_v += cv; comp_h += ch;
        double res_v = raw_v + comp_v, res_h = raw_h + comp_h;
        double py = fx * tan(res_v * M_PI / 180.0);
        double px = fx * tan(res_h * M_PI / 180.0);
        if (raw_v > peak_raw_v) peak_raw_v = raw_v;
        if (fabs(res_v) > peak_res_v) peak_res_v = fabs(res_v);
        printf("SHOT %02d raw=(%+.3f,%+.3f)deg cmd=(%+.3f,%+.3f)deg residual=(%+.3f,%+.3f)deg screen_offset=(%+.1f,%+.1f)px\n", i + 1, k.v_deg, k.h_deg, cv, ch, res_v, res_h, px, -py);
    }
    double final_raw_v = raw_v, final_res_v = raw_v + comp_v;
    double vertical_reduction = raw_v > 0 ? (1.0 - fabs(final_res_v) / raw_v) * 100.0 : 0.0;
    double raw_dev = hypot(raw_v, raw_h);
    double res_dev = hypot(raw_v + comp_v, raw_h + comp_h);
    printf("SUMMARY mode=%s percent=%.1f rounds=%d raw_final=(%+.3f,%+.3f)deg comp_final=(%+.3f,%+.3f)deg residual_final=(%+.3f,%+.3f)deg\n", mode, percent, rounds, raw_v, raw_h, comp_v, comp_h, raw_v + comp_v, raw_h + comp_h);
    printf("SUMMARY vertical_reduction=%.2f%% peak_raw_v=%.3fdeg peak_abs_residual_v=%.3fdeg raw_vector=%.3fdeg residual_vector=%.3fdeg\n", vertical_reduction, peak_raw_v, peak_res_v, raw_dev, res_dev);
    printf("NOTE synthetic known pattern, integer touch quantization/latency not modeled yet; real game calibration required.\n");
    return (fabs(final_res_v) <= raw_v + 0.0001) ? 0 : 1;
}
