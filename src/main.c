/* main.c -- snip: PrintScr takes a screenshot straight into cropping.
   Copyright (C) 2026 David Walther.  GPLv3 or later, see COPYING.  */

#include <windows.h>
#include <shellapi.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "snip.h"

#define WM_SNAP     (WM_APP + 1)    /* wParam: 1 for the window snap */
#define WM_TRAY     (WM_APP + 2)
#define WM_STATUS   (WM_APP + 3)    /* --probe asks: is the hook live? */
#define ID_EXIT     100

static const wchar_t main_class[] = L"snip-main";
static const wchar_t run_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t kbd_key[] = L"Control Panel\\Keyboard";
static const wchar_t kbd_value[] = L"PrintScreenKeyForSnippingEnabled";
static const wchar_t own_key[] = L"Software\\snip";
static const wchar_t saved_value[] = L"SavedPrintScreenKeyForSnipping";

static HWND main_hwnd;
static HHOOK hook;
static NOTIFYICONDATAW nid;
static UINT taskbar_created;
static int swallowed;
static FILE *trace;             /* --trace: what the hook sees */

/* Log a key event.  Letters and digits typed by hand are not written down;
   injected ones are, since another program sending keys is what is looked
   for.  */
static void trace_key(WPARAM wp, const KBDLLHOOKSTRUCT *k, const char *what)
{
    int inj = (k->flags & LLKHF_INJECTED) != 0;
    int win = GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0;
    int typed = !inj && !win && ((k->vkCode >= '0' && k->vkCode <= '9')
                                 || (k->vkCode >= 'A' && k->vkCode <= 'Z'));
    if (!trace) return;
    fprintf(trace, "%10lu %-6s vk=%02lx scan=%02lx flags=%02lx%s%s %s\n",
            (unsigned long)k->time,
            wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN ? "down" : "up",
            typed ? 0UL : (unsigned long)k->vkCode,
            typed ? 0UL : (unsigned long)k->scanCode, (unsigned long)k->flags,
            inj ? " INJECTED" : "", typed ? " (typed key, not recorded)" : "", what);
    fflush(trace);
}           /* a PrintScr down we took; take its up too */

/* Messages go to the console or pipe that started us, if there is one.  */
static void say(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    DWORD n;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (!h || h == INVALID_HANDLE_VALUE) {
        AttachConsole(ATTACH_PARENT_PROCESS);
        h = GetStdHandle(STD_ERROR_HANDLE);
    }
    if (h && h != INVALID_HANDLE_VALUE)
        WriteFile(h, buf, (DWORD)strlen(buf), &n, NULL);
}

/* ---- taking a shot -------------------------------------------------- */

static int is_desktop(HWND h)
{
    wchar_t cls[64];
    if (!GetClassNameW(h, cls, 64)) return 1;
    return !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW");
}

static void snap(int windowmode)
{
    image_t img;
    RECT where;
    SYSTEMTIME now;
    HWND fg = GetForegroundWindow();
    int ok = 0;

    if (overlay_active()) return;
    GetLocalTime(&now);
    memset(&img, 0, sizeof img);
    if (windowmode && fg && !is_desktop(fg))
        ok = capture_window(GetAncestor(fg, GA_ROOT), &img, &where);
    if (!ok) {
        windowmode = 0;
        ok = capture_screen(&img, &where);
    }
    if (!ok || !overlay_open(&img, windowmode, &where, &now))
        MessageBeep(MB_ICONERROR);
}

/* Before Windows sees a Win key released alone (which opens Start), send
   a key that does nothing, as AutoHotkey does.  */
static void mask_win(void)
{
    INPUT in[2];
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = 0xE8;         /* unassigned */
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof in[0]);
}

/* The low-level hook sees keys before Explorer and before any hot key.
   Two things are taken:
   - PrintScr and Shift+PrintScr (Alt, Ctrl and Win with it are left alone);
   - Win+Shift+S, which is what the PrtSc key of some keyboards (Lenovo
     laptops among them) sends by itself, in one burst: Win, Shift, S.
     If Shift was already held when the Win key went down, the person is
     holding Shift with that key: the window snap.  */
