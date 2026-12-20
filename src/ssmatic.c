/*
 * SSMatic - a tiny region screenshot tool for Windows.
 *
 * Press the hotkey, drag a rectangle, and the image is on the clipboard.
 * An optional second hotkey saves that image through the Windows "Save as" dialog.
 * Pure Win32, no C runtime, no dependencies.
 *
 * Copyright (c) 2026 yusozki - MIT License
 */
#ifndef UNICODE
#define UNICODE
#endif
#define WINVER       0x0A00
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include "../res/resource.h"

#define APP_NAME          L"SSMatic"
#define MAIN_CLASS        L"SSMatic.Main"
#define OVERLAY_CLASS     L"SSMatic.Overlay"
#define WM_TRAY           (WM_APP + 1)
#define WM_REMOTE_CAPTURE (WM_APP + 2)
#define TIMER_CAPTURE     1

enum { CMD_CAPTURE = 100, CMD_SETTINGS, CMD_STARTUP, CMD_EXIT, CMD_SAVE };

static const WCHAR RUN_KEY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR CFG_KEY[] = L"Software\\SSMatic";

/* ------------------------------------------------------------------ */
/* Minimal libc: the compiler may emit calls to these.                 */
/* ------------------------------------------------------------------ */
void *memset(void *dst, int c, size_t n)
{
    unsigned char *d = dst;
    while (n--) *d++ = (unsigned char)c;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    while (n--) *d++ = *s++;
    return dst;
}

static BOOL StrEq(const WCHAR *a, const WCHAR *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */
static HINSTANCE g_inst;
static HWND      g_main, g_overlay;
static HICON     g_icon;
static UINT      g_taskbarCreated;
static BOOL      g_tr;                  /* Turkish UI */

static HFONT     g_font;
static HBRUSH    g_accent, g_labelBg;
static int       g_pad, g_border;

/* capture session */
static int       g_vx, g_vy, g_vw, g_vh;
static HDC       g_memBright, g_memDim;
static HBITMAP   g_bmpBright, g_bmpDim, g_oldBright, g_oldDim;
static DWORD    *g_pixBright;
static BOOL      g_dragging, g_hasSel;
static POINT     g_anchor, g_cur;
static RECT      g_decor;

#define TXT(en, tr) (g_tr ? (tr) : (en))

/* Global hotkeys; the index + 1 is the RegisterHotKey id. */
enum { HK_CAPTURE, HK_SAVE, HK_COUNT };
typedef struct {
    UINT  mods, vk;                     /* vk == 0: turned off */
    BOOL  registered;
    WCHAR text[64];
} Hotkey;
static Hotkey    g_hk[HK_COUNT];

/* ------------------------------------------------------------------ */
/* Hotkey parsing: "printscreen", "ctrl+shift+s", "alt+f1", ...        */
/* ------------------------------------------------------------------ */
typedef struct { const WCHAR *name, *label; UINT vk; } KeyName;

static const KeyName g_keyNames[] = {
    { L"PRINTSCREEN", L"PrintScreen", VK_SNAPSHOT },
    { L"PRTSC",       L"PrintScreen", VK_SNAPSHOT },
    { L"PRTSCN",      L"PrintScreen", VK_SNAPSHOT },
    { L"PRINT",       L"PrintScreen", VK_SNAPSHOT },
    { L"PAUSE",       L"Pause",       VK_PAUSE },
    { L"SCROLLLOCK",  L"ScrollLock",  VK_SCROLL },
    { L"INSERT",      L"Insert",      VK_INSERT },
    { L"INS",         L"Insert",      VK_INSERT },
    { L"DELETE",      L"Delete",      VK_DELETE },
    { L"DEL",         L"Delete",      VK_DELETE },
    { L"HOME",        L"Home",        VK_HOME },
    { L"END",         L"End",         VK_END },
    { L"PAGEUP",      L"PageUp",      VK_PRIOR },
    { L"PGUP",        L"PageUp",      VK_PRIOR },
    { L"PAGEDOWN",    L"PageDown",    VK_NEXT },
    { L"PGDN",        L"PageDown",    VK_NEXT },
    { L"SPACE",       L"Space",       VK_SPACE },
    { L"TAB",         L"Tab",         VK_TAB },
    { L"UP",          L"Up",          VK_UP },
    { L"DOWN",        L"Down",        VK_DOWN },
    { L"LEFT",        L"Left",        VK_LEFT },
    { L"RIGHT",       L"Right",       VK_RIGHT },
};

/* Display name of a supported key, or NULL if the key is not supported. */
static const WCHAR *KeyLabel(UINT vk, WCHAR *tmp)
{
    UINT i;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        tmp[0] = (WCHAR)vk;
        tmp[1] = 0;
        return tmp;
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        wsprintfW(tmp, L"F%d", (int)(vk - VK_F1 + 1));
        return tmp;
    }
    for (i = 0; i < ARRAYSIZE(g_keyNames); i++)
        if (g_keyNames[i].vk == vk) return g_keyNames[i].label;
    return NULL;
}

/* "Ctrl+Shift+S"; with vk == 0 only the modifiers ("Ctrl+Shift+"). */
static void HotkeyText(UINT mods, UINT vk, WCHAR *out)
{
    WCHAR tmp[16];
    const WCHAR *label;
    out[0] = 0;
    if (mods & MOD_CONTROL) lstrcatW(out, L"Ctrl+");
    if (mods & MOD_ALT)     lstrcatW(out, L"Alt+");
    if (mods & MOD_SHIFT)   lstrcatW(out, L"Shift+");
    if (mods & MOD_WIN)     lstrcatW(out, L"Win+");
    if (vk && (label = KeyLabel(vk, tmp)) != NULL) lstrcatW(out, label);
}

