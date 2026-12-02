/* overlay.c -- the frozen screenshot shown full screen for cropping.
   Copyright (C) 2026 David Walther.  GPLv3 or later, see COPYING.  */

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "snipscr.h"
#include "crop.h"

#define BACKDROP  RGB(24, 24, 24)
#define HANDLE_R  5             /* half size of a corner handle */
#define GRAB_TOL  10            /* how near a corner or edge grabs it */
#define MARGIN    24            /* space around a window snap */

static struct {
    HWND hwnd;
    image_t img;                /* the capture, full resolution */
    view_t v;
    sel_t sel;
    int vx, vy, vw, vh;         /* the overlay: the virtual screen */
    image_t bright, dim, back;  /* view-sized buffers */
    HDC dcb, dcd, dck;
    HGDIOBJ oldb, oldd, oldk;
    int dragging, dragx, dragy;
    SYSTEMTIME when;
    RECT bar;                   /* monitor of the key bar, client coords */
    int bar_top;
    HFONT font;
    int held[4];                /* direction keys down, and since when */
    double since[4];
    double fracx, fracy, last;  /* motion: pixel fractions, last frame */
    int moving;
    int help;                   /* the help panel is up */
} ov;

static const wchar_t ov_class[] = L"snipscr-overlay";

int overlay_active(void) { return ov.hwnd != NULL; }

static void cleanup(void)
{
    if (ov.dcb) { SelectObject(ov.dcb, ov.oldb); DeleteDC(ov.dcb); }
    if (ov.dcd) { SelectObject(ov.dcd, ov.oldd); DeleteDC(ov.dcd); }
    if (ov.dck) { SelectObject(ov.dck, ov.oldk); DeleteDC(ov.dck); }
    image_free(&ov.bright);
    image_free(&ov.dim);
    image_free(&ov.back);
    if (ov.font) DeleteObject(ov.font);
    image_free(&ov.img);
    memset(&ov, 0, sizeof ov);
}

/* Draw the capture once, bright and dimmed; painting then only copies.  */
static void prepare(void)
{
    RECT r = { 0, 0, ov.vw, ov.vh };
    HBRUSH bg = CreateSolidBrush(BACKDROP);
    FillRect(ov.dcb, &r, bg);
    DeleteObject(bg);

    HDC src = CreateCompatibleDC(ov.dcb);
    HGDIOBJ old = SelectObject(src, ov.img.hbm);
    int w = view_x(&ov.v, ov.img.w) - ov.v.ox;
    int h = view_y(&ov.v, ov.img.h) - ov.v.oy;
    if (w == ov.img.w && h == ov.img.h) {
        BitBlt(ov.dcb, ov.v.ox, ov.v.oy, w, h, src, 0, 0, SRCCOPY);
    } else {
        SetStretchBltMode(ov.dcb, HALFTONE);
        SetBrushOrgEx(ov.dcb, 0, 0, NULL);
        StretchBlt(ov.dcb, ov.v.ox, ov.v.oy, w, h,
                   src, 0, 0, ov.img.w, ov.img.h, SRCCOPY);
    }
    SelectObject(src, old);
    DeleteDC(src);
    GdiFlush();

    size_t n = (size_t)ov.vw * ov.vh * 4;
    for (size_t i = 0; i < n; i++)
        ov.dim.px[i] = (unsigned char)(ov.bright.px[i] * 2 / 5);
}

static void handle(HDC dc, int x, int y, int active)
{
    RECT r = { x - HANDLE_R, y - HANDLE_R, x + HANDLE_R + 1, y + HANDLE_R + 1 };
    HBRUSH b = CreateSolidBrush(active ? RGB(255, 140, 0) : RGB(255, 255, 255));
    FillRect(dc, &r, b);
    DeleteObject(b);
    FrameRect(dc, &r, GetStockObject(BLACK_BRUSH));
}

/* The key bar, as at the foot of a classic text-mode program.  */
static const struct { const wchar_t *key, *what; } keys[] = {
    { L"F1 ?", L"Help" },
    { L"Enter", L"Save" },
    { L"Space", L"Save as…" },
    { L"e", L"Save & edit" },
    { L"c", L"Copy" },
    { L"Esc q", L"Cancel" },
    { L"Drag", L"New box / corner" },
    { L"←↓↑→ hjkl", L"Move corner" },
    { L"Shift", L"×10" },
    { L"o O", L"Other corner" },
};

