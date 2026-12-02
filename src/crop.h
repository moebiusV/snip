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

/* Held-key motion.  A tap moves one pixel; a key held longer than
   MOVE_WAIT_S moves the corner continuously, its speed rising from
   SPEED_START towards SPEED_TOP as a car's does (ease-out): fastest at
   first, closing in on the top speed exponentially with time constant
   MOVE_TAU_S, so 95% of the way after three of them.  */
#define MOVE_WAIT_S  0.200
#define MOVE_TAU_S   0.133
#define SPEED_START  30.0
#define SPEED_TOP    300.0
double key_speed(double held_s);

/* Braking: the speed is at most the distance to the border ahead, or to
   the anchor's line (on either side), divided by BRAKE_TAU_S, and at least
   SPEED_CREEP; the corner eases in to the border, eases in to the anchor,
   creeps across it and eases out again.  */
#define BRAKE_TAU_S  0.12
#define SPEED_CREEP  20.0
double axis_speed(double v, int pos, int dir, int anchor, int limit);

/* Move one coordinate POS in direction DIR (-1, 0, 1) at speed V for DT
   seconds, braked as above, never past the border and never past the
   anchor in one move.  *FRAC carries the part of a pixel left over.  */
int  axis_advance(int pos, int dir, int anchor, int limit,
                  double v, double dt, double *frac);

/* "Screenshot YYYY-MM-DD HHMMSS.png", the name Windows gives.  */
int  shot_name(char *buf, size_t n, int Y, int M, int D,
               int hh, int mm, int ss);

#endif