static BOOL ParseHotkey(const WCHAR *spec, UINT *outMods, UINT *outVk)
{
    WCHAR buf[64], *p;
    UINT mods = 0, vk = 0, i;

    if (lstrlenW(spec) >= (int)ARRAYSIZE(buf)) return FALSE;
    for (i = 0; (buf[i] = spec[i]) != 0; i++)              /* ASCII upper-case */
        if (buf[i] >= L'a' && buf[i] <= L'z') buf[i] -= 32;

    p = buf;
    for (;;) {
        WCHAR *tok = p, *end;
        BOOL last;

        while (*p && *p != L'+') p++;
        last = (*p == 0);
        end = p;
        *p = 0;
        while (*tok == L' ' || *tok == L'\t') tok++;
        while (end > tok && (end[-1] == L' ' || end[-1] == L'\t')) *--end = 0;
        if (!*tok) return FALSE;

        if (StrEq(tok, L"CTRL") || StrEq(tok, L"CONTROL")) mods |= MOD_CONTROL;
        else if (StrEq(tok, L"ALT"))                       mods |= MOD_ALT;
        else if (StrEq(tok, L"SHIFT"))                     mods |= MOD_SHIFT;
        else if (StrEq(tok, L"WIN") || StrEq(tok, L"WINDOWS")) mods |= MOD_WIN;
        else if (vk) return FALSE;                         /* only one key */
        else if (!tok[1] && ((tok[0] >= L'A' && tok[0] <= L'Z') ||
                             (tok[0] >= L'0' && tok[0] <= L'9'))) {
            vk = tok[0];
        } else if (tok[0] == L'F' && tok[1] >= L'0' && tok[1] <= L'9' &&
                   (!tok[2] || (tok[2] >= L'0' && tok[2] <= L'9' && !tok[3]))) {
            int n = tok[1] - L'0';
            if (tok[2]) n = n * 10 + (tok[2] - L'0');
            if (n < 1 || n > 24) return FALSE;
            vk = VK_F1 + n - 1;
        } else {
            for (i = 0; i < ARRAYSIZE(g_keyNames); i++)
                if (StrEq(tok, g_keyNames[i].name)) break;
            if (i == ARRAYSIZE(g_keyNames)) return FALSE;
            vk = g_keyNames[i].vk;
        }
        if (last) break;
        p++;
    }
    if (!vk) return FALSE;
    *outMods = mods;
    *outVk = vk;
    return TRUE;
}

/* Saved hotkeys (HKCU\Software\SSMatic); an empty string means "off". */
static const WCHAR *const HK_VALUE[HK_COUNT]   = { L"Hotkey", L"SaveHotkey" };
static const WCHAR *const HK_DEFAULT[HK_COUNT] = { L"PrintScreen", L"Ctrl+PrintScreen" };

static void SetHotkey(int i, UINT mods, UINT vk)
{
    g_hk[i].mods = mods;
    g_hk[i].vk = vk;
    HotkeyText(mods, vk, g_hk[i].text);
}

static void LoadHotkey(int i)
{
    WCHAR buf[64];
    DWORD type = 0, size = sizeof(buf) - sizeof(WCHAR);
    UINT mods = 0, vk = 0;
    LSTATUS r = ERROR_FILE_NOT_FOUND;
    HKEY k;

    memset(buf, 0, sizeof(buf));
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, CFG_KEY, 0, KEY_QUERY_VALUE, &k)) {
        r = RegQueryValueExW(k, HK_VALUE[i], NULL, &type, (BYTE *)buf, &size);
        RegCloseKey(k);
    }
    if (r == ERROR_SUCCESS && type == REG_SZ) {
        if (i == HK_SAVE && !buf[0]) { SetHotkey(i, 0, 0); return; }
        if (ParseHotkey(buf, &mods, &vk)) { SetHotkey(i, mods, vk); return; }
    }
    ParseHotkey(HK_DEFAULT[i], &mods, &vk);
    SetHotkey(i, mods, vk);
}

static void StoreHotkey(int i)
{
    const WCHAR *t = g_hk[i].vk ? g_hk[i].text : L"";
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, CFG_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL))
        return;
    RegSetValueExW(k, HK_VALUE[i], 0, REG_SZ, (const BYTE *)t,
                   (DWORD)(lstrlenW(t) + 1) * sizeof(WCHAR));
    RegCloseKey(k);
}

static void UnregisterHotkeys(void)
{
    int i;
    for (i = 0; i < HK_COUNT; i++) {
        if (g_hk[i].registered) UnregisterHotKey(g_main, i + 1);
        g_hk[i].registered = FALSE;
    }
}

/* Returns the index of the first hotkey that is taken, or -1. */
static int RegisterHotkeys(void)
{
    int i, failed = -1;
    for (i = 0; i < HK_COUNT; i++) {
        if (!g_hk[i].vk || g_hk[i].registered) continue;
        g_hk[i].registered = RegisterHotKey(g_main, i + 1, g_hk[i].mods | MOD_NOREPEAT, g_hk[i].vk);
        if (!g_hk[i].registered && failed < 0) failed = i;
    }
    return failed;
}

static const WCHAR *GetArgs(void)
{
    const WCHAR *p = GetCommandLineW();
    if (*p == L'"') {
        p++;
        while (*p && *p != L'"') p++;
        if (*p) p++;
    } else {
        while (*p && *p != L' ' && *p != L'\t') p++;
    }
    while (*p == L' ' || *p == L'\t') p++;
    return p;
}

/* ------------------------------------------------------------------ */
/* Start with Windows (HKCU Run key)                                   */
/* ------------------------------------------------------------------ */
static BOOL StartupEnabled(void)
{
    HKEY k;
    LSTATUS r;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_QUERY_VALUE, &k)) return FALSE;
    r = RegQueryValueExW(k, APP_NAME, NULL, NULL, NULL, NULL);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

static void SetStartup(BOOL on)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL))
        return;
    if (on) {
        WCHAR path[MAX_PATH], cmd[MAX_PATH + 8];
        GetModuleFileNameW(NULL, path, MAX_PATH);
        wsprintfW(cmd, L"\"%s\"", path);
        RegSetValueExW(k, APP_NAME, 0, REG_SZ, (const BYTE *)cmd,
                       (DWORD)(lstrlenW(cmd) + 1) * sizeof(WCHAR));
    } else {
        RegDeleteValueW(k, APP_NAME);
    }
    RegCloseKey(k);
}