static int shift_before_win;
static int swallowed_s;

static LRESULT CALLBACK kbd_hook(int code, WPARAM wp, LPARAM lp)
{
    KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lp;
    if (code != HC_ACTION)
        return CallNextHookEx(hook, code, wp, lp);
    trace_key(wp, k, k->vkCode == VK_SNAPSHOT ? "<- PrintScr" : "");
    if (k->flags & LLKHF_INJECTED)
        return CallNextHookEx(hook, code, wp, lp);

    int down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
    int shift = GetAsyncKeyState(VK_SHIFT) < 0;
    int win = GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0;
    int ctrl = GetAsyncKeyState(VK_CONTROL) < 0;
    int alt = (k->flags & LLKHF_ALTDOWN) != 0;

    switch (k->vkCode) {
    case VK_LWIN:
    case VK_RWIN:
        if (down && !win) shift_before_win = shift;
        break;
    case 'S':
        if (down && win && shift && !ctrl && !alt) {
            if (!swallowed_s)
                PostMessageW(main_hwnd, WM_SNAP, shift_before_win, 0);
            swallowed_s = 1;
            mask_win();
            return 1;
        }
        if (!down && swallowed_s) {
            swallowed_s = 0;
            return 1;
        }
        break;
    case VK_SNAPSHOT:
        if (down && !alt && !win && !ctrl) {
            if (!swallowed)
                PostMessageW(main_hwnd, WM_SNAP, shift, 0);
            swallowed = 1;
            return 1;
        }
        if (!down && swallowed) {
            swallowed = 0;
            return 1;
        }
        break;
    }
    return CallNextHookEx(hook, code, wp, lp);
}

static void tray_add(void)
{
    memset(&nid, 0, sizeof nid);
    nid.cbSize = sizeof nid;
    nid.hWnd = main_hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAY;
    nid.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1));
    if (!nid.hIcon) nid.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wcscpy(nid.szTip, L"snip: PrintScr, Shift+PrintScr");
    Shell_NotifyIconW(NIM_ADD, &nid);
}

static LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_STATUS:
        return hook ? 1 : 0;
    case WM_SNAP:
        if (trace) { fprintf(trace, "snap %s\n", wp ? "window" : "screen"); fflush(trace); }
        snap((int)wp);
        return 0;
    case WM_TRAY:
        if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) {
            POINT p;
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, ID_EXIT, L"Exit snip");
            GetCursorPos(&p);
            SetForegroundWindow(hwnd);
            TrackPopupMenu(m, TPM_RIGHTBUTTON, p.x, p.y, 0, hwnd, NULL);
            DestroyMenu(m);
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_EXIT) DestroyWindow(hwnd);
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE, &nid);
        PostQuitMessage(0);
        return 0;
    }
    if (msg == taskbar_created && taskbar_created) {
        /* Explorer restarted: hook again, so that snip still sees
           PrintScr before Explorer does.  */
        if (hook) UnhookWindowsHookEx(hook);
        hook = SetWindowsHookExW(WH_KEYBOARD_LL, kbd_hook, GetModuleHandleW(NULL), 0);
        tray_add();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int run(HINSTANCE inst)
{
    WNDCLASSW wc;
    MSG m;
    HANDLE mutex = CreateMutexW(NULL, TRUE, L"Local\\snip-single-instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = main_proc;
    wc.hInstance = inst;
    wc.lpszClassName = main_class;
    RegisterClassW(&wc);
    main_hwnd = CreateWindowExW(0, main_class, L"snip", 0, 0, 0, 0, 0,
                                NULL, NULL, inst, NULL);
    if (!main_hwnd) return 1;
    taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    hook = SetWindowsHookExW(WH_KEYBOARD_LL, kbd_hook, inst, 0);
    if (!hook) {
        MessageBoxW(NULL, L"Could not hook the keyboard.", L"snip", MB_ICONERROR);
        return 1;
    }
    if (trace) { fprintf(trace, "hook installed\n"); fflush(trace); }
    tray_add();
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    UnhookWindowsHookEx(hook);
    CloseHandle(mutex);
    return 0;
}

/* ---- install and uninstall ------------------------------------------ */

/* Read a DWORD; 1 if present, 0 if absent.  */
static int get_dword(HKEY root, const wchar_t *key, const wchar_t *name, DWORD *v)
{
    DWORD n = sizeof *v, type;
    HKEY k;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &k) != ERROR_SUCCESS) return 0;
    LONG r = RegQueryValueExW(k, name, NULL, &type, (BYTE *)v, &n);
    RegCloseKey(k);
    return r == ERROR_SUCCESS && type == REG_DWORD;
}