static void key_bar(HDC dc)
{
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    int pad = tm.tmHeight / 4, h = tm.tmHeight + 2 * pad;
    RECT bar = { ov.bar.left, ov.bar.bottom - h, ov.bar.right, ov.bar.bottom };
    HBRUSH bg = CreateSolidBrush(RGB(40, 40, 48));
    FillRect(dc, &bar, bg);
    DeleteObject(bg);
    SetBkMode(dc, OPAQUE);

    int x = bar.left + pad, y = bar.top + pad;
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        wchar_t k[32], w[32];
        SIZE ks, ws;
        swprintf(k, 32, L" %ls ", keys[i].key);
        swprintf(w, 32, L" %ls  ", keys[i].what);
        GetTextExtentPoint32W(dc, k, (int)wcslen(k), &ks);
        GetTextExtentPoint32W(dc, w, (int)wcslen(w), &ws);
        if (x + ks.cx + ws.cx > bar.right) break;
        SetBkColor(dc, RGB(210, 210, 210));
        SetTextColor(dc, RGB(0, 0, 0));
        TextOutW(dc, x, y, k, (int)wcslen(k));
        x += ks.cx;
        SetBkColor(dc, RGB(40, 40, 48));
        SetTextColor(dc, RGB(235, 235, 235));
        TextOutW(dc, x, y, w, (int)wcslen(w));
        x += ws.cx;
    }
    ov.bar_top = bar.top;
}

/* The help: every key and what it does, in a panel over the shot.  */
static const struct { const wchar_t *key, *what; } help[] = {
    { L"PrtSc", L"Capture the whole screen" },
    { L"Shift+PrtSc", L"Capture the focused window, all of it" },
    { L"", L"" },
    { L"Drag", L"Move a corner or an edge, or draw a new box" },
    { L"Click", L"Box around the whole picture again" },
    { L"\u2190\u2193\u2191\u2192  h j k l", L"Move the active corner: tap 1 pixel, hold to glide" },
    { L"Shift", L"Ten times as far and as fast" },
    { L"o", L"Make the opposite corner active" },
    { L"O", L"Make the other corner on the same side active" },
    { L"", L"" },
    { L"Enter", L"Save in Screenshots as \u201cScreenshot YYYY-MM-DD HHMMSS.png\u201d" },
    { L"Space", L"Save as\u2026 (choose the name)" },
    { L"e", L"Save, then open in the editor set for PNG files" },
    { L"c", L"Copy to the clipboard" },
    { L"Esc  q", L"Throw the screenshot away" },
    { L"F1  ?", L"This help" },
};

static void help_panel(HDC dc)
{
    TEXTMETRICW tm;
    SIZE s;
    int n = sizeof help / sizeof help[0], kw = 0, ww = 0;
    const wchar_t *title = L"snipscr", *foot = L"Esc closes this help";

    GetTextMetricsW(dc, &tm);
    int lh = tm.tmHeight + tm.tmHeight / 3, pad = tm.tmHeight, gap = tm.tmHeight;
    for (int i = 0; i < n; i++) {
        GetTextExtentPoint32W(dc, help[i].key, (int)wcslen(help[i].key), &s);
        if (s.cx > kw) kw = s.cx;
        GetTextExtentPoint32W(dc, help[i].what, (int)wcslen(help[i].what), &s);
        if (s.cx > ww) ww = s.cx;
    }
    int w = pad + kw + gap + ww + pad, h = pad + lh * (n + 3) + pad;
    int x = (ov.bar.left + ov.bar.right - w) / 2, y = (ov.bar.top + ov.bar.bottom - h) / 2;
    RECT r = { x, y, x + w, y + h };
    HBRUSH bg = CreateSolidBrush(RGB(40, 40, 48));
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    HBRUSH fr = CreateSolidBrush(RGB(210, 210, 210));
    FrameRect(dc, &r, fr);
    DeleteObject(fr);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 140, 0));
    TextOutW(dc, x + pad, y + pad, title, (int)wcslen(title));
    int ty = y + pad + lh * 2;
    for (int i = 0; i < n; i++, ty += lh) {
        SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, x + pad, ty, help[i].key, (int)wcslen(help[i].key));
        SetTextColor(dc, RGB(200, 200, 200));
        TextOutW(dc, x + pad + kw + gap, ty, help[i].what, (int)wcslen(help[i].what));
    }
    SetTextColor(dc, RGB(150, 150, 150));
    TextOutW(dc, x + pad, ty, foot, (int)wcslen(foot));
}