/* ------------------------------------------------------------------ */
/* Clipboard                                                           */
/* ------------------------------------------------------------------ */
static BOOL CopyToClipboard(const RECT *s)
{
    int w = s->right - s->left, h = s->bottom - s->top, x, y, tries;
    int stride = (w * 3 + 3) & ~3;
    SIZE_T size = sizeof(BITMAPINFOHEADER) + (SIZE_T)stride * h;
    HGLOBAL mem;
    BITMAPINFOHEADER *bh;
    BYTE *dst;
    BOOL ok = FALSE;

    if (w <= 0 || h <= 0) return FALSE;
    mem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
    if (!mem) return FALSE;

    bh = GlobalLock(mem);
    bh->biSize = sizeof(*bh);
    bh->biWidth = w;
    bh->biHeight = h;                       /* bottom-up */
    bh->biPlanes = 1;
    bh->biBitCount = 24;
    bh->biCompression = BI_RGB;
    bh->biSizeImage = (DWORD)stride * h;
    dst = (BYTE *)(bh + 1);
    for (y = 0; y < h; y++) {
        const DWORD *src = g_pixBright + (SIZE_T)(s->top + h - 1 - y) * g_vw + s->left;
        BYTE *d = dst + (SIZE_T)y * stride;
        for (x = 0; x < w; x++) {
            DWORD px = src[x];
            d[0] = (BYTE)px;
            d[1] = (BYTE)(px >> 8);
            d[2] = (BYTE)(px >> 16);
            d += 3;
        }
    }
    GlobalUnlock(mem);

    for (tries = 0; tries < 10; tries++) {     /* another app may hold it */
        if (OpenClipboard(g_main)) {
            EmptyClipboard();
            ok = SetClipboardData(CF_DIB, mem) != NULL;
            CloseClipboard();
            break;
        }
        Sleep(20);
    }
    if (!ok) GlobalFree(mem);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Capture session                                                     */
/* ------------------------------------------------------------------ */
static void EndCapture(void)
{
    HWND h = g_overlay;
    if (!h) return;
    g_overlay = NULL;
    g_dragging = g_hasSel = FALSE;
    if (GetCapture() == h) ReleaseCapture();
    DestroyWindow(h);

    if (g_memBright) { SelectObject(g_memBright, g_oldBright); DeleteDC(g_memBright); }
    if (g_memDim)    { SelectObject(g_memDim, g_oldDim);       DeleteDC(g_memDim); }
    if (g_bmpBright) DeleteObject(g_bmpBright);
    if (g_bmpDim)    DeleteObject(g_bmpDim);
    g_memBright = g_memDim = NULL;
    g_bmpBright = g_bmpDim = NULL;
    g_pixBright = NULL;

    /* give the screen-sized buffers back to the system right away */
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

static void StartCapture(void)
{
    BITMAPINFO bi;
    DWORD *pixDim = NULL;
    SIZE_T i, n;
    HDC scr;

    if (g_overlay) return;

    g_vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    g_vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    g_vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    g_vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = g_vw;
    bi.bmiHeader.biHeight = -g_vh;          /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    scr = GetDC(NULL);
    g_bmpBright = CreateDIBSection(scr, &bi, DIB_RGB_COLORS, (void **)&g_pixBright, NULL, 0);
    g_bmpDim    = CreateDIBSection(scr, &bi, DIB_RGB_COLORS, (void **)&pixDim, NULL, 0);
    g_memBright = CreateCompatibleDC(scr);
    g_memDim    = CreateCompatibleDC(scr);
    if (!g_bmpBright || !g_bmpDim || !g_memBright || !g_memDim) {
        ReleaseDC(NULL, scr);
        g_overlay = (HWND)1;                /* let EndCapture clean up */
        EndCapture();
        return;
    }
    g_oldBright = SelectObject(g_memBright, g_bmpBright);
    g_oldDim    = SelectObject(g_memDim, g_bmpDim);
    BitBlt(g_memBright, 0, 0, g_vw, g_vh, scr, g_vx, g_vy, SRCCOPY | CAPTUREBLT);
    ReleaseDC(NULL, scr);
    GdiFlush();

    n = (SIZE_T)g_vw * g_vh;                /* darkened copy for the backdrop */
    for (i = 0; i < n; i++) pixDim[i] = (g_pixBright[i] >> 1) & 0x007F7F7F;
    SelectObject(g_memDim, g_font);         /* used to measure the size label */

    g_dragging = g_hasSel = FALSE;
    SetRectEmpty(&g_decor);
    g_overlay = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, OVERLAY_CLASS, APP_NAME,
                                WS_POPUP, g_vx, g_vy, g_vw, g_vh, NULL, NULL, g_inst, NULL);
    if (!g_overlay) {
        g_overlay = (HWND)1;
        EndCapture();
        return;
    }
    ShowWindow(g_overlay, SW_SHOW);
    SetForegroundWindow(g_overlay);
    UpdateWindow(g_overlay);
}

static RECT SelRect(void)
{
    RECT r;
    r.left   = min(g_anchor.x, g_cur.x);
    r.right  = max(g_anchor.x, g_cur.x);
    r.top    = min(g_anchor.y, g_cur.y);
    r.bottom = max(g_anchor.y, g_cur.y);
    return r;
}

static int LabelRect(const RECT *s, RECT *out, WCHAR *txt)
{
    SIZE sz;
    int len, w, h, x, y;

    len = wsprintfW(txt, L"%d \x00D7 %d", s->right - s->left, s->bottom - s->top);
    GetTextExtentPoint32W(g_memDim, txt, len, &sz);
    w = sz.cx + 2 * g_pad;
    h = sz.cy + g_pad;
    x = s->left;
    y = s->top - h - g_pad;
    if (y < 0) y = s->top + g_pad;
    if (x + w > g_vw) x = g_vw - w;
    if (x < 0) x = 0;
    SetRect(out, x, y, x + w, y + h);
    return len;
}

static void DecorRect(const RECT *s, RECT *out)
{
    RECT l;
    WCHAR t[32];
    *out = *s;
    InflateRect(out, g_border + 1, g_border + 1);
    LabelRect(s, &l, t);
    UnionRect(out, out, &l);
}

static void InvalidateSelection(void)
{
    RECT d, s;
    InvalidateRect(g_overlay, &g_decor, FALSE);
    if (g_hasSel) {
        s = SelRect();
        DecorRect(&s, &d);
        InvalidateRect(g_overlay, &d, FALSE);
        g_decor = d;
    } else {
        SetRectEmpty(&g_decor);
    }
}

static void PaintOverlay(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT r = ps.rcPaint;
    int w = r.right - r.left, h = r.bottom - r.top;

    if (w > 0 && h > 0) {
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
        HGDIOBJ old = SelectObject(mem, bmp);

        SetViewportOrgEx(mem, -r.left, -r.top, NULL);   /* draw in window coords */
        BitBlt(mem, r.left, r.top, w, h, g_memDim, r.left, r.top, SRCCOPY);
        if (g_hasSel) {
            RECT s = SelRect(), x = s, l;
            WCHAR t[32];
            int i, len;

            if (IntersectRect(&x, &s, &r))
                BitBlt(mem, x.left, x.top, x.right - x.left, x.bottom - x.top,
                       g_memBright, x.left, x.top, SRCCOPY);
            for (i = 1; i <= g_border; i++) {
                x = s;
                InflateRect(&x, i, i);
                FrameRect(mem, &x, g_accent);
            }
            len = LabelRect(&s, &l, t);
            FillRect(mem, &l, g_labelBg);
            SelectObject(mem, g_font);
            SetBkMode(mem, TRANSPARENT);
            SetTextColor(mem, RGB(255, 255, 255));
            DrawTextW(mem, t, len, &l, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        SetViewportOrgEx(mem, 0, 0, NULL);
        BitBlt(dc, r.left, r.top, w, h, mem, 0, 0, SRCCOPY);

        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
    }
    EndPaint(hwnd, &ps);
}

static void CopyMonitorUnderCursor(void)
{
    POINT pt;
    MONITORINFO mi;
    RECT r;

    GetCursorPos(&pt);
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi)) return;
    r = mi.rcMonitor;
    OffsetRect(&r, -g_vx, -g_vy);
    CopyToClipboard(&r);
    EndCapture();
}

static void TrackCursor(LPARAM lp)
{
    int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
    g_cur.x = x < 0 ? 0 : x > g_vw ? g_vw : x;
    g_cur.y = y < 0 ? 0 : y > g_vh ? g_vh : y;
}

static LRESULT CALLBACK OverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        PaintOverlay(hwnd);
        return 0;

    case WM_LBUTTONDOWN:
        g_anchor.x = g_cur.x = (short)LOWORD(lp);
        g_anchor.y = g_cur.y = (short)HIWORD(lp);
        g_dragging = g_hasSel = TRUE;
        SetCapture(hwnd);
        InvalidateSelection();
        return 0;

    case WM_MOUSEMOVE:
        if (g_dragging) {
            TrackCursor(lp);
            InvalidateSelection();
        }
        return 0;

    case WM_LBUTTONUP:
        if (g_dragging) {
            RECT s;
            TrackCursor(lp);
            s = SelRect();
            g_dragging = FALSE;
            ReleaseCapture();
            if (s.right - s.left >= 2 && s.bottom - s.top >= 2) {
                CopyToClipboard(&s);
                EndCapture();
            } else {
                g_hasSel = FALSE;               /* a plain click: keep waiting */
                InvalidateSelection();
            }
        }
        return 0;

    case WM_RBUTTONUP:
        if (g_dragging || g_hasSel) {           /* first right click drops the selection */
            g_dragging = g_hasSel = FALSE;
            ReleaseCapture();
            InvalidateSelection();
        } else {
            EndCapture();
        }
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) EndCapture();
        else if (wp == VK_RETURN && !g_dragging) CopyMonitorUnderCursor();
        return 0;

    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && hwnd == g_overlay) EndCapture();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ------------------------------------------------------------------ */
