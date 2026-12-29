/* The window, the clock, the keyboard and the test mode. The main thread owns the window and draws the picture;
 * a second one runs the menu and the games, a third one feeds the sound card (sound.c). */
#include "basic.h"
#include "host.h"
#include "menu.h"
#include "font_cga.h"
#include "screen.h"
#include "sound.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>

Settings settings = { 1, 60, 0, 0, L"" };

static HWND window;
static DWORD worker_id;
static volatile LONG closing, leave_game;
static const char *volatile message;

/* ---- test mode: no window, no waiting; the keys come from the command line, the pictures go to files ---- */

static struct {
    int on;
    const char *keys;
    double key_time, end, every, shot_time;
    wchar_t shots[1024];
    int shot;
    FILE *log;
} test;

static uint32_t view[VIEW_W * VIEW_H];

static void draw_message(uint32_t *out)
{
    const char *s = message;
    if (!s) return;
    int x0 = (VIEW_W - (int)strlen(s) * 8) / 2;
    for (int i = 0; s[i]; i++)
        for (int y = 0; y < 10; y++)
            for (int x = 0; x < 8; x++)
                out[(VIEW_H - 10 + y) * VIEW_W + x0 + i * 8 + x] =
                    y > 0 && y < 9 && font_cga[(uint8_t)s[i]][y - 1] & (0x80 >> x) ? 0xFFFFFF : 0x0000AA;
}

static void test_shot(double now)
{
    wchar_t path[1100];
    int size = VIEW_W * VIEW_H * 4;
    BITMAPFILEHEADER f = { 0x4D42, sizeof f + sizeof(BITMAPINFOHEADER) + size, 0, 0, sizeof f + sizeof(BITMAPINFOHEADER) };
    BITMAPINFOHEADER b = { sizeof b, VIEW_W, -VIEW_H, 1, 32, BI_RGB, size, 0, 0, 0, 0 };
    screen_render(view, now, 1);
    draw_message(view);
    swprintf(path, 1100, L"%ls\\%04d.bmp", test.shots, test.shot++);
    FILE *o = _wfopen(path, L"wb");
    if (!o) return;
    fwrite(&f, sizeof f, 1, o);
    fwrite(&b, sizeof b, 1, o);
    fwrite(view, 1, (size_t)size, o);
    fclose(o);
}

/* "0.5:F1,1:A,0.2:ENTER": each key after a delay in seconds. */
static int test_key(void)
{
    static const struct { const char *name; int code; } names[] = {
        { "ENTER", 0x1C0D }, { "ESC", 0x011B }, { "SPACE", 0x3920 }, { "BACK", 0x0E08 }, { "COMMA", 0x332C }, { "UP", 0x4800 },
        { "DOWN", 0x5000 }, { "LEFT", 0x4B00 }, { "RIGHT", 0x4D00 },
        { "F10", 0x4400 }, { "F1", 0x3B00 }, { "F2", 0x3C00 }, { "F3", 0x3D00 }, { "F4", 0x3E00 }, { "F5", 0x3F00 },
        { "F6", 0x4000 }, { "F7", 0x4100 }, { "F8", 0x4200 }, { "F9", 0x4300 },
    };
    static int ready;
    if (!test.keys || !*test.keys) return -1;
    if (!ready) { char *e; test.key_time += strtod(test.keys, &e); test.keys = *e ? e + 1 : e; ready = 1; }
    if (host_time() < test.key_time) return -1;
    ready = 0;
    int code = (uint8_t)*test.keys, n = 1;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        if (!strncmp(test.keys, names[i].name, strlen(names[i].name))) { code = names[i].code; n = (int)strlen(names[i].name); break; }
    test.keys += n;
    if (*test.keys == ',') test.keys++;
    test.key_time = host_time();
    return code;
}