static int set_value(const wchar_t *key, const wchar_t *name, DWORD type,
                     const void *data, DWORD size)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_WRITE,
                        NULL, &k, NULL) != ERROR_SUCCESS) return 0;
    LONG r = RegSetValueExW(k, name, 0, type, data, size);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

static void del_value(const wchar_t *key, const wchar_t *name)
{
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_WRITE, &k) == ERROR_SUCCESS) {
        RegDeleteValueW(k, name);
        RegCloseKey(k);
    }
}

static void describe_setting(const char *what)
{
    DWORD v;
    if (get_dword(HKEY_CURRENT_USER, kbd_key, kbd_value, &v))
        say("%s: PrintScreenKeyForSnippingEnabled = %lu\n", what, (unsigned long)v);
    else
        say("%s: PrintScreenKeyForSnippingEnabled is not set (Windows default)\n", what);
}

/* Ask a running snip to exit, and wait for it so its file is free.  */
static void quit_running(void)
{
    HWND h = FindWindowW(main_class, NULL);
    DWORD pid = 0;
    if (!h) return;
    GetWindowThreadProcessId(h, &pid);
    HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
    PostMessageW(h, WM_CLOSE, 0, 0);
    if (proc) {
        WaitForSingleObject(proc, 5000);
        CloseHandle(proc);
    }
}

/* By default install changes nothing of the screenshot program that was
   there before: snip takes the key with its hook while it runs, and the
   old program has it again when snip stops.  With TAKE_SETTING it also
   turns off Windows' "PrintScr opens screen snipping".  The original state
   is then recorded first, as a string ("absent" or the old number), and
   only by the first install, so that a second install cannot overwrite
   the true original with snip's own 0.  */
static int install(int take_setting)
{
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 4], saved[32];
    DWORD v, n = sizeof saved, type;
    HKEY k;
    int have_saved = 0;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, own_key, 0, KEY_READ, &k) == ERROR_SUCCESS) {
        have_saved = RegQueryValueExW(k, saved_value, NULL, &type, (BYTE *)saved, &n)
                     == ERROR_SUCCESS;
        RegCloseKey(k);
    }
    describe_setting("before");
    if (take_setting && !have_saved) {
        if (get_dword(HKEY_CURRENT_USER, kbd_key, kbd_value, &v))
            swprintf(saved, 32, L"%lu", (unsigned long)v);
        else
            wcscpy(saved, L"absent");
        if (!set_value(own_key, saved_value, REG_SZ, saved,
                       (DWORD)(wcslen(saved) + 1) * sizeof(wchar_t))) {
            say("could not record the original setting; nothing changed\n");
            return 1;
        }
        say("recorded the original setting: %ls\n", saved);
    }
    v = 0;
    if (take_setting && !set_value(kbd_key, kbd_value, REG_DWORD, &v, sizeof v)) {
        say("could not turn off PrintScr for the snipping tool\n");
        return 1;
    }
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    swprintf(cmd, MAX_PATH + 4, L"\"%ls\"", exe);
    if (!set_value(run_key, L"snip", REG_SZ, cmd,
                   (DWORD)(wcslen(cmd) + 1) * sizeof(wchar_t))) {
        say("could not add snip to the programs run at sign-in\n");
        return 1;
    }
    describe_setting("after");
    say("snip starts at sign-in; starting it now\n");
    ShellExecuteW(NULL, L"open", exe, NULL, NULL, SW_SHOWNORMAL);
    return 0;
}

