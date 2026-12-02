/* save.c -- the Screenshots folder, the save dialog and PNG output.
   Copyright (C) 2026 David Walther.  GPLv3 or later, see COPYING.  */

#include <windows.h>
#include <shlobj.h>
#include <commdlg.h>
#include <wchar.h>
#include <stdio.h>
#include <string.h>
#include "snipscr.h"
#include "crop.h"

/* The GDI+ flat API, declared here so that no C++ header is needed.  */
typedef struct {
    UINT32 GdiplusVersion;
    void *DebugEventCallback;
    BOOL SuppressBackgroundThread;
    BOOL SuppressExternalCodecs;
} gp_startup_input;
int WINAPI GdiplusStartup(ULONG_PTR *, const gp_startup_input *, void *);
int WINAPI GdipCreateBitmapFromScan0(INT, INT, INT, INT, BYTE *, void **);
int WINAPI GdipSaveImageToFile(void *, const WCHAR *, const CLSID *, const void *);
int WINAPI GdipDisposeImage(void *);
#define GP_PIXEL_32BPP_RGB 0x00022009

static const CLSID png_encoder =
    { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
static const GUID folder_screenshots =
    { 0xb7bede81, 0xdf94, 0x4682, { 0xa7, 0xd8, 0x57, 0xa5, 0x26, 0x20, 0xb8, 0x6f } };
static const GUID folder_pictures =
    { 0x33e28130, 0x4e1e, 0x4676, { 0x83, 0x5a, 0x98, 0x39, 0x5c, 0x3b, 0xc3, 0xbb } };

int save_png(const image_t *img, int x0, int y0, int x1, int y1,
             const wchar_t *path)
{
    static ULONG_PTR token;
    void *bmp = NULL;
    if (!token) {
        gp_startup_input in = { 1, NULL, FALSE, FALSE };
        if (GdiplusStartup(&token, &in, NULL) != 0) { token = 0; return 0; }
    }
    if (x1 <= x0 || y1 <= y0) return 0;
    BYTE *p = img->px + ((size_t)y0 * img->w + x0) * 4;
    if (GdipCreateBitmapFromScan0(x1 - x0, y1 - y0, img->w * 4,
                                  GP_PIXEL_32BPP_RGB, p, &bmp) != 0)
        return 0;
    int st = GdipSaveImageToFile(bmp, path, &png_encoder, NULL);
    GdipDisposeImage(bmp);
    return st == 0;
}

int screenshots_dir(wchar_t *dir, size_t n)
{
    PWSTR p = NULL;
    dir[0] = 0;
    if (SHGetKnownFolderPath(&folder_screenshots, KF_FLAG_CREATE, NULL, &p) == S_OK) {
        swprintf(dir, n, L"%ls", p);
        CoTaskMemFree(p);
        return 1;
    }
    if (SHGetKnownFolderPath(&folder_pictures, 0, NULL, &p) == S_OK) {
        swprintf(dir, n, L"%ls\\Screenshots", p);
        CoTaskMemFree(p);
        SHCreateDirectoryExW(NULL, dir, NULL);
        return 1;
    }
    return 0;
}

void shot_file_name(const SYSTEMTIME *t, const wchar_t *dir,
                    wchar_t *name, size_t n)
{
    char base[80];
    wchar_t path[MAX_PATH * 2];
    shot_name(base, sizeof base, t->wYear, t->wMonth, t->wDay,
              t->wHour, t->wMinute, t->wSecond);
    swprintf(name, n, L"%hs", base);
    /* Two shots in the same second: add " (2)" before ".png".  */
    base[strlen(base) - 4] = 0;             /* the stem, without ".png" */
    for (int i = 2; i < 100; i++) {
        swprintf(path, MAX_PATH * 2, L"%ls\\%ls", dir, name);
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) break;
        swprintf(name, n, L"%hs (%d).png", base, i);
    }
}

int ask_save_path(HWND owner, const wchar_t *dir, const wchar_t *name,
                  wchar_t *path, size_t n)
{
    OPENFILENAMEW ofn;
    swprintf(path, n, L"%ls", name);
    ZeroMemory(&ofn, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"PNG image (*.png)\0*.png\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = (DWORD)n;
    ofn.lpstrInitialDir = dir;
    ofn.lpstrTitle = L"Save screenshot";
    ofn.lpstrDefExt = L"png";
    ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST
              | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    return GetSaveFileNameW(&ofn) != 0;
}