/* "Save as" - runs as a short-lived second process (ssmatic --save),   */
/* so the file dialog and the image encoder never stay in memory.       */
/* ------------------------------------------------------------------ */
#define SAVE_TITLE TXT(L"SSMatic \x2014 Save As", L"SSMatic \x2014 Farkl\x0131 Kaydet")

typedef struct { UINT32 version; void *debug; BOOL noThread, noCodecs; } GpStartup;
typedef struct { UINT count; GUID guid; ULONG values, type; void *value; } GpParams;
typedef int  (WINAPI *GpStartupFn)(ULONG_PTR *, const GpStartup *, void *);
typedef int  (WINAPI *GpFromHbitmapFn)(HBITMAP, HPALETTE, void **);
typedef int  (WINAPI *GpSaveFn)(void *, const WCHAR *, const GUID *, const void *);
typedef BOOL (WINAPI *SaveDialogFn)(OPENFILENAMEW *);

static BOOL ExtIs(const WCHAR *path, const WCHAR *ext)
{
    int n = lstrlenW(path) - lstrlenW(ext);
    return n > 0 && !lstrcmpiW(path + n, ext);
}

static int RunSaveDialog(void)
{
    static WCHAR file[1024];
    static const GUID quality = { 0x1d5be4b5, 0xfa4a, 0x452d, { 0x9c, 0xdd, 0x5d, 0xb3, 0x51, 0x05, 0xe7, 0xeb } };
    GUID encoder = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
    WCHAR dir[MAX_PATH];
    HMODULE gp, dlg;
    GpStartupFn startup;
    GpFromHbitmapFn fromHbitmap;
    GpSaveFn save;
    SaveDialogFn saveDialog;
    GpStartup in;
    GpParams jpeg;
    ULONG_PTR token;
    ULONG jpegQuality = 92;
    OPENFILENAMEW ofn;
    SYSTEMTIME t;
    void *image = NULL;
    int tries;

    CreateMutexW(NULL, FALSE, L"SSMatic.SaveDialog");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {       /* dialog already open */
        HWND open = FindWindowW(L"#32770", SAVE_TITLE);
        if (open) SetForegroundWindow(open);
        return 0;
    }

    gp  = LoadLibraryExW(L"gdiplus.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    dlg = LoadLibraryExW(L"comdlg32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!gp || !dlg) return 1;
    startup     = (GpStartupFn)(void *)GetProcAddress(gp, "GdiplusStartup");
    fromHbitmap = (GpFromHbitmapFn)(void *)GetProcAddress(gp, "GdipCreateBitmapFromHBITMAP");
    save        = (GpSaveFn)(void *)GetProcAddress(gp, "GdipSaveImageToFile");
    saveDialog  = (SaveDialogFn)(void *)GetProcAddress(dlg, "GetSaveFileNameW");
    if (!startup || !fromHbitmap || !save || !saveDialog) return 1;

    memset(&in, 0, sizeof(in));
    in.version = 1;
    if (startup(&token, &in, NULL)) return 1;

    /* take a private copy first: the clipboard may change while the dialog is open */
    for (tries = 0; tries < 10; tries++) {
        if (OpenClipboard(NULL)) {
            HBITMAP bmp = GetClipboardData(CF_BITMAP);
            if (bmp && fromHbitmap(bmp, NULL, &image)) image = NULL;
            CloseClipboard();
            break;
        }
        Sleep(20);
    }
    if (!image) {
        MessageBoxW(NULL, TXT(L"There is no image on the clipboard.", L"Panoda g\x00F6r\x00FCnt\x00FC yok."),
                    APP_NAME, MB_ICONINFORMATION | MB_SETFOREGROUND);
        return 1;
    }

    GetLocalTime(&t);
    wsprintfW(file, L"%s %04d-%02d-%02d %02d%02d%02d",
              TXT(L"Screenshot", L"Ekran g\x00F6r\x00FCnt\x00FCs\x00FC"),
              t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    dir[0] = 0;
    SHGetFolderPathW(NULL, CSIDL_MYPICTURES, NULL, 0, dir);

    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"PNG (*.png)\0*.png\0JPEG (*.jpg)\0*.jpg;*.jpeg\0BMP (*.bmp)\0*.bmp\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = file;
    ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrInitialDir = dir;                          /* Windows remembers the last folder */
    ofn.lpstrTitle = SAVE_TITLE;
    ofn.lpstrDefExt = L"png";
    ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;

    while (saveDialog(&ofn)) {
        int format = ofn.nFilterIndex;                  /* 1 = PNG, 2 = JPEG, 3 = BMP */
        if (ExtIs(file, L".png")) format = 1;
        else if (ExtIs(file, L".jpg") || ExtIs(file, L".jpeg")) format = 2;
        else if (ExtIs(file, L".bmp")) format = 3;
        encoder.Data1 = format == 2 ? 0x557cf401 : format == 3 ? 0x557cf400 : 0x557cf406;

        jpeg.count = 1;
        jpeg.guid = quality;
        jpeg.values = 1;
        jpeg.type = 4;                                  /* EncoderParameterValueTypeLong */
        jpeg.value = &jpegQuality;
        if (!save(image, file, &encoder, format == 2 ? &jpeg : NULL)) return 0;

        MessageBoxW(NULL, TXT(L"The file could not be saved. Try another folder or name.",
                              L"Dosya kaydedilemedi. Ba\x015Fka bir klas\x00F6r veya ad deneyin."),
                    APP_NAME, MB_ICONWARNING | MB_SETFOREGROUND);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Tray icon & main window                                             */
/* ------------------------------------------------------------------ */
static void Tray(DWORD op)
{
    NOTIFYICONDATAW nid;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_main;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAY;
    nid.hIcon = g_icon;
    wsprintfW(nid.szTip, L"SSMatic (%s)", g_hk[HK_CAPTURE].text);
    Shell_NotifyIconW(op, &nid);
}

static void Notify(const WCHAR *text)
{
    NOTIFYICONDATAW nid;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_main;
    nid.uID = 1;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    lstrcpynW(nid.szInfoTitle, APP_NAME, ARRAYSIZE(nid.szInfoTitle));
    lstrcpynW(nid.szInfo, text, ARRAYSIZE(nid.szInfo));
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

/* Opens the "Save as" dialog for the image on the clipboard. */
static void SaveAs(void)
{
    WCHAR path[MAX_PATH], cmd[MAX_PATH + 16];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;

    if (g_overlay) return;
    if (!IsClipboardFormatAvailable(CF_BITMAP)) {
        Notify(TXT(L"There is no image on the clipboard. Take a screenshot first.",
                   L"Panoda g\x00F6r\x00FCnt\x00FC yok. \x00D6nce ekran g\x00F6r\x00FCnt\x00FCs\x00FC al\x0131n."));
        return;
    }
    GetModuleFileNameW(NULL, path, MAX_PATH);
    wsprintfW(cmd, L"\"%s\" --save", path);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessW(path, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return;
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

static void ShowTrayMenu(void)
{
    HMENU m = CreatePopupMenu();
    WCHAR title[96];
    POINT pt;

    wsprintfW(title, L"SSMatic  \x2014  %s", g_hk[HK_CAPTURE].text);
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, title);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_CAPTURE, TXT(L"Take screenshot", L"Ekran g\x00F6r\x00FCnt\x00FCs\x00FC al"));
    wsprintfW(title, g_hk[HK_SAVE].vk ? L"%s\t%s" : L"%s",
              TXT(L"Save as\x2026", L"Farkl\x0131 kaydet\x2026"), g_hk[HK_SAVE].text);
    AppendMenuW(m, MF_STRING | (IsClipboardFormatAvailable(CF_BITMAP) ? 0 : MF_GRAYED), CMD_SAVE, title);
    AppendMenuW(m, MF_STRING, CMD_SETTINGS, TXT(L"Settings\x2026", L"Ayarlar\x2026"));
    AppendMenuW(m, MF_STRING | (StartupEnabled() ? MF_CHECKED : 0), CMD_STARTUP,
                TXT(L"Start with Windows", L"Windows ile ba\x015Flat"));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CMD_EXIT, TXT(L"Exit", L"\x00C7\x0131k\x0131\x015F"));

    GetCursorPos(&pt);
    SetForegroundWindow(g_main);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_main, NULL);
    PostMessageW(g_main, WM_NULL, 0, 0);
    DestroyMenu(m);
}

/* ------------------------------------------------------------------ */
/* Settings window                                                     */
/* ------------------------------------------------------------------ */
static HWND    s_dlg;
static struct { UINT mods, vk; } s_edit[HK_COUNT];      /* hotkeys being edited */
static WNDPROC s_boxProc;
static const int BOX_ID[HK_COUNT] = { IDC_HOTKEY, IDC_SAVE_HOTKEY };

static UINT CurrentMods(void)
{
    UINT m = 0;
    if (GetKeyState(VK_CONTROL) < 0) m |= MOD_CONTROL;
    if (GetKeyState(VK_MENU) < 0)    m |= MOD_ALT;
    if (GetKeyState(VK_SHIFT) < 0)   m |= MOD_SHIFT;
    if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) m |= MOD_WIN;
    return m;
}

static BOOL IsModifierKey(UINT vk)
{
    switch (vk) {
    case VK_SHIFT: case VK_CONTROL: case VK_MENU:
    case VK_LSHIFT: case VK_RSHIFT: case VK_LCONTROL: case VK_RCONTROL:
    case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN:
        return TRUE;
    }
    return FALSE;
}

/* Keys that would break normal typing if grabbed without a modifier. */
static BOOL NeedsModifier(UINT vk)
{
    return !(vk == VK_SNAPSHOT || vk == VK_PAUSE || vk == VK_SCROLL ||
             (vk >= VK_F1 && vk <= VK_F24));
}

static void SetHint(const WCHAR *text)
{
    SetDlgItemTextW(s_dlg, IDC_HINT, text);
}

#define HINT_DEFAULT TXT(L"Click the box, then press the new key combination.", \
                         L"Kutuya t\x0131klay\x0131p yeni tu\x015F kombinasyonuna bas\x0131n.")