static void paint(HDC out)
{
    int x0, y0, x1, y1;
    HDC dc = ov.dck;
    wchar_t label[64];

    BitBlt(dc, 0, 0, ov.vw, ov.vh, ov.dcd, 0, 0, SRCCOPY);
    sel_rect(&ov.sel, &x0, &y0, &x1, &y1);
    int iw = x1 - x0, ih = y1 - y0;
    x0 = view_x(&ov.v, x0); x1 = view_x(&ov.v, x1);
    y0 = view_y(&ov.v, y0); y1 = view_y(&ov.v, y1);
    BitBlt(dc, x0, y0, x1 - x0, y1 - y0, ov.dcb, x0, y0, SRCCOPY);

    HGDIOBJ op = SelectObject(dc, GetStockObject(WHITE_PEN));
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, x0 - 1, y0 - 1, x1 + 1, y1 + 1);
    SelectObject(dc, ob);
    SelectObject(dc, op);

    int cx = view_x(&ov.v, ov.sel.cx), cy = view_y(&ov.v, ov.sel.cy);
    int xs[2] = { x0, x1 }, ys[2] = { y0, y1 };
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 2; j++)
            handle(dc, xs[i], ys[j], xs[i] == cx && ys[j] == cy);

    HGDIOBJ of = SelectObject(dc, ov.font ? ov.font : GetStockObject(DEFAULT_GUI_FONT));
    key_bar(dc);

    /* The size, beside the box, kept clear of the key bar.  */
    swprintf(label, 64, L" %d × %d ", iw, ih);
    SIZE ts;
    GetTextExtentPoint32W(dc, label, (int)wcslen(label), &ts);
    int lx = x0, ly = y1 + HANDLE_R + 3;
    if (lx + ts.cx > ov.vw) lx = ov.vw - ts.cx;
    if (lx < 0) lx = 0;
    int limit = lx + ts.cx > ov.bar.left && lx < ov.bar.right ? ov.bar_top : ov.vh;
    if (ly + ts.cy > limit) ly = y0 - HANDLE_R - 3 - ts.cy;
    if (ly < 0) ly = y0 + HANDLE_R + 3;
    SetBkMode(dc, OPAQUE);
    SetBkColor(dc, RGB(0, 0, 0));
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, lx, ly, label, (int)wcslen(label));
    if (ov.help) help_panel(dc);
    SelectObject(dc, of);

    BitBlt(out, 0, 0, ov.vw, ov.vh, dc, 0, 0, SRCCOPY);
}

static void redraw(void) { InvalidateRect(ov.hwnd, NULL, FALSE); }

static void finish(void) { DestroyWindow(ov.hwnd); }

enum { SAVE_NOW, SAVE_AS, SAVE_EDIT };

/* Enter: save at once under the usual name in the Screenshots folder.
   Space: the save dialog, with that name to change; Cancel returns to
   cropping.  e: as Enter, then open the file in the editor Windows has
   for PNG (the shell's "edit" verb, else "open").  */
static void save(int how)
{
    wchar_t dir[MAX_PATH], name[MAX_PATH], path[MAX_PATH * 2];
    int x0, y0, x1, y1;

    if (sel_empty(&ov.sel)) sel_full(&ov.sel, ov.img.w, ov.img.h);
    sel_rect(&ov.sel, &x0, &y0, &x1, &y1);
    if (!screenshots_dir(dir, MAX_PATH)) GetCurrentDirectoryW(MAX_PATH, dir);
    shot_file_name(&ov.when, dir, name, MAX_PATH);
    if (how == SAVE_AS) {
        if (!ask_save_path(ov.hwnd, dir, name, path, MAX_PATH * 2)) {
            SetForegroundWindow(ov.hwnd);
            return;
        }
    } else {
        swprintf(path, MAX_PATH * 2, L"%ls\\%ls", dir, name);
    }
    if (!save_png(&ov.img, x0, y0, x1, y1, path)) {
        MessageBoxW(ov.hwnd, path, L"snipscr: could not save", MB_OK | MB_ICONERROR);
        return;
    }
    finish();
    if (how == SAVE_EDIT
        && (INT_PTR)ShellExecuteW(NULL, L"edit", path, NULL, dir, SW_SHOWNORMAL) <= 32)
        ShellExecuteW(NULL, L"open", path, NULL, dir, SW_SHOWNORMAL);
}

