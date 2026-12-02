/* test_crop.c -- tests of the selection logic, run natively by make check.  */

#include <stdio.h>
#include <string.h>
#include "../src/crop.h"

static int fails;
#define EQ(a, b) do { long _a = (a), _b = (b); if (_a != _b) { \
    printf("%s:%d: %s == %ld, expected %ld\n", __FILE__, __LINE__, #a, _a, _b); \
    fails++; } } while (0)

static void rect_is(const sel_t *s, int x0, int y0, int x1, int y1, int line)
{
    int a, b, c, d;
    sel_rect(s, &a, &b, &c, &d);
    if (a != x0 || b != y0 || c != x1 || d != y1) {
        printf("line %d: rect %d,%d-%d,%d, expected %d,%d-%d,%d\n",
               line, a, b, c, d, x0, y0, x1, y1);
        fails++;
    }
}
#define RECT(s, a, b, c, d) rect_is(s, a, b, c, d, __LINE__)

int main(void)
{
    sel_t s;
    view_t v;
    int dx, dy, ix, iy;
    char name[64];

    /* Starts as the whole image, active corner bottom right.  */
    sel_full(&s, 100, 50);
    RECT(&s, 0, 0, 100, 50);
    EQ(s.cx, 100); EQ(s.cy, 50);

    /* Keys move the active corner and stop at the border.  */
    sel_move(&s, -10, -5, 100, 50);
    RECT(&s, 0, 0, 90, 45);
    sel_move(&s, 50, 50, 100, 50);
    RECT(&s, 0, 0, 100, 50);

    /* o: the anchor becomes active, as in vim.  */
    sel_move(&s, -20, -20, 100, 50);
    sel_swap_diag(&s);
    EQ(s.cx, 0); EQ(s.cy, 0);
    sel_move(&s, 5, 3, 100, 50);
    RECT(&s, 5, 3, 80, 30);
    sel_move(&s, -9, -9, 100, 50);
    RECT(&s, 0, 0, 80, 30);

    /* O: swap horizontally only.  */
    sel_swap_horiz(&s);
    EQ(s.cx, 80); EQ(s.cy, 0);
    RECT(&s, 0, 0, 80, 30);

    /* Moving past the anchor flips the box, still the same rectangle rule.  */
    sel_full(&s, 100, 50);
    sel_move(&s, -100, 0, 100, 50);
    EQ(sel_empty(&s), 1);
    sel_move(&s, 0, 0, 100, 50);

    /* Click-drag away from the box draws a new one, as often as wanted.  */
    view_fit(&v, 100, 50, 0, 0, 100, 50);
    sel_full(&s, 100, 50);
    EQ(sel_hit(&s, &v, 50, 25, 5), HIT_NONE);
    sel_grab(&s, HIT_NONE, 40, 20, &dx, &dy);
    sel_drag(&s, 60, 30, dx, dy);
    RECT(&s, 40, 20, 60, 30);
    EQ(sel_hit(&s, &v, 10, 10, 5), HIT_NONE);
    sel_grab(&s, HIT_NONE, 10, 10, &dx, &dy);
    sel_drag(&s, 5, 2, dx, dy);
    RECT(&s, 5, 2, 10, 10);

    /* Corners and edges.  */
    sel_full(&s, 100, 50);
    sel_grab(&s, HIT_NONE, 20, 10, &dx, &dy);
    sel_drag(&s, 80, 40, dx, dy);
    EQ(sel_hit(&s, &v, 21, 11, 3), HIT_TL);
    EQ(sel_hit(&s, &v, 79, 11, 3), HIT_TR);
    EQ(sel_hit(&s, &v, 20, 39, 3), HIT_BL);
    EQ(sel_hit(&s, &v, 80, 40, 3), HIT_BR);
    EQ(sel_hit(&s, &v, 20, 25, 3), HIT_L);
    EQ(sel_hit(&s, &v, 50, 41, 3), HIT_B);
    sel_grab(&s, HIT_TL, 0, 0, &dx, &dy);
    sel_drag(&s, 30, 15, dx, dy);
    RECT(&s, 30, 15, 80, 40);
    sel_grab(&s, HIT_L, 0, 0, &dx, &dy);
    EQ(dx, 1); EQ(dy, 0);
    sel_drag(&s, 35, 99, dx, dy);
    RECT(&s, 35, 15, 80, 40);
    sel_grab(&s, HIT_B, 0, 0, &dx, &dy);
    EQ(dx, 0); EQ(dy, 1);
    sel_drag(&s, 0, 45, dx, dy);
    RECT(&s, 35, 15, 80, 45);
    /* After a corner drag that corner is the one the keys move.  */
    sel_grab(&s, HIT_TR, 0, 0, &dx, &dy);
    sel_move(&s, 1, 1, 100, 50);
    RECT(&s, 35, 16, 81, 45);

    /* Fit to screen: a 4000 x 1000 window shown in 1000 x 800.  */
    view_fit(&v, 4000, 1000, 0, 0, 1000, 800);
    EQ((long)(v.s * 1000), 250);
    EQ(v.ox, 0); EQ(v.oy, (800 - 250) / 2);
    EQ(view_x(&v, 4000), 1000);
    view_to_img(&v, 500, v.oy + 125, &ix, &iy);
    EQ(ix, 2000); EQ(iy, 500);
    view_to_img(&v, -50, 9999, &ix, &iy);
    EQ(ix, 0); EQ(iy, 1000);
    /* Never enlarged.  */
    view_fit(&v, 300, 200, 10, 20, 1000, 800);
    EQ((long)v.s, 1); EQ(v.ox, 10 + 350); EQ(v.oy, 20 + 300);

    /* Acceleration: taps and a short hold move 1, a long hold up to 10.  */
    EQ(accel_step(0), 1);
    EQ(accel_step(ACCEL_SLOW_MS), 1);
    EQ(accel_step(ACCEL_SLOW_MS + ACCEL_RAMP_MS / 2), 1 + (ACCEL_MAX - 1) / 2);
    EQ(accel_step(ACCEL_SLOW_MS + ACCEL_RAMP_MS), ACCEL_MAX);
    EQ(accel_step(60000), ACCEL_MAX);
    for (long ms = 0, last = 1; ms < 3000; ms += 33) {
        long s = accel_step(ms);
        if (s < last) { printf("accel falls at %ld ms\n", ms); fails++; }
        last = s;
    }

    /* Braking: far from everything the full step; near the border or the
       anchor at most a quarter of what is left, ending in single pixels,
       never past either.  */
    sel_full(&s, 1000, 800);
    s.ax = 100; s.ay = 100; s.cx = 500; s.cy = 400;
    sel_move_braked(&s, 1, 0, 10, 1000, 800);
    EQ(s.cx, 510);
    s.cx = 980;                                 /* 20 from the border */
    sel_move_braked(&s, 1, 0, 10, 1000, 800);
    EQ(s.cx, 985);
    for (int i = 0; i < 100; i++) sel_move_braked(&s, 1, 0, 10, 1000, 800);
    EQ(s.cx, 1000);
    s.cx = 120;                                 /* 20 right of the anchor */
    sel_move_braked(&s, -1, 0, 10, 1000, 800);
    EQ(s.cx, 115);
    for (int i = 0; i < 6; i++) sel_move_braked(&s, -1, 0, 10, 1000, 800);
    EQ(s.cx >= 100, 1);                         /* glided in, not jumped over */
    for (int i = 0; i < 50 && s.cx > 100; i++) sel_move_braked(&s, -1, 0, 10, 1000, 800);
    EQ(s.cx, 100);
    sel_move_braked(&s, -1, 0, 10, 1000, 800);  /* crosses one pixel at a time */
    EQ(s.cx, 99);
    sel_move_braked(&s, -1, 0, 10, 1000, 800);  /* then braked for the border */
    EQ(s.cx, 89);
    s.cy = 30;
    sel_move_braked(&s, 0, -1, 100, 1000, 800); /* Shift-sized step, 30 left */
    EQ(s.cy, 23);

    shot_name(name, sizeof name, 2026, 12, 1, 21, 18, 56);
    if (strcmp(name, "Screenshot 2026-12-01 211856.png") != 0) {
        printf("name: %s\n", name);
        fails++;
    }

    printf("%s: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