static void ShowPending(int i)
{
    WCHAR t[64];
    HotkeyText(s_edit[i].mods, s_edit[i].vk, t);
    SetDlgItemTextW(s_dlg, BOX_ID[i], t);
}

static void EnableSaveRow(void)
{
    BOOL on = IsDlgButtonChecked(s_dlg, IDC_SAVE_ON) == BST_CHECKED;
    EnableWindow(GetDlgItem(s_dlg, IDC_SAVE_HOTKEY), on);
    EnableWindow(GetDlgItem(s_dlg, IDC_SAVE_RESET), on);
}

static BOOL RejectHotkey(int i, const WCHAR *hint)
{
    UnregisterHotkeys();
    SetHint(hint);
    MessageBeep(MB_ICONWARNING);
    SetFocus(GetDlgItem(s_dlg, BOX_ID[i]));
    return FALSE;
}

/* Registers and stores the edited hotkeys; on conflict nothing changes. */
static BOOL ApplySettings(void)
{
    Hotkey old[HK_COUNT];
    int i, failed;
    BOOL saveOn = IsDlgButtonChecked(s_dlg, IDC_SAVE_ON) == BST_CHECKED;

    if (saveOn && s_edit[HK_CAPTURE].mods == s_edit[HK_SAVE].mods &&
        s_edit[HK_CAPTURE].vk == s_edit[HK_SAVE].vk)
        return RejectHotkey(HK_SAVE, TXT(L"The two hotkeys must be different.",
                                         L"\x0130ki k\x0131sayol birbirinden farkl\x0131 olmal\x0131."));

    for (i = 0; i < HK_COUNT; i++) old[i] = g_hk[i];
    SetHotkey(HK_CAPTURE, s_edit[HK_CAPTURE].mods, s_edit[HK_CAPTURE].vk);
    SetHotkey(HK_SAVE, saveOn ? s_edit[HK_SAVE].mods : 0, saveOn ? s_edit[HK_SAVE].vk : 0);
    failed = RegisterHotkeys();
    if (failed >= 0) {
        WCHAR msg[160];
        wsprintfW(msg, TXT(L"%s is used by another program. Pick another one.",
                           L"%s ba\x015Fka bir programda kullan\x0131l\x0131yor. Ba\x015Fka birini se\x00E7in."),
                  g_hk[failed].text);
        RejectHotkey(failed, msg);
        for (i = 0; i < HK_COUNT; i++) g_hk[i] = old[i];
        return FALSE;
    }
    for (i = 0; i < HK_COUNT; i++) StoreHotkey(i);
    return TRUE;
}