void host_log(const char *format, ...)
{
    va_list a;
    if (!test.log) return;
    fprintf(test.log, "%9.3f ", host_time());
    va_start(a, format);
    vfprintf(test.log, format, a);
    va_end(a);
    fputc('\n', test.log);
    fflush(test.log);
}

/* ---- clock ---- */

static double work;       /* time reached by the game, in seconds */
static double pending;    /* work not yet waited for */
static double day_start;
static char date[16];
static HANDLE timer;

static double real_time(void)
{
    static LARGE_INTEGER start, frequency;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!frequency.QuadPart) { QueryPerformanceFrequency(&frequency); start = now; }
    return (double)(now.QuadPart - start.QuadPart) / (double)frequency.QuadPart;
}

/* The game runs on its own clock, at most 50 ms behind the real one and never ahead of it. */
double host_time(void)
{
    return test.on || GetCurrentThreadId() == worker_id ? work + pending : real_time();
}

double host_day(void) { return day_start; }
const char *host_date(void) { return date; }

static void pass(double seconds)
{
    pending += seconds;
    if (pending < 0.001) return;
    work += pending;
    pending = 0;
    if (test.on) {
        while (test.every > 0 && work >= test.shot_time) { test_shot(test.shot_time); test.shot_time += test.every; }
        return;
    }
    double ahead = work - real_time();
    if (ahead < -0.05) work = real_time();
    else if (ahead > 0.0005) {
        LARGE_INTEGER t;
        t.QuadPart = -(LONGLONG)(ahead * 1e7);
        if (timer && SetWaitableTimer(timer, &t, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, 1000);
        else Sleep((DWORD)(ahead * 1000 + 0.5));
    }
}

void host_cost(double microseconds) { pass(microseconds / settings.speed * 1e-6); }
void host_wait(double seconds) { pass(seconds); }

/* ---- keyboard ---- */

static int queue[64], queue_first, queue_count;
static CRITICAL_SECTION queue_lock;

static void press(int code)
{
    EnterCriticalSection(&queue_lock);
    if (queue_count < 64) queue[(queue_first + queue_count++) % 64] = code;
    LeaveCriticalSection(&queue_lock);
}

int host_key(void)
{
    int code = -1;
    if (test.on) return test_key();
    if (!queue_count) return -1;
    EnterCriticalSection(&queue_lock);
    if (queue_count) { code = queue[queue_first]; queue_first = (queue_first + 1) % 64; queue_count--; }
    LeaveCriticalSection(&queue_lock);
    return code;
}

int host_leaving(void)
{
    if (test.on) return host_time() > test.end ? 2 : 0;
    if (closing) return 2;
    return InterlockedExchange(&leave_game, 0);
}

/* ---- settings ---- */

static void ini_path(wchar_t *path) { swprintf(path, 1100, L"%lsBasicGames.ini", settings.folder); }

static void settings_load(void)
{
    wchar_t path[1100];
    GetModuleFileNameW(NULL, settings.folder, 1000);
    wcsrchr(settings.folder, L'\\')[1] = 0;
    ini_path(path);
    int language = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ITALIAN;
    wchar_t text[16];
    GetPrivateProfileStringW(L"Settings", L"Language", L"auto", text, 16, path);
    settings.italian = !_wcsicmp(text, L"it") ? 1 : !_wcsicmp(text, L"en") ? 0 : language;
    int speed = GetPrivateProfileIntW(L"Settings", L"Speed", 100, path);
    settings.speed = (speed < 50 ? 50 : speed > 1000 ? 1000 : speed) / 100.0;
    int volume = GetPrivateProfileIntW(L"Settings", L"Volume", 60, path);
    settings.volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
    settings.fullscreen = GetPrivateProfileIntW(L"Settings", L"Fullscreen", 0, path) != 0;
}

static void settings_save(void)
{
    wchar_t path[1100], text[16];
    ini_path(path);
    WritePrivateProfileStringW(L"Settings", L"Language", settings.italian ? L"it" : L"en", path);
    swprintf(text, 16, L"%d", (int)(settings.speed * 100 + 0.5));
    WritePrivateProfileStringW(L"Settings", L"Speed", text, path);
    swprintf(text, 16, L"%d", settings.volume);
    WritePrivateProfileStringW(L"Settings", L"Volume", text, path);
    WritePrivateProfileStringW(L"Settings", L"Fullscreen", settings.fullscreen ? L"1" : L"0", path);
}

/* ---- window ---- */

static HDC canvas_dc;
static HBITMAP canvas;
static uint32_t *canvas_bits;
static int canvas_w, canvas_h, left, top, pic_w, pic_h, redraw = 1;
static uint16_t *source_x;
static uint8_t *weight_x;
static uint32_t *row_a, *row_b;

static uint32_t mix(uint32_t a, uint32_t b, uint32_t w) /* w/256 of b */
{
    uint32_t rb = ((a & 0xFF00FF) * (256 - w) + (b & 0xFF00FF) * w) >> 8 & 0xFF00FF;
    uint32_t g = ((a & 0x00FF00) * (256 - w) + (b & 0x00FF00) * w) >> 8 & 0x00FF00;
    return rb | g;
}

/* Which source pixel a picture pixel shows, and how much of the following one: sharp pixels at any size. */
static int place(int i, int size, int source, int *weight)
{
    double from = (double)i * source / size, to = (double)(i + 1) * source / size, edge = floor(from) + 1;
    *weight = to > edge ? (int)((to - edge) / (to - from) * 256) : 0;
    int s = (int)from;
    if (s >= source - 1) { s = source - 1; *weight = 0; }
    return s;
}

static void resize(int w, int h)
{
    if (w < 1 || h < 1) return;
    BITMAPINFO b = { { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
    if (canvas) DeleteObject(canvas);
    canvas = CreateDIBSection(NULL, &b, DIB_RGB_COLORS, (void **)&canvas_bits, NULL, 0);
    SelectObject(canvas_dc, canvas);
    canvas_w = w; canvas_h = h;
    pic_w = w; pic_h = w * 3 / 4;
    if (pic_h > h) { pic_h = h; pic_w = h * 4 / 3; }
    left = (w - pic_w) / 2; top = (h - pic_h) / 2;
    source_x = realloc(source_x, (size_t)pic_w * 2);
    weight_x = realloc(weight_x, (size_t)pic_w);
    row_a = realloc(row_a, (size_t)pic_w * 4);
    row_b = realloc(row_b, (size_t)pic_w * 4);
    for (int x = 0; x < pic_w; x++) {
        int weight;
        source_x[x] = (uint16_t)place(x, pic_w, VIEW_W, &weight);
        weight_x[x] = (uint8_t)(weight > 255 ? 255 : weight);
    }
    redraw = 1;
}

static void widen(const uint32_t *source, uint32_t *out)
{
    for (int x = 0; x < pic_w; x++) {
        const uint32_t *s = source + source_x[x];
        out[x] = weight_x[x] && s[0] != s[1] ? mix(s[0], s[1], weight_x[x]) : s[0];
    }
}

static void paint(void) /* scales the picture into the canvas */
{
    int have_a = -1, have_b = -1;
    if (!canvas_bits) return;
    GdiFlush();
    for (int y = 0; y < pic_h; y++) {
        int weight, s = place(y, pic_h, VIEW_H, &weight);
        uint32_t *out = canvas_bits + (size_t)(top + y) * canvas_w + left;
        if (have_a != s) {
            if (have_b == s) { uint32_t *t = row_a; row_a = row_b; row_b = t; have_b = -1; }
            else widen(view + s * VIEW_W, row_a);
            have_a = s;
        }
        if (!weight) { memcpy(out, row_a, (size_t)pic_w * 4); continue; }
        if (have_b != s + 1) { widen(view + (s + 1) * VIEW_W, row_b); have_b = s + 1; }
        for (int x = 0; x < pic_w; x++) out[x] = row_a[x] == row_b[x] ? row_a[x] : mix(row_a[x], row_b[x], (uint32_t)weight);
    }
}

static void frame(void)
{
    static const char *shown;
    const char *m = message;
    if (IsIconic(window)) return;
    if (!screen_render(view, real_time(), redraw || m != shown)) return;
    shown = m;
    draw_message(view);
    if (redraw) { /* the bands beside the picture */
        for (int i = 0; i < canvas_w * canvas_h; i++) canvas_bits[i] = 0;
        redraw = 0;
    }
    paint();
    HDC dc = GetDC(window);
    BitBlt(dc, 0, 0, canvas_w, canvas_h, canvas_dc, 0, 0, SRCCOPY);
    ReleaseDC(window, dc);
}

static void set_fullscreen(int on)
{
    static WINDOWPLACEMENT place_before = { sizeof place_before };
    static int now;
    if (on == now) return;
    now = on;
    if (on) {
        MONITORINFO m = { sizeof m };
        GetWindowPlacement(window, &place_before);
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &m);
        SetWindowLongW(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(window, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left,
                     m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
        SetWindowLongW(window, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(window, &place_before);
        SetWindowPos(window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

#define WM_SETTINGS (WM_APP + 1)
#define WM_FINISHED (WM_APP + 2)

void host_settings_changed(void)
{
    if (test.on) return;
    settings_save();
    PostMessageW(window, WM_SETTINGS, 0, 0);
}

void host_message(const char *text) { message = text; }

static void toggle_fullscreen(void)
{
    settings.fullscreen = !settings.fullscreen;
    settings_save();
    set_fullscreen(settings.fullscreen);
}

static LRESULT CALLBACK window_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    int scan = (int)(lp >> 16) & 127;
    switch (m) {
    case WM_KEYDOWN:
        if (wp == VK_F11) { if (!(lp & 1 << 30)) toggle_fullscreen(); return 0; }
        if (wp == VK_F12 || wp == VK_CANCEL) { InterlockedExchange(&leave_game, 1); return 0; }
        if ((wp >= VK_F1 && wp <= VK_F10) || (wp >= VK_PRIOR && wp <= VK_DOWN) || wp == VK_INSERT || wp == VK_DELETE) press(scan << 8);
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN) { if (!(lp & 1 << 30)) toggle_fullscreen(); return 0; }
        if (wp == VK_F10) { press(scan << 8); return 0; }
        break;
    case WM_SYSCHAR: return 0;
    case WM_CHAR: {
        char c = 0;
        wchar_t u = (wchar_t)wp;
        if (WideCharToMultiByte(437, 0, &u, 1, &c, 1, NULL, NULL) == 1 && c && c != 3) press((uint8_t)c | scan << 8);
        return 0;
    }
    case WM_SIZE: if (wp != SIZE_MINIMIZED) resize(LOWORD(lp), HIWORD(lp)); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(w, NULL); redraw = 1; frame(); return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT && settings.fullscreen) { SetCursor(NULL); return TRUE; } break;
    case WM_SETTINGS: set_fullscreen(settings.fullscreen); return 0;
    case WM_CLOSE: InterlockedExchange(&closing, 1); return 0; /* the game stops first, then WM_FINISHED */
    case WM_FINISHED: DestroyWindow(w); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static DWORD WINAPI worker(void *unused)
{
    (void)unused;
    menu_run();
    PostMessageW(window, WM_FINISHED, 0, 0);
    return 0;
}

static int run_window(HINSTANCE instance)
{
    MSG msg;
    WNDCLASSW c = { 0 };
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    timeBeginPeriod(1);
    timer = CreateWaitableTimerExW(NULL, NULL, 2 /* high resolution */, TIMER_ALL_ACCESS);
    c.lpfnWndProc = window_proc;
    c.hInstance = instance;
    c.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    c.hCursor = LoadCursorW(NULL, IDC_ARROW);
    c.lpszClassName = L"BasicGames";
    RegisterClassW(&c);
    canvas_dc = CreateCompatibleDC(NULL);
    screen_reset();

    RECT area, size;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    int h = (area.bottom - area.top) * 3 / 4, w = h * 4 / 3;
    SetRect(&size, 0, 0, w, h);
    AdjustWindowRect(&size, WS_OVERLAPPEDWINDOW, FALSE);
    w = size.right - size.left; h = size.bottom - size.top;
    window = CreateWindowExW(0, c.lpszClassName, L"GW-BASIC Games", WS_OVERLAPPEDWINDOW, (area.left + area.right - w) / 2,
                             (area.top + area.bottom - h) / 2, w, h, NULL, NULL, instance, NULL);
    ShowWindow(window, SW_SHOWNORMAL);
    set_fullscreen(settings.fullscreen);
    sound_init(0);
    HANDLE thread = CreateThread(NULL, 8 << 20, worker, NULL, CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, &worker_id);
    ResumeThread(thread);
    for (;;) {
        MsgWaitForMultipleObjects(0, NULL, FALSE, 15, QS_ALLINPUT);
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { WaitForSingleObject(thread, 2000); sound_shutdown(); timeEndPeriod(1); return 0; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        frame();
    }
}

/* --test PROGRAM.BAS [--folder dir\] [--keys list] [--seconds n] [--shots dir] [--every s] [--log file] [--speed x] */
static int run_test(int count, wchar_t **a)
{
    static char keys[8192];
    char program[64] = "";
    wchar_t folder[1024];
    swprintf(folder, 1024, L"%lsgames\\", settings.folder);
    test.on = 1;
    test.end = 60;
    settings.speed = 1;
    settings.italian = 1;
    day_start = 36000;
    strcpy(date, "01-01-1985");
    for (int i = 1; i + 1 < count; i += 2) {
        const wchar_t *v = a[i + 1];
        if (!wcscmp(a[i], L"--test")) WideCharToMultiByte(CP_ACP, 0, v, -1, program, 64, NULL, NULL);
        else if (!wcscmp(a[i], L"--folder")) wcscpy(folder, v);
        else if (!wcscmp(a[i], L"--keys")) { WideCharToMultiByte(CP_ACP, 0, v, -1, keys, sizeof keys, NULL, NULL); test.keys = keys; }
        else if (!wcscmp(a[i], L"--seconds")) test.end = _wtof(v);
        else if (!wcscmp(a[i], L"--every")) test.every = _wtof(v);
        else if (!wcscmp(a[i], L"--speed")) settings.speed = _wtof(v);
        else if (!wcscmp(a[i], L"--shots")) wcscpy(test.shots, v);
        else if (!wcscmp(a[i], L"--log")) test.log = _wfopen(v, L"w");
    }
    sound_init(1);
    if (!strcmp(program, "MENU")) menu_run(); /* its games are those beside the exe */
    else {
        EndReason reason = basic_run(folder, program, menu_arrows(program));
        host_log("end: %s, cursor %d,%d", reason == END_NORMAL ? "normal" : reason == END_ERROR ? "error" : "left", screen_line(), screen_pos());
    }
    if (test.every > 0) test_shot(host_time());
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command, int show)
{
    SYSTEMTIME t;
    int count;
    (void)previous; (void)command; (void)show;
    wchar_t **a = CommandLineToArgvW(GetCommandLineW(), &count);
    InitializeCriticalSection(&queue_lock);
    settings_load();
    if (count > 2 && !wcscmp(a[1], L"--test")) return run_test(count, a);
    GetLocalTime(&t);
    snprintf(date, sizeof date, "%02d-%02d-%04d", t.wMonth, t.wDay, t.wYear);
    day_start = t.wHour * 3600 + t.wMinute * 60 + t.wSecond;
    real_time();
    return run_window(instance);
}
