/* crop.c -- selection logic for snipscr, free of any Win32 call.
   Copyright (C) 2026 David Walther.  GPLv3 or later, see COPYING.  */

#include <stdio.h>
#include <stdlib.h>
#include "crop.h"

static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static int iround(double d)
{
    return d < 0 ? -(int)(-d + 0.5) : (int)(d + 0.5);
}

void sel_full(sel_t *s, int w, int h)
{
    s->ax = 0; s->ay = 0;
    s->cx = w; s->cy = h;
}

void sel_rect(const sel_t *s, int *x0, int *y0, int *x1, int *y1)
{
    *x0 = s->ax < s->cx ? s->ax : s->cx;
    *x1 = s->ax < s->cx ? s->cx : s->ax;
    *y0 = s->ay < s->cy ? s->ay : s->cy;
    *y1 = s->ay < s->cy ? s->cy : s->ay;
}

int sel_empty(const sel_t *s)
{
    return s->ax == s->cx || s->ay == s->cy;
}

void sel_move(sel_t *s, int dx, int dy, int w, int h)
{
    s->cx = clamp(s->cx + dx, 0, w);
    s->cy = clamp(s->cy + dy, 0, h);
}

void sel_swap_diag(sel_t *s)
{
    int t;
    t = s->ax; s->ax = s->cx; s->cx = t;
    t = s->ay; s->ay = s->cy; s->cy = t;
}

void sel_swap_horiz(sel_t *s)
{
    int t = s->ax; s->ax = s->cx; s->cx = t;
}

void view_fit(view_t *v, int w, int h, int bx, int by, int bw, int bh)
{
    double s = 1.0;
    if (w > 0 && (double)bw / w < s) s = (double)bw / w;
    if (h > 0 && (double)bh / h < s) s = (double)bh / h;
    v->w = w; v->h = h; v->s = s;
    v->ox = bx + (bw - iround(w * s)) / 2;
    v->oy = by + (bh - iround(h * s)) / 2;
}

int view_x(const view_t *v, int ix) { return v->ox + iround(ix * v->s); }
int view_y(const view_t *v, int iy) { return v->oy + iround(iy * v->s); }

void view_to_img(const view_t *v, int vx, int vy, int *ix, int *iy)
{
    *ix = clamp(iround((vx - v->ox) / v->s), 0, v->w);
    *iy = clamp(iround((vy - v->oy) / v->s), 0, v->h);
}

int sel_hit(const sel_t *s, const view_t *v, int vx, int vy, int tol)
{
    int x0, y0, x1, y1;
    sel_rect(s, &x0, &y0, &x1, &y1);
    x0 = view_x(v, x0); x1 = view_x(v, x1);
    y0 = view_y(v, y0); y1 = view_y(v, y1);
    int nl = abs(vx - x0) <= tol, nr = abs(vx - x1) <= tol;
    int nt = abs(vy - y0) <= tol, nb = abs(vy - y1) <= tol;
    int inx = vx >= x0 - tol && vx <= x1 + tol;
    int iny = vy >= y0 - tol && vy <= y1 + tol;
    if (nt && nl) return HIT_TL;
    if (nt && nr) return HIT_TR;
    if (nb && nl) return HIT_BL;
    if (nb && nr) return HIT_BR;
    if (nl && iny) return HIT_L;
    if (nr && iny) return HIT_R;
    if (nt && inx) return HIT_T;
    if (nb && inx) return HIT_B;
    return HIT_NONE;
}

void sel_grab(sel_t *s, int hit, int ix, int iy, int *dragx, int *dragy)
{
    int x0, y0, x1, y1;
    sel_rect(s, &x0, &y0, &x1, &y1);
    *dragx = *dragy = 1;
    switch (hit) {
    case HIT_TL: s->cx = x0; s->cy = y0; s->ax = x1; s->ay = y1; break;
    case HIT_TR: s->cx = x1; s->cy = y0; s->ax = x0; s->ay = y1; break;
    case HIT_BL: s->cx = x0; s->cy = y1; s->ax = x1; s->ay = y0; break;
    case HIT_BR: s->cx = x1; s->cy = y1; s->ax = x0; s->ay = y0; break;
    case HIT_L:  s->cx = x0; s->cy = y1; s->ax = x1; s->ay = y0; *dragy = 0; break;
    case HIT_R:  s->cx = x1; s->cy = y1; s->ax = x0; s->ay = y0; *dragy = 0; break;
    case HIT_T:  s->cx = x1; s->cy = y0; s->ax = x0; s->ay = y1; *dragx = 0; break;
    case HIT_B:  s->cx = x1; s->cy = y1; s->ax = x0; s->ay = y0; *dragx = 0; break;
    default:     s->ax = s->cx = ix; s->ay = s->cy = iy; break;
    }
}

void sel_drag(sel_t *s, int ix, int iy, int dragx, int dragy)
{
    if (dragx) s->cx = ix;
    if (dragy) s->cy = iy;
}

int accel_step(long ms)
{
    if (ms <= ACCEL_SLOW_MS) return 1;
    if (ms >= ACCEL_SLOW_MS + ACCEL_RAMP_MS) return ACCEL_MAX;
    return 1 + (int)((ms - ACCEL_SLOW_MS) * (ACCEL_MAX - 1) / ACCEL_RAMP_MS);
}

/* The step along one axis from POS in direction DIR, braked for the
   border (0 or LIMIT) and for the anchor at ANCHOR.  */
static int braked(int pos, int dir, int anchor, int limit, int step)
{
    if (dir == 0) return 0;
    int d = dir < 0 ? pos : limit - pos;                /* to the border */
    if ((dir < 0 && anchor <= pos) || (dir > 0 && anchor >= pos)) {
        int da = dir < 0 ? pos - anchor : anchor - pos; /* to the anchor */
        if (da < d) d = da;
    }
    int cap = d / BRAKE_DIV;
    if (cap < 1) cap = 1;
    if (step > cap) step = cap;
    return dir * step;
}

void sel_move_braked(sel_t *s, int dirx, int diry, int step, int w, int h)
{
    sel_move(s, braked(s->cx, dirx, s->ax, w, step),
             braked(s->cy, diry, s->ay, h, step), w, h);
}

int shot_name(char *buf, size_t n, int Y, int M, int D, int hh, int mm, int ss)
{
    return snprintf(buf, n, "Screenshot %04d-%02d-%02d %02d%02d%02d.png",
                    Y, M, D, hh, mm, ss);
}