/* 'c': put the crop on the clipboard as a 24-bit DIB, which every
   program that takes a pasted picture understands, and close.  */
static void clip(void)
{
    int x0, y0, x1, y1;

    if (sel_empty(&ov.sel)) sel_full(&ov.sel, ov.img.w, ov.img.h);
    sel_rect(&ov.sel, &x0, &y0, &x1, &y1);
    int w = x1 - x0, h = y1 - y0;
    size_t stride = ((size_t)w * 3 + 3) & ~(size_t)3;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + stride * h);
    if (!mem) { MessageBeep(MB_ICONERROR); return; }
    BITMAPINFOHEADER *bh = GlobalLock(mem);
    memset(bh, 0, sizeof *bh);
    bh->biSize = sizeof *bh;
    bh->biWidth = w;
    bh->biHeight = h;                       /* bottom-up */
    bh->biPlanes = 1;
    bh->biBitCount = 24;
    bh->biCompression = BI_RGB;
    bh->biSizeImage = (DWORD)(stride * h);
    unsigned char *dst = (unsigned char *)(bh + 1);
    for (int y = 0; y < h; y++) {
        const unsigned char *s = ov.img.px + ((size_t)(y0 + y) * ov.img.w + x0) * 4;
        unsigned char *d = dst + (size_t)(h - 1 - y) * stride;
        for (int x = 0; x < w; x++, s += 4, d += 3) {
            d[0] = s[0]; d[1] = s[1]; d[2] = s[2];
        }
    }
    GlobalUnlock(mem);
    if (!OpenClipboard(ov.hwnd)) { GlobalFree(mem); MessageBeep(MB_ICONERROR); return; }
    EmptyClipboard();
    if (!SetClipboardData(CF_DIB, mem)) GlobalFree(mem);
    CloseClipboard();
    finish();
}

/* ---- keyboard motion ------------------------------------------------
   A tap moves the active corner one pixel (ten with Shift) at once.  A key
   held down then moves it continuously: a frame timer advances it by speed
   times elapsed time, so it glides instead of stepping with the key
   repeat (which is ignored).  */

enum { DIR_L, DIR_R, DIR_U, DIR_D, NDIR };
#define FRAME_MS 10

static double now_s(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / f.QuadPart;
}

static int dir_of(WPARAM vk)
{
    switch (vk) {
    case VK_LEFT:  case 'H': return DIR_L;
    case VK_RIGHT: case 'L': return DIR_R;
    case VK_UP:    case 'K': return DIR_U;
    case VK_DOWN:  case 'J': return DIR_D;
    }
    return -1;
}

static void motion_stop(void)
{
    if (ov.moving) {
        KillTimer(ov.hwnd, 1);
        timeEndPeriod(1);
        ov.moving = 0;
    }
    memset(ov.held, 0, sizeof ov.held);
    ov.fracx = ov.fracy = 0;
}

/* Speed along one axis from the keys held for it.  */
static int axis_dir(int neg, int pos, double t, double *v)
{
    int dir = (ov.held[pos] != 0) - (ov.held[neg] != 0);
    double since = dir < 0 ? ov.since[neg] : ov.since[pos];
    *v = dir ? key_speed(t - since) * (GetKeyState(VK_SHIFT) < 0 ? 10 : 1) : 0;
    return dir;
}