/* The hotkey box: a push button that records the next key combination. */
static LRESULT CALLBACK HotkeyBoxProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int i = GetDlgCtrlID(h) == IDC_SAVE_HOTKEY ? HK_SAVE : HK_CAPTURE;

    switch (msg) {
    case WM_GETDLGCODE: {
        MSG *m = (MSG *)lp;
        if (m && m->message == WM_KEYDOWN && m->wParam == VK_TAB &&
            !(CurrentMods() & (MOD_CONTROL | MOD_ALT | MOD_WIN)))
            break;                              /* keep Tab navigation */
        return DLGC_WANTALLKEYS | CallWindowProcW(s_boxProc, h, msg, wp, lp);
    }

    case WM_KEYDOWN: case WM_SYSKEYDOWN:
    case WM_KEYUP:   case WM_SYSKEYUP: {
        UINT vk = (UINT)wp, mods = CurrentMods();
        BOOL down = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
        WCHAR tmp[64];

        if (IsModifierKey(vk)) {                /* live preview: "Ctrl+Shift+..." */
            if (mods) {
                HotkeyText(mods, 0, tmp);
                lstrcatW(tmp, L"\x2026");
                SetWindowTextW(h, tmp);
            } else {
                ShowPending(i);
            }
            return 0;
        }
        /* PrintScreen only sends key-up; everything else is taken on key-down */
        if (down == (vk == VK_SNAPSHOT)) return 0;

        if (!mods && vk == VK_ESCAPE) { PostMessageW(s_dlg, WM_COMMAND, IDCANCEL, 0); return 0; }
        if (!mods && vk == VK_RETURN) { PostMessageW(s_dlg, WM_COMMAND, IDOK, 0); return 0; }

        if (!KeyLabel(vk, tmp)) {
            SetHint(TXT(L"This key is not supported.", L"Bu tu\x015F desteklenmiyor."));
            ShowPending(i);
            return 0;
        }
        if (!mods && NeedsModifier(vk)) {
            SetHint(TXT(L"Add Ctrl, Alt, Shift or Win to this key.",
                        L"Bu tu\x015F" L"a Ctrl, Alt, Shift veya Win ekleyin."));
            ShowPending(i);
            return 0;
        }
        s_edit[i].mods = mods;
        s_edit[i].vk = vk;
        ShowPending(i);
        SetHint(HINT_DEFAULT);
        return 0;
    }

    case WM_CHAR:
    case WM_SYSCHAR:
        return 0;                               /* no beeps, no button clicks */
    }
    return CallWindowProcW(s_boxProc, h, msg, wp, lp);
}

