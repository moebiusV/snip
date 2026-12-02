/* snipscr.h -- shared declarations.
   Copyright (C) 2026 David Walther.  GPLv3 or later, see COPYING.  */

#ifndef SNIPSCR_H
#define SNIPSCR_H

#include <windows.h>

#define SNIPSCR_VERSION "1.0"

/* A 32-bit top-down BGRX bitmap; px has stride w * 4.  */
typedef struct {
    int w, h;
    unsigned char *px;
    HBITMAP hbm;
} image_t;

int  image_new(image_t *img, int w, int h);
void image_free(image_t *img);

/* Capture the whole virtual screen; *where gets its rectangle.  */
int  capture_screen(image_t *img, RECT *where);
/* Capture all of window HWND, also the parts off the screen; *where gets
   the rectangle of the monitor the window is on.  */
int  capture_window(HWND hwnd, image_t *img, RECT *where);

/* Write the part x0,y0-x1,y1 of IMG as a PNG.  */
int  save_png(const image_t *img, int x0, int y0, int x1, int y1,
              const wchar_t *path);
/* The Screenshots folder, created if it is missing.  */
int  screenshots_dir(wchar_t *dir, size_t n);
/* The file name Windows would give a shot taken at T, made unique in DIR.  */
void shot_file_name(const SYSTEMTIME *t, const wchar_t *dir,
                    wchar_t *name, size_t n);
/* Save dialog; PATH holds the full path chosen.  0 if cancelled.  */
int  ask_save_path(HWND owner, const wchar_t *dir, const wchar_t *name,
                   wchar_t *path, size_t n);

/* Show IMG for cropping; the overlay owns IMG from now on.  */
int  overlay_open(image_t *img, int windowmode, const RECT *where,
                  const SYSTEMTIME *when);
int  overlay_active(void);

#endif