static void motion_frame(void)
{
    double t = now_s(), dt = t - ov.last, vx, vy;
    if (dt > 0.05) dt = 0.05;                   /* after a stall, no leap */
    ov.last = t;
    int dx = axis_dir(DIR_L, DIR_R, t, &vx), dy = axis_dir(DIR_U, DIR_D, t, &vy);
    int cx = axis_advance(ov.sel.cx, dx, ov.sel.ax, ov.img.w, vx, dt, &ov.fracx);
    int cy = axis_advance(ov.sel.cy, dy, ov.sel.ay, ov.img.h, vy, dt, &ov.fracy);
    if (cx != ov.sel.cx || cy != ov.sel.cy) {
        ov.sel.cx = cx;
        ov.sel.cy = cy;
        redraw();
        UpdateWindow(ov.hwnd);
    }
}

static void key_down(WPARAM vk, LPARAM lp)
{
    int shift = GetKeyState(VK_SHIFT) < 0;
    int d = dir_of(vk);

    /* While the help is up, Esc, q, F1 or ? close it and nothing else
       does anything.  */
    if (ov.help) {
        if (vk == VK_ESCAPE || vk == 'Q' || vk == VK_F1 || vk == VK_RETURN) {
            ov.help = 0;
            redraw();
        }
        return;
    }
    if (vk == VK_F1) {
        motion_stop();
        ov.help = 1;
        redraw();
        return;
    }
    if (d >= 0) {
        if (lp & (1L << 30)) return;            /* key repeat: the timer moves */
        static const int ddx[NDIR] = { -1, 1, 0, 0 }, ddy[NDIR] = { 0, 0, -1, 1 };
        sel_move(&ov.sel, ddx[d] * (shift ? 10 : 1), ddy[d] * (shift ? 10 : 1),
                 ov.img.w, ov.img.h);
        ov.held[d] = 1;
        ov.since[d] = now_s();
        if (d <= DIR_R) ov.fracx = 0; else ov.fracy = 0;
        if (!ov.moving) {
            timeBeginPeriod(1);
            SetTimer(ov.hwnd, 1, FRAME_MS, NULL);
            ov.moving = 1;
            ov.last = now_s();
        }
        redraw();
        return;
    }
    switch (vk) {
    case VK_ESCAPE: case 'Q': finish(); return;
    case VK_RETURN: save(SAVE_NOW); return;
    case VK_SPACE: save(SAVE_AS); return;
    case 'E': save(SAVE_EDIT); return;
    case 'C': clip(); return;
    case 'O':
        motion_stop();
        if (shift) sel_swap_horiz(&ov.sel); else sel_swap_diag(&ov.sel);
        redraw();
        return;
    }
}

static void key_up(WPARAM vk)
{
    int d = dir_of(vk);
    if (d < 0) return;
    ov.held[d] = 0;
    if (!ov.held[DIR_L] && !ov.held[DIR_R]) ov.fracx = 0;
    if (!ov.held[DIR_U] && !ov.held[DIR_D]) ov.fracy = 0;
    for (int i = 0; i < NDIR; i++) if (ov.held[i]) return;
    motion_stop();
}

static LPCWSTR cursor_for(int hit)
{
    switch (hit) {
    case HIT_TL: case HIT_BR: return IDC_SIZENWSE;
    case HIT_TR: case HIT_BL: return IDC_SIZENESW;
    case HIT_L:  case HIT_R:  return IDC_SIZEWE;
    case HIT_T:  case HIT_B:  return IDC_SIZENS;
    default:                  return IDC_CROSS;
    }
}

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int ix, iy;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        paint(dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        key_down(wp, lp);
        return 0;
    case WM_CHAR:
        if (wp == '?') {                        /* whatever key makes it */
            motion_stop();
            ov.help = !ov.help;
            redraw();
        }
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        key_up(wp);
        return 0;
    case WM_TIMER:
        if (wp == 1) motion_frame();
        return 0;
    case WM_KILLFOCUS:
        motion_stop();
        return 0;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        if (ov.help) {                          /* a click closes the help */
            ov.help = 0;
            redraw();
            return 0;
        }
        int hit = sel_hit(&ov.sel, &ov.v, x, y, GRAB_TOL);
        view_to_img(&ov.v, x, y, &ix, &iy);
        sel_grab(&ov.sel, hit, ix, iy, &ov.dragx, &ov.dragy);
        ov.dragging = 1;
        SetCapture(hwnd);
        redraw();
        return 0;
    }
    case WM_MOUSEMOVE:
        if (ov.dragging) {
            view_to_img(&ov.v, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), &ix, &iy);
            sel_drag(&ov.sel, ix, iy, ov.dragx, ov.dragy);
            redraw();
        }
        return 0;
    case WM_LBUTTONUP:
        if (ov.dragging) {
            ov.dragging = 0;
            ReleaseCapture();
            /* A click without a drag: back to the whole image.  */
            if (sel_empty(&ov.sel)) sel_full(&ov.sel, ov.img.w, ov.img.h);
            redraw();
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            int hit = ov.dragging ? HIT_NONE : sel_hit(&ov.sel, &ov.v, p.x, p.y, GRAB_TOL);
            SetCursor(LoadCursorW(NULL, cursor_for(hit)));
            return TRUE;
        }
        break;
    case WM_DPICHANGED:
        return 0;                       /* keep covering the virtual screen */
    case WM_DESTROY:
        motion_stop();
        cleanup();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int buffer(image_t *img, HDC *dc, HGDIOBJ *old)
{
    if (!image_new(img, ov.vw, ov.vh)) return 0;
    *dc = CreateCompatibleDC(NULL);
    *old = SelectObject(*dc, img->hbm);
    return 1;
}