static INT_PTR CALLBACK SettingsProc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        int i;
        s_dlg = d;
        SetWindowTextW(d, TXT(L"SSMatic \x2014 Settings", L"SSMatic \x2014 Ayarlar"));
        SetDlgItemTextW(d, IDC_LBL_HOTKEY, TXT(L"Screenshot hotkey:",
                        L"Ekran g\x00F6r\x00FCnt\x00FCs\x00FC k\x0131sayolu:"));
        SetDlgItemTextW(d, IDC_RESET, TXT(L"Default", L"Varsay\x0131lan"));
        SetDlgItemTextW(d, IDC_SAVE_RESET, TXT(L"Default", L"Varsay\x0131lan"));
        SetDlgItemTextW(d, IDC_SAVE_ON, TXT(L"Hotkey to save the copied image (Save As):",
                        L"Kopyalanan g\x00F6r\x00FCnt\x00FCy\x00FC farkl\x0131 kaydetme k\x0131sayolu:"));
        SetDlgItemTextW(d, IDC_STARTUP, TXT(L"Start with Windows", L"Windows ile ba\x015Flat"));
        SetDlgItemTextW(d, IDC_GROUP, TXT(L"On the selection screen", L"Se\x00E7im ekran\x0131nda"));
        SetDlgItemTextW(d, IDC_KEYS, TXT(
            L"Left click + drag\nEnter\nRight click / Esc\nTray icon click",
            L"Sol t\x0131k + s\x00FCr\x00FCkle\nEnter\nSa\x011F t\x0131k / Esc\nTepsi simgesine t\x0131k"));
        SetDlgItemTextW(d, IDC_ACTIONS, TXT(
            L"select and copy\ncopy the whole monitor\ncancel\ntake a screenshot",
            L"se\x00E7 ve kopyala\nt\x00FCm monit\x00F6r\x00FC kopyala\niptal\nekran g\x00F6r\x00FCnt\x00FCs\x00FC al"));
        SetDlgItemTextW(d, IDOK, TXT(L"OK", L"Tamam"));
        SetDlgItemTextW(d, IDCANCEL, TXT(L"Cancel", L"\x0130ptal"));
        SetHint(HINT_DEFAULT);
        CheckDlgButton(d, IDC_STARTUP, StartupEnabled() ? BST_CHECKED : BST_UNCHECKED);
        SendMessageW(d, WM_SETICON, ICON_SMALL, (LPARAM)g_icon);
        SendMessageW(d, WM_SETICON, ICON_BIG, (LPARAM)LoadIconW(g_inst, MAKEINTRESOURCEW(IDI_APP)));

        for (i = 0; i < HK_COUNT; i++) {
            if (g_hk[i].vk) {
                s_edit[i].mods = g_hk[i].mods;
                s_edit[i].vk = g_hk[i].vk;
            } else {
                ParseHotkey(HK_DEFAULT[i], &s_edit[i].mods, &s_edit[i].vk);
            }
            ShowPending(i);
            s_boxProc = (WNDPROC)SetWindowLongPtrW(GetDlgItem(d, BOX_ID[i]), GWLP_WNDPROC,
                                                   (LONG_PTR)HotkeyBoxProc);
        }
        CheckDlgButton(d, IDC_SAVE_ON, g_hk[HK_SAVE].vk ? BST_CHECKED : BST_UNCHECKED);
        EnableSaveRow();
        SetForegroundWindow(d);
        SetFocus(GetDlgItem(d, IDC_HOTKEY));
        return FALSE;
    }

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_RESET:
        case IDC_SAVE_RESET: {
            int i = LOWORD(wp) == IDC_SAVE_RESET ? HK_SAVE : HK_CAPTURE;
            ParseHotkey(HK_DEFAULT[i], &s_edit[i].mods, &s_edit[i].vk);
            ShowPending(i);
            SetHint(HINT_DEFAULT);
            return TRUE;
        }

        case IDC_SAVE_ON:
            EnableSaveRow();
            return TRUE;

        case IDOK: {
            BOOL startup = IsDlgButtonChecked(d, IDC_STARTUP) == BST_CHECKED;
            if (!ApplySettings()) return TRUE;
            if (startup != StartupEnabled()) SetStartup(startup);
            EndDialog(d, IDOK);
            return TRUE;
        }

        case IDCANCEL:
            EndDialog(d, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static void OpenSettings(void)
{
    if (s_dlg) {
        SetForegroundWindow(s_dlg);
        return;
    }
    UnregisterHotkeys();        /* so they can be pressed inside the hotkey boxes */
    DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_SETTINGS), NULL, SettingsProc, 0);
    s_dlg = NULL;
    RegisterHotkeys();
    Tray(NIM_MODIFY);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

static LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_HOTKEY:
        if (wp == HK_SAVE + 1) SaveAs();
        else StartCapture();
        return 0;

    case WM_REMOTE_CAPTURE:
        StartCapture();
        return 0;

    case WM_TRAY:
        if (lp == WM_LBUTTONUP) StartCapture();
        else if (lp == WM_RBUTTONUP) ShowTrayMenu();
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case CMD_CAPTURE:  SetTimer(hwnd, TIMER_CAPTURE, 250, NULL); break; /* let the menu fade out */
        case CMD_SETTINGS: OpenSettings(); break;
        case CMD_STARTUP:  SetStartup(!StartupEnabled()); break;
        case CMD_SAVE:     SaveAs(); break;
        case CMD_EXIT:     DestroyWindow(hwnd); break;
        }
        return 0;

    case WM_TIMER:
        KillTimer(hwnd, TIMER_CAPTURE);
        StartCapture();
        return 0;

    case WM_DESTROY:
        EndCapture();
        Tray(NIM_DELETE);
        UnregisterHotkeys();
        PostQuitMessage(0);
        return 0;
    }
    if (msg == g_taskbarCreated && msg) {   /* Explorer restarted */
        Tray(NIM_ADD);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ------------------------------------------------------------------ */
/* Entry point (no CRT)                                                */
/* ------------------------------------------------------------------ */
void WINAPI entry(void)
{
    WNDCLASSW wc;
    MSG m;
    HDC dc;
    int dpi, failed;
    UINT mods = 0, vk = 0;
    const WCHAR *args;

    g_inst = GetModuleHandleW(NULL);
    g_tr = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_TURKISH;

    args = GetArgs();
    if (StrEq(args, L"--save")) ExitProcess(RunSaveDialog());

    /* Already running? Ask that instance to take a screenshot instead. */
    CreateMutexW(NULL, FALSE, L"SSMatic.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(MAIN_CLASS, NULL);
        if (other) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, WM_REMOTE_CAPTURE, 0, 0);
        }
        ExitProcess(0);
    }

    /* hotkey: command line > saved setting > PrintScreen */
    LoadHotkey(HK_CAPTURE);
    LoadHotkey(HK_SAVE);
    if (*args && !ParseHotkey(args, &mods, &vk)) {
        WCHAR msg[512];
        wsprintfW(msg, TXT(
            L"Invalid hotkey: \"%.60s\"\n\n"
            L"Usage: ssmatic.exe [hotkey]\n\n"
            L"Examples:\n  ssmatic.exe\n  ssmatic.exe ctrl+shift+s\n  ssmatic.exe alt+f1\n\n"
            L"Default hotkey: PrintScreen",
            L"Ge\x00E7" L"ersiz k\x0131sayol: \"%.60s\"\n\n"
            L"Kullan\x0131m: ssmatic.exe [k\x0131sayol]\n\n"
            L"\x00D6rnekler:\n  ssmatic.exe\n  ssmatic.exe ctrl+shift+s\n  ssmatic.exe alt+f1\n\n"
            L"Varsay\x0131lan k\x0131sayol: PrintScreen"), args);
        MessageBoxW(NULL, msg, APP_NAME, MB_ICONWARNING);
        ExitProcess(1);
    }
    if (*args) SetHotkey(HK_CAPTURE, mods, vk);

    dc = GetDC(NULL);
    dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(NULL, dc);
    g_pad = MulDiv(6, dpi, 96);
    g_border = dpi >= 144 ? 2 : 1;
    g_font = CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH, L"Segoe UI");
    g_accent  = CreateSolidBrush(RGB(0, 120, 215));
    g_labelBg = CreateSolidBrush(RGB(24, 24, 24));
    g_icon = LoadImageW(g_inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = MainProc;
    wc.hInstance = g_inst;
    wc.lpszClassName = MAIN_CLASS;
    RegisterClassW(&wc);

    wc.lpfnWndProc = OverlayProc;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_CROSS);
    wc.lpszClassName = OVERLAY_CLASS;
    RegisterClassW(&wc);

    g_main = CreateWindowExW(0, MAIN_CLASS, APP_NAME, WS_POPUP, 0, 0, 0, 0,
                             NULL, NULL, g_inst, NULL);
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    Tray(NIM_ADD);
    failed = RegisterHotkeys();
    if (failed == HK_SAVE) {
        WCHAR msg[200];
        wsprintfW(msg, TXT(L"The save hotkey %s is used by another program. You can change it in Settings.",
                           L"Kaydetme k\x0131sayolu %s ba\x015Fka bir programda kullan\x0131l\x0131yor. Ayarlar'dan de\x011Fi\x015Ftirebilirsiniz."),
                  g_hk[HK_SAVE].text);
        Notify(msg);
    } else if (failed == HK_CAPTURE) {
        WCHAR msg[768];
        wsprintfW(msg, TXT(
            L"The hotkey %s is already used by another program.\n\n"
            L"Pick another one in the settings window that opens next.%s",
            L"%s k\x0131sayolu ba\x015Fka bir program taraf\x0131ndan kullan\x0131l\x0131yor.\n\n"
            L"Birazdan a\x00E7\x0131lacak ayarlar penceresinden ba\x015Fka bir k\x0131sayol se\x00E7in.%s"),
            g_hk[HK_CAPTURE].text,
            g_hk[HK_CAPTURE].vk != VK_SNAPSHOT ? L"" : TXT(
                L"\n\nTip: Windows may be using PrintScreen for its own Snipping Tool. "
                L"Turn off \"Use the Print screen key to open screen capture\" in "
                L"Settings > Accessibility > Keyboard, and check OneDrive / other screenshot tools.",
                L"\n\n\x0130pucu: Windows PrintScreen tu\x015Funu kendi Ekran Al\x0131nt\x0131s\x0131 arac\x0131 i\x00E7in "
                L"kullan\x0131yor olabilir. Ayarlar > Eri\x015Filebilirlik > Klavye alt\x0131ndaki "
                L"\"Ekran al\x0131nt\x0131s\x0131n\x0131 a\x00E7mak i\x00E7in Print Screen tu\x015Funu kullan\" "
                L"se\x00E7" L"ene\x011F" L"ini kapat\x0131n; OneDrive ve di\x011F" L"er ekran g\x00F6r\x00FCnt\x00FCs\x00FC "
                L"ara\x00E7lar\x0131n\x0131 da kontrol edin."));
        MessageBoxW(NULL, msg, APP_NAME, MB_ICONWARNING);
        OpenSettings();
    }

    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    ExitProcess(0);
}