static int uninstall(void)
{
    wchar_t saved[32];
    DWORD n = sizeof saved, type;
    HKEY k;
    int have_saved = 0;

    quit_running();
    del_value(run_key, L"snip");
    if (RegOpenKeyExW(HKEY_CURRENT_USER, own_key, 0, KEY_READ, &k) == ERROR_SUCCESS) {
        have_saved = RegQueryValueExW(k, saved_value, NULL, &type, (BYTE *)saved, &n)
                     == ERROR_SUCCESS && type == REG_SZ;
        RegCloseKey(k);
    }
    describe_setting("before");
    if (!have_saved) {
        say("snip never changed the PrintScr setting; left as it is\n");
    } else {
        if (!wcscmp(saved, L"absent")) {
            del_value(kbd_key, kbd_value);
        } else {
            DWORD v = wcstoul(saved, NULL, 10);
            set_value(kbd_key, kbd_value, REG_DWORD, &v, sizeof v);
        }
        RegDeleteKeyW(HKEY_CURRENT_USER, own_key);
        say("restored the original setting: %ls\n", saved);
    }
    describe_setting("after");
    return 0;
}

/* Report who has PrintScr now, changing nothing.  */
static int probe(void)
{
    describe_setting("now");
    HWND h = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
    for (int i = 0; i < 2; i++) {
        UINT mod = i ? MOD_SHIFT : 0;
        if (RegisterHotKey(h, 1 + i, mod | MOD_NOREPEAT, VK_SNAPSHOT)) {
            say("%sPrintScr: no other program has it as a hot key\n", i ? "Shift+" : "");
            UnregisterHotKey(h, 1 + i);
        } else {
            say("%sPrintScr: already a hot key of another program (error %lu)\n",
                i ? "Shift+" : "", (unsigned long)GetLastError());
        }
    }
    DestroyWindow(h);
    HWND m = FindWindowW(main_class, NULL);
    DWORD_PTR live = 0;
    if (!m) {
        say("snip is not running\n");
        return 2;
    }
    if (!SendMessageTimeoutW(m, WM_STATUS, 0, 0, SMTO_ABORTIFHUNG, 3000, &live)) {
        say("snip is running but does not answer\n");
        return 3;
    }
    say("snip is running; its keyboard hook is %s\n", live ? "live: PrtSc is connected" : "NOT installed");
    return live ? 0 : 4;
}

static int selftest(const wchar_t *path)
{
    image_t img;
    RECT where;
    memset(&img, 0, sizeof img);
    if (!capture_screen(&img, &where)) { say("capture failed\n"); return 1; }
    int ok = save_png(&img, 0, 0, img.w, img.h, path);
    say("%dx%d %s\n", img.w, img.h, ok ? "saved" : "NOT saved");
    image_free(&img);
    return !ok;
}

static void usage(void)
{
    say("usage: snip [--install [--disable-snip-key] | --uninstall | --quit | --probe |\n"
        "                --trace LOG | --selftest FILE.png | --version | --help]\n"
        "With no option, runs in the background: PrintScr captures the screen,\n"
        "Shift+PrintScr the current window, and both open the cropper.\n");
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    int argc;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    (void)prev; (void)cmdline; (void)show;

    if (argc < 2) return run(inst);
    if (!wcscmp(argv[1], L"--trace") && argc > 2) {
        trace = _wfopen(argv[2], L"w");
        if (!trace) return 1;
        return run(inst);
    }
    if (!wcscmp(argv[1], L"--install"))
        return install(argc > 2 && !wcscmp(argv[2], L"--disable-snip-key"));
    if (!wcscmp(argv[1], L"--uninstall")) return uninstall();
    if (!wcscmp(argv[1], L"--quit")) { quit_running(); return 0; }
    if (!wcscmp(argv[1], L"--probe")) return probe();
    if (!wcscmp(argv[1], L"--selftest") && argc > 2) return selftest(argv[2]);
    if (!wcscmp(argv[1], L"--version")) { say("snip %s\n", SNIP_VERSION); return 0; }
    usage();
    return wcscmp(argv[1], L"--help") != 0;
}