/* Bring the overlay to the front even though another program has focus.  */
static void take_focus(HWND hwnd)
{
    HWND fg = GetForegroundWindow();
    DWORD me = GetCurrentThreadId();
    DWORD them = fg ? GetWindowThreadProcessId(fg, NULL) : me;
    if (them != me) AttachThreadInput(me, them, TRUE);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);
    SetFocus(hwnd);
    if (them != me) AttachThreadInput(me, them, FALSE);
}

int overlay_open(image_t *img, int windowmode, const RECT *where,
                 const SYSTEMTIME *when)
{
    static int registered;
    HINSTANCE inst = GetModuleHandleW(NULL);

    if (ov.hwnd) { image_free(img); return 0; }
    if (!registered) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(NULL, IDC_CROSS);
        wc.lpszClassName = ov_class;
        if (!RegisterClassW(&wc)) { image_free(img); return 0; }
        registered = 1;
    }

    memset(&ov, 0, sizeof ov);
    ov.img = *img;
    memset(img, 0, sizeof *img);
    ov.when = *when;
    ov.vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    ov.vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    ov.vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    ov.vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    if (windowmode)
        view_fit(&ov.v, ov.img.w, ov.img.h,
                 where->left - ov.vx + MARGIN, where->top - ov.vy + MARGIN,
                 where->right - where->left - 2 * MARGIN,
                 where->bottom - where->top - 2 * MARGIN);
    else
        view_fit(&ov.v, ov.img.w, ov.img.h,
                 where->left - ov.vx, where->top - ov.vy,
                 where->right - where->left, where->bottom - where->top);
    sel_full(&ov.sel, ov.img.w, ov.img.h);

    /* The key bar goes on the monitor of the window snapped, or the one
       the mouse is on.  */
    if (windowmode) {
        ov.bar = *where;
    } else {
        MONITORINFO mi;
        POINT p;
        GetCursorPos(&p);
        mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY), &mi);
        ov.bar = mi.rcMonitor;
    }
    OffsetRect(&ov.bar, -ov.vx, -ov.vy);

    if (!buffer(&ov.bright, &ov.dcb, &ov.oldb)
        || !buffer(&ov.dim, &ov.dcd, &ov.oldd)
        || !buffer(&ov.back, &ov.dck, &ov.oldk)) {
        cleanup();
        return 0;
    }
    prepare();

    ov.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, ov_class,
                              L"snipscr", WS_POPUP,
                              ov.vx, ov.vy, ov.vw, ov.vh,
                              NULL, NULL, inst, NULL);
    if (!ov.hwnd) { cleanup(); return 0; }
    {
        typedef UINT (WINAPI *dpi_fn)(HWND);
        dpi_fn get_dpi = (dpi_fn)(void *)GetProcAddress(GetModuleHandleW(L"user32.dll"),
                                                        "GetDpiForWindow");
        UINT dpi = get_dpi ? get_dpi(ov.hwnd) : 96;
        ov.font = CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                              DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    }
    ShowWindow(ov.hwnd, SW_SHOW);
    UpdateWindow(ov.hwnd);
    take_focus(ov.hwnd);
    return 1;
}
