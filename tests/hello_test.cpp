// Test host for SCCHello.asi: it plays the game's part.
//
//   hello_test.exe <folder> <stem>
//
// <folder> holds a copy of <stem>.asi and <stem>.ini (tests\run.bat sets it up). The host opens
// a window, loads the mod like an ASI loader would and checks that the window title follows the
// INI, also after ConvictionReload. Exit code 0 when every check passed.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdio.h>
#include <wchar.h>

namespace {

const wchar_t kTitle[] = L"SCC Hello Test";
constexpr DWORD kStartMs = 10000;   // first title change: the worker thread has to start
constexpr DWORD kChangeMs = 5000;   // after a reload or a title change
constexpr DWORD kStallMs = 1500;    // a "busy game": longer than the mod waits for an answer

HWND g_window;
int g_failed;
bool g_stallNext;  // be slow with the mod's next WM_SETTEXT
bool g_stalled;

void Check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", what);
    fflush(stdout);
    if (!ok) ++g_failed;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    // InSendMessage: sent by another thread (the mod), not by our own SetWindowTextW. The game is
    // busy: the mod stops waiting for an answer, and the window takes the new title afterwards.
    if (msg == WM_SETTEXT && g_stallNext && InSendMessage()) {
        g_stallNext = false;
        g_stalled = true;
        Sleep(kStallMs);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Pump() {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

// Handles the window's messages (the mod talks to it by message) and waits up to `ms` for its
// title to become `want`.
bool WaitForTitle(const wchar_t* want, DWORD ms) {
    const DWORD start = GetTickCount();
    wchar_t title[600] = L"";
    for (;;) {
        Pump();
        GetWindowTextW(g_window, title, ARRAYSIZE(title));
        if (wcscmp(title, want) == 0) return true;
        if (GetTickCount() - start > ms) {
            wprintf(L"         wanted \"%ls\", the title is \"%ls\"\n", want, title);
            return false;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
    }
}

// Handles the window's messages for `ms` and checks that its title stays `want` all the time.
bool TitleStays(const wchar_t* want, DWORD ms) {
    const DWORD start = GetTickCount();
    wchar_t title[600] = L"";
    while (GetTickCount() - start < ms) {
        Pump();
        GetWindowTextW(g_window, title, ARRAYSIZE(title));
        if (wcscmp(title, want) != 0) {
            wprintf(L"         wanted \"%ls\", the title became \"%ls\"\n", want, title);
            return false;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
    }
    return true;
}

bool SetIni(const wchar_t* ini, const wchar_t* key, const wchar_t* value) {
    bool ok = WritePrivateProfileStringW(L"Hello", key, value, ini) != 0;
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);  // flush to disk
    return ok;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: hello_test.exe <folder> <stem>\n");
        return 2;
    }
    const wchar_t* folder = argv[1];
    const wchar_t* stem = argv[2];
    wchar_t asi[MAX_PATH], ini[MAX_PATH], log[MAX_PATH];
    swprintf(asi, MAX_PATH, L"%ls\\%ls.asi", folder, stem);
    swprintf(ini, MAX_PATH, L"%ls\\%ls.ini", folder, stem);
    swprintf(log, MAX_PATH, L"%ls\\.log\\%ls.log", folder, stem);

    // The "game window": visible and unowned like a game's, but far off-screen, kept off the
    // taskbar and never activated, so running the tests doesn't get in anyone's way.
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"SCCHelloTestWindow";
    RegisterClassW(&wc);
    g_window = CreateWindowExW(WS_EX_NOACTIVATE, wc.lpszClassName, kTitle, WS_OVERLAPPEDWINDOW, -32000, -32000,
                               320, 200, nullptr, nullptr, wc.hInstance, nullptr);
    Check(g_window != nullptr, "test window created");
    if (!g_window) return 1;
    ShowWindow(g_window, SW_SHOWNOACTIVATE);

    HMODULE mod = LoadLibraryW(asi);
    Check(mod != nullptr, "the .asi loads");
    if (!mod) return 1;
    using Reload = int(__cdecl*)();
    Reload reload = reinterpret_cast<Reload>(GetProcAddress(mod, "ConvictionReload"));
    Check(reload != nullptr, "it exports ConvictionReload");
    if (!reload) return 1;

    Check(WaitForTitle(L"SCC Hello Test - Hello from scc-hello", kStartMs), "the greeting is added at start");

    Check(SetIni(ini, L"Greeting", L"Hi") && SetIni(ini, L"Position", L"Start"), "INI: Greeting=Hi, Position=Start");
    Check(reload() == 1, "ConvictionReload returns 1");
    Check(WaitForTitle(L"Hi - SCC Hello Test", kChangeMs), "after the reload: new greeting, before the title");

    Check(SetIni(ini, L"Enabled", L"0"), "INI: Enabled=0");
    Check(reload() == 1, "ConvictionReload returns 1");
    Check(WaitForTitle(kTitle, kChangeMs), "after the reload: the original title is back");

    Check(SetIni(ini, L"Enabled", L"1"), "INI: Enabled=1");
    Check(reload() == 1, "ConvictionReload returns 1");
    Check(WaitForTitle(L"Hi - SCC Hello Test", kChangeMs), "after the reload: the greeting is back");

    SetWindowTextW(g_window, L"SCC Hello Test 2");
    Check(WaitForTitle(L"Hi - SCC Hello Test 2", kChangeMs), "a title the game sets itself gets the greeting too");

    // A busy game: the mod's new title arrives after it stopped waiting. That title is still the
    // mod's own and must not get the greeting a second time.
    Check(SetIni(ini, L"Greeting", L"Busy"), "INI: Greeting=Busy");
    Check(reload() == 1, "ConvictionReload returns 1");
    g_stallNext = true;
    Check(WaitForTitle(L"Busy - SCC Hello Test 2", kChangeMs + kStallMs), "after the reload, with the game busy for a moment: new greeting");
    Check(g_stalled, "the game was busy while the mod set the title");
    Check(TitleStays(L"Busy - SCC Hello Test 2", 2500), "the greeting is not added twice");

    Check(GetFileAttributesW(log) != INVALID_FILE_ATTRIBUTES, "the log is written to .log\\<stem>.log");

    printf(g_failed ? "%d check(s) failed.\n" : "All checks passed.\n", g_failed);
    fflush(stdout);
    // Return without FreeLibrary: an ASI stays loaded for the whole run, like in the game.
    return g_failed ? 1 : 0;
}
