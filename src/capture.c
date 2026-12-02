/* capture.c -- take the screen or one window into a bitmap.
   Copyright (C) 2026 David Walther.  GPLv3 or later, see COPYING.  */

#include <windows.h>
#include <dwmapi.h>
#include <string.h>
#include "snipscr.h"

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 2
#endif

int image_new(image_t *img, int w, int h)
{
    BITMAPINFO bi;
    void *bits = NULL;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;             /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    img->hbm = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!img->hbm) return 0;
    img->w = w; img->h = h; img->px = bits;
    return 1;
}

void image_free(image_t *img)
{
    if (img->hbm) DeleteObject(img->hbm);
    memset(img, 0, sizeof *img);
}

/* Copy screen rectangle (x,y,w,h) into IMG at (dx,dy).  */
static void blit_screen(image_t *img, int dx, int dy, int x, int y, int w, int h)
{
    HDC scr = GetDC(NULL), mem = CreateCompatibleDC(scr);
    HGDIOBJ old = SelectObject(mem, img->hbm);
    BitBlt(mem, dx, dy, w, h, scr, x, y, SRCCOPY | CAPTUREBLT);
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(NULL, scr);
    GdiFlush();
}

int capture_screen(image_t *img, RECT *where)
{
    int x = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (w <= 0 || h <= 0 || !image_new(img, w, h)) return 0;
    blit_screen(img, 0, 0, x, y, w, h);
    SetRect(where, x, y, x + w, y + h);
    return 1;
}

static int all_black(const image_t *img)
{
    size_t n = (size_t)img->w * img->h;
    const unsigned char *p = img->px;
    for (size_t i = 0; i < n; i++, p += 4)
        if (p[0] | p[1] | p[2]) return 0;
    return 1;
}

int capture_window(HWND hwnd, image_t *img, RECT *where)
{
    RECT wr, fr;
    image_t full;
    MONITORINFO mi;

    if (!hwnd || IsIconic(hwnd) || !GetWindowRect(hwnd, &wr)) return 0;
    /* The window rectangle includes the invisible resize border; the
       extended frame bounds are what is seen.  */
    if (DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS,
                              &fr, sizeof fr) != S_OK
        || !IntersectRect(&fr, &fr, &wr))
        fr = wr;
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int fw = fr.right - fr.left, fh = fr.bottom - fr.top;
    if (fw <= 0 || fh <= 0 || !image_new(&full, ww, wh)) return 0;

    HDC scr = GetDC(NULL), mem = CreateCompatibleDC(scr);
    HGDIOBJ old = SelectObject(mem, full.hbm);
    BOOL ok = PrintWindow(hwnd, mem, PW_RENDERFULLCONTENT);
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(NULL, scr);
    GdiFlush();

    if (!image_new(img, fw, fh)) { image_free(&full); return 0; }
    int ox = fr.left - wr.left, oy = fr.top - wr.top;
    for (int y = 0; y < fh; y++)
        memcpy(img->px + (size_t)y * fw * 4,
               full.px + ((size_t)(y + oy) * ww + ox) * 4, (size_t)fw * 4);
    image_free(&full);

    /* Some windows (protected video, some games) print as black: take
       what the screen shows of them instead.  */
    if (!ok || all_black(img))
        blit_screen(img, 0, 0, fr.left, fr.top, fw, fh);

    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    *where = mi.rcMonitor;
    return 1;
}
