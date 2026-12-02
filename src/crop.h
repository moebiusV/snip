/* crop.h -- selection logic for snipscr, free of any Win32 call.
   Copyright (C) 2026 David Walther.  GPLv3 or later, see COPYING.  */

#ifndef SNIPSCR_CROP_H
#define SNIPSCR_CROP_H

#include <stddef.h>

/* A selection is an anchor corner and an active corner, in image pixels.
   Corners lie on pixel edges: 0 <= x <= w, 0 <= y <= h.  The active corner
   is the one the keys move and the one 'o' and 'O' exchange, as the cursor
   in vim's visual mode.  */
typedef struct {
    int ax, ay;                 /* anchor corner */
    int cx, cy;                 /* active corner */
} sel_t;

/* How the image is shown: view = o + s * image.  */
typedef struct {
    int w, h;                   /* image size in pixels */
    double s;                   /* view pixels per image pixel, <= 1 */
    int ox, oy;                 /* view position of image corner (0,0) */
} view_t;

enum hit { HIT_NONE, HIT_TL, HIT_TR, HIT_BL, HIT_BR,
           HIT_L, HIT_R, HIT_T, HIT_B };

void sel_full(sel_t *s, int w, int h);
void sel_rect(const sel_t *s, int *x0, int *y0, int *x1, int *y1);
int  sel_empty(const sel_t *s);
void sel_move(sel_t *s, int dx, int dy, int w, int h);
void sel_swap_diag(sel_t *s);           /* vim 'o' */
void sel_swap_horiz(sel_t *s);          /* vim 'O' */

/* Fit a w x h image into the box (bx,by,bw,bh), never enlarging it.  */
void view_fit(view_t *v, int w, int h, int bx, int by, int bw, int bh);
int  view_x(const view_t *v, int ix);
int  view_y(const view_t *v, int iy);
void view_to_img(const view_t *v, int vx, int vy, int *ix, int *iy);

/* What part of the selection is at view point (vx,vy), within tol.  */
int  sel_hit(const sel_t *s, const view_t *v, int vx, int vy, int tol);
/* Start a drag of part HIT at image point (ix,iy): HIT_NONE starts a new
   box there.  *dragx and *dragy say which coordinates follow the pointer.  */
void sel_grab(sel_t *s, int hit, int ix, int iy, int *dragx, int *dragy);
void sel_drag(sel_t *s, int ix, int iy, int dragx, int dragy);

/* Pixels per key repeat after a key has been held MS milliseconds:
   1 for a tap and for the first ACCEL_SLOW_MS of holding, then rising
   evenly to ACCEL_MAX over ACCEL_RAMP_MS.  */
#define ACCEL_SLOW_MS 300       /* counted from the first press */
#define ACCEL_RAMP_MS 500
#define ACCEL_MAX     10
int  accel_step(long ms);

/* Move the active corner STEP pixels in direction (dirx, diry), each -1, 0
   or 1, braking as it nears the image border or the anchor's line: a step
   is at most a quarter of the distance left (but at least 1), so the
   corner glides in and never jumps past either.  */
#define BRAKE_DIV 4
void sel_move_braked(sel_t *s, int dirx, int diry, int step, int w, int h);

/* "Screenshot YYYY-MM-DD HHMMSS.png", the name Windows gives.  */
int  shot_name(char *buf, size_t n, int Y, int M, int D,
               int hh, int mm, int ss);

#endif
