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

    /* Held-key speed: nothing during the wait, then a smooth rise.  */
    if (key_speed(0) != 0 || key_speed(MOVE_WAIT_S * 0.99) != 0) {
        printf("moves during the wait\n"); fails++;
    }
    EQ((long)key_speed(MOVE_WAIT_S), (long)SPEED_START);
    /* 95% of the way after three time constants, all of it in the end */
    EQ(key_speed(MOVE_WAIT_S + 3 * MOVE_TAU_S) > SPEED_START + 0.94 * (SPEED_TOP - SPEED_START), 1);
    EQ((long)(key_speed(60) + 0.5), (long)SPEED_TOP);
    {
        double last = SPEED_START, lastd = 0, maxd = 0;
        for (double t2 = MOVE_WAIT_S; t2 < MOVE_WAIT_S + 6 * MOVE_TAU_S; t2 += 0.001) {
            double v = key_speed(t2), d = v - last;
            if (v < last - 1e-9) { printf("speed falls at %g\n", t2); fails++; break; }
            if (d > maxd) maxd = d;
            lastd = d;
            last = v;
        }
        (void)lastd;
        /* no leap: in 1 ms at most what the curve's steepest point gives */
        if (maxd > 1.01 * (SPEED_TOP - SPEED_START) / (MOVE_TAU_S * 1000)) {
            printf("speed jumps by %g in 1 ms\n", maxd); fails++;
        }
    }

    /* Motion at 100 frames a second.  */
    {
        double frac = 0;
        int x = 500;
        /* Far from everything: top speed, 3 px a frame.  */
        x = axis_advance(x, 1, 100, 1000, SPEED_TOP, 0.01, &frac);
        EQ(x, 503);
        /* Slow speed: whole pixels only, the rest carried over.  */
        frac = 0; x = 500;
        for (int i = 0; i < 10; i++) x = axis_advance(x, 1, 100, 1000, SPEED_START, 0.01, &frac);
        EQ(x >= 502 && x <= 503, 1);            /* 0.3 px a frame */
        /* Glides in to the border: reaches it, never passes, slows down.  */
        frac = 0; x = 900;
        int prev = x, maxlate = 0, frames = 0;
        while (x < 1000 && frames < 1000) {
            x = axis_advance(x, 1, 100, 1000, SPEED_TOP, 0.01, &frac);
            if (x > 990 && x - prev > maxlate) maxlate = x - prev;
            prev = x; frames++;
        }
        EQ(x, 1000);
        EQ(maxlate <= 1, 1);
        /* Eases in to the anchor, stops on it, then creeps across.  */
        frac = 0; x = 200;
        frames = 0;
        while (x > 100 && frames < 1000) {
            x = axis_advance(x, -1, 100, 1000, SPEED_TOP, 0.01, &frac);
            frames++;
        }
        EQ(x, 100);
        int x2 = x;
        for (int i = 0; i < 5; i++) x2 = axis_advance(x2, -1, 100, 1000, SPEED_TOP, 0.01, &frac);
        EQ(x2 < 100 && x2 >= 99, 1);            /* creeping, 20 px/s */
        /* and eases out: later frames faster than the first ones */
        for (int i = 0; i < 30; i++) x2 = axis_advance(x2, -1, 100, 1000, SPEED_TOP, 0.01, &frac);
        EQ(x2 < 95, 1);
        /* Never below 0.  */
        frac = 0; x = 3;
        for (int i = 0; i < 100; i++) x = axis_advance(x, -1, 500, 1000, 3000, 0.01, &frac);
        EQ(x, 0);
    }

    shot_name(name, sizeof name, 2026, 12, 1, 21, 18, 56);
    if (strcmp(name, "Screenshot 2026-12-01 211856.png") != 0) {
        printf("name: %s\n", name);
        fails++;
    }

    printf("%s: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
