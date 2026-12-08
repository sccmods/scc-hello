// SCCHello: the example mod for SCC Mod Manager.
//
// Adds a greeting to the title of the game's main window: "<title> - <greeting>". It does not
// touch the game itself (no hooks, no patched memory), so it works with every build of the game.
//
// How it is put together:
//   DllMain           only notes where the .asi lives and starts the worker thread. Never wait,
//                     load libraries or read files in DllMain: the loader lock is held there.
//   Worker            reads SCCHello.ini, waits for the game's main window and keeps its title
//                     right, also when the window is re-created or the game sets its own title.
//   ConvictionReload  exported for SCC Mod Manager, which calls it after SCCHello.ini changed
//                     while the game runs. It re-reads the INI and wakes the worker. Only the
//                     worker talks to the window, so a reload never blocks the thread calling it.
//
// SCCHello.ini is read with GetPrivateProfileStringW. A file without a BOM is read in the ANSI
// code page; SCC Mod Manager writes values in Latin-1, which matches it on Western systems.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdarg.h>

#if __has_include("version.h")
#include "version.h"  // written by build.bat from the VERSION file
#endif
#ifndef MOD_VERSION
#define MOD_VERSION L"dev"
#endif

#define STEM L"SCCHello"  // file names: SCCHello.asi, SCCHello.ini, .log\SCCHello.log

namespace {

const wchar_t kSection[] = L"Hello";
const wchar_t kDefaultGreeting[] = L"Hello from scc-hello";
constexpr int kTitleMax = 512;       // characters of a window title we read or write
constexpr int kGreetingMax = 256;    // SCC Mod Manager allows 255 characters per value
constexpr DWORD kCheckMs = 1000;     // how often the worker looks at the window
constexpr DWORD kSearchMs = 250;     // ...and looks for it while there is none yet
constexpr UINT kAnswerMs = 1000;     // longest wait for the window to answer a message
constexpr int kDelayMax = 60;        // Delay is clamped to 0..60 seconds
constexpr int kMaxSetsInARow = 5;    // then the window won't keep our title: leave it alone

struct Settings {
    bool enabled;
    bool before;  // Position=Start: "<greeting> - <title>"
    bool log;
    wchar_t greeting[kGreetingMax];
};

wchar_t g_dir[MAX_PATH];       // folder of the .asi (the game's scripts folder)
wchar_t g_ini[MAX_PATH];       // <g_dir>\SCCHello.ini
HANDLE g_wake;                 // auto-reset event: ConvictionReload -> worker

SRWLOCK g_settingsLock = SRWLOCK_INIT;
Settings g_settings;

SRWLOCK g_logLock = SRWLOCK_INIT;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
volatile LONG g_logOn;

// Worker-only text. Kept out of the stack on purpose: a message that timed out may still be
// answered later, and its buffer must still be ours when that happens.
wchar_t g_original[kTitleMax];  // the game's own title
wchar_t g_written[kTitleMax];   // the title as we last left it
wchar_t g_sent[kTitleMax];      // a title we sent that the window didn't confirm in time
wchar_t g_current[kTitleMax];
wchar_t g_wanted[kTitleMax];
int g_setsInARow;               // checks in a row that had to set the title again

// ---------------------------------------------------------------------------------------------
// Small helpers (no CRT string functions needed)

// Appends src to dst (capacity cap characters, always terminated).
void Append(wchar_t* dst, int cap, const wchar_t* src) {
    int n = lstrlenW(dst);
    while (*src && n < cap - 1) dst[n++] = *src++;
    dst[n] = L'\0';
}

// Builds "<folder of the .asi>\<name>".
bool BesideAsi(wchar_t* out, int cap, const wchar_t* name) {
    out[0] = L'\0';
    Append(out, cap, g_dir);
    Append(out, cap, L"\\");
    Append(out, cap, name);
    return lstrlenW(out) == lstrlenW(g_dir) + 1 + lstrlenW(name);  // false if cut short
}

// ---------------------------------------------------------------------------------------------
// Log: scripts\.log\SCCHello.log, started fresh each time the game starts. UTF-8.

void Log(const wchar_t* format, ...) {
    if (!g_logOn) return;
    wchar_t text[1100];  // wvsprintfW writes at most 1024 characters
    va_list args;
    va_start(args, format);
    wvsprintfW(text, format, args);
    va_end(args);

    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t line[1200];
    wsprintfW(line, L"%02u:%02u:%02u.%03u ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    Append(line, ARRAYSIZE(line), text);
    Append(line, ARRAYSIZE(line), L"\r\n");

    char utf8[3600];
    int bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), nullptr, nullptr);
    if (bytes <= 1) return;

    AcquireSRWLockExclusive(&g_logLock);
    if (g_logFile == INVALID_HANDLE_VALUE) {
        wchar_t path[MAX_PATH];
        if (BesideAsi(path, MAX_PATH, L".log")) {
            CreateDirectoryW(path, nullptr);  // fails harmlessly if it exists
            Append(path, MAX_PATH, L"\\" STEM L".log");
            g_logFile = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
    }
    if (g_logFile != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(g_logFile, utf8, static_cast<DWORD>(bytes - 1), &written, nullptr);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}

// ---------------------------------------------------------------------------------------------
// Settings

Settings ReadSettings() {
    Settings s;
    s.enabled = GetPrivateProfileIntW(kSection, L"Enabled", 1, g_ini) != 0;
    GetPrivateProfileStringW(kSection, L"Greeting", kDefaultGreeting, s.greeting, kGreetingMax, g_ini);
    wchar_t position[16];
    GetPrivateProfileStringW(kSection, L"Position", L"End", position, ARRAYSIZE(position), g_ini);
    s.before = lstrcmpiW(position, L"Start") == 0;
    s.log = GetPrivateProfileIntW(kSection, L"Log", 1, g_ini) != 0;
    return s;
}

// Reads SCCHello.ini into g_settings. `why` only goes to the log.
void LoadSettings(const wchar_t* why) {
    Settings s = ReadSettings();
    AcquireSRWLockExclusive(&g_settingsLock);
    g_settings = s;
    ReleaseSRWLockExclusive(&g_settingsLock);
    InterlockedExchange(&g_logOn, s.log ? 1 : 0);
    Log(L"%s %s, settings (%s): Enabled=%d Greeting=\"%s\" Position=%s", STEM, MOD_VERSION, why,
        s.enabled ? 1 : 0, s.greeting, s.before ? L"Start" : L"End");
}

Settings CurrentSettings() {
    AcquireSRWLockShared(&g_settingsLock);
    Settings s = g_settings;
    ReleaseSRWLockShared(&g_settingsLock);
    return s;
}

// ---------------------------------------------------------------------------------------------
// The window

// The process's main window: a visible top-level window of this process with no owner.
BOOL CALLBACK FindMainWindow(HWND hwnd, LPARAM found) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || GetWindow(hwnd, GW_OWNER) || !IsWindowVisible(hwnd) ||
        (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) {
        return TRUE;  // keep looking
    }
    *reinterpret_cast<HWND*>(found) = hwnd;
    return FALSE;
}

HWND MainWindow() {
    HWND found = nullptr;
    EnumWindows(FindMainWindow, reinterpret_cast<LPARAM>(&found));
    return found;
}

// The window belongs to the game's thread: these send it a message and wait at most kAnswerMs,
// so a busy or hung game never blocks the worker for long.
bool GetTitle(HWND hwnd, wchar_t* out) {
    DWORD_PTR length = 0;
    out[0] = L'\0';
    if (!SendMessageTimeoutW(hwnd, WM_GETTEXT, kTitleMax, reinterpret_cast<LPARAM>(out), SMTO_ABORTIFHUNG,
                             kAnswerMs, &length)) {
        return false;
    }
    out[length < static_cast<DWORD_PTR>(kTitleMax) ? length : kTitleMax - 1] = L'\0';
    return true;
}

bool SetTitle(HWND hwnd, const wchar_t* text) {
    DWORD_PTR ok = 0;
    return SendMessageTimeoutW(hwnd, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(text), SMTO_ABORTIFHUNG, kAnswerMs,
                               &ok) &&
           ok;
}

// The title the window should have now.
void Compose(const Settings& s, const wchar_t* original, wchar_t* out) {
    out[0] = L'\0';
    if (!s.enabled || !s.greeting[0]) {
        Append(out, kTitleMax, original);
    } else if (!original[0]) {
        Append(out, kTitleMax, s.greeting);
    } else if (s.before) {
        Append(out, kTitleMax, s.greeting);
        Append(out, kTitleMax, L" - ");
        Append(out, kTitleMax, original);
    } else {
        Append(out, kTitleMax, original);
        Append(out, kTitleMax, L" - ");
        Append(out, kTitleMax, s.greeting);
    }
}

// Brings the window's title in line with the settings. `known`: g_original holds this window's
// own title; false for a window we haven't seen yet.
void Apply(HWND hwnd, bool& known) {
    if (g_setsInARow >= kMaxSetsInARow) return;  // paused until a reload or a new window
    if (!GetTitle(hwnd, g_current)) return;      // busy: try again next time
    bool ours = known && (lstrcmpW(g_current, g_written) == 0 || (g_sent[0] && lstrcmpW(g_current, g_sent) == 0));
    g_sent[0] = L'\0';
    if (!ours) {
        // A new window, or the game set a title of its own: that is the title to build on.
        lstrcpynW(g_original, g_current, kTitleMax);
        known = true;
        Log(L"Window title of the game: \"%s\"", g_original);
    }
    Compose(CurrentSettings(), g_original, g_wanted);
    if (lstrcmpW(g_current, g_wanted) == 0) {
        lstrcpynW(g_written, g_current, kTitleMax);
        g_setsInARow = 0;
        return;
    }
    if (!SetTitle(hwnd, g_wanted)) {
        // Busy: try again next time. The window may still take this title once it catches up;
        // then it is ours, not one the game set (don't add the greeting to it a second time).
        lstrcpynW(g_sent, g_wanted, kTitleMax);
        Log(L"The window is busy; sent \"%s\" without an answer.", g_wanted);
        return;
    }
    lstrcpynW(g_written, g_wanted, kTitleMax);
    Log(L"Window title set to \"%s\"", g_wanted);
    // Normally the next check finds our title in place. A window that cuts titles short or keeps
    // its own would have us set it every second: stop after a few tries.
    if (++g_setsInARow == kMaxSetsInARow) {
        Log(L"The window keeps changing its title back; leaving it alone until the settings change.");
    }
}

DWORD WINAPI Worker(void*) {
    LoadSettings(L"start");
    // Delay is only read here, at start (it is marked `restart` in the INI).
    int delay = static_cast<int>(GetPrivateProfileIntW(kSection, L"Delay", 0, g_ini));
    if (delay < 0) delay = 0;
    if (delay > kDelayMax) delay = kDelayMax;

    HWND window = nullptr;
    bool known = false;
    bool first = true;
    for (;;) {
        if (window && !IsWindow(window)) {
            Log(L"The window closed; looking for the next one.");
            window = nullptr;
        }
        if (!window) {
            window = MainWindow();
            known = false;
            g_setsInARow = 0;
            if (window && first) {
                first = false;
                if (delay > 0) {
                    Log(L"Window found; waiting %d s (Delay).", delay);
                    Sleep(static_cast<DWORD>(delay) * 1000);
                }
            }
        }
        if (window) Apply(window, known);
        // Woken by ConvictionReload: new settings, so try again even if we had given up.
        if (WaitForSingleObject(g_wake, window ? kCheckMs : kSearchMs) == WAIT_OBJECT_0) g_setsInARow = 0;
    }
}

}  // namespace

// SCC Mod Manager calls this (by name, from the export table) after SCCHello.ini changed while
// the game runs. Every setting not marked `restart` in the INI must take effect from here.
// Returns 1: the new settings are in use (the title follows within a moment).
extern "C" __declspec(dllexport) int __cdecl ConvictionReload() {
    if (!g_wake) return 1;  // idle (see DllMain): nothing to apply
    LoadSettings(L"reload");
    SetEvent(g_wake);
    return 1;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(module);
    // The worker never ends, so this module must never be unloaded under it: pin it.
    HMODULE self;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(&DllMain), &self);

    DWORD n = GetModuleFileNameW(module, g_dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return TRUE;  // path too long: stay idle
    for (DWORD i = n; i > 0; --i) {
        if (g_dir[i - 1] == L'\\' || g_dir[i - 1] == L'/') {
            g_dir[i - 1] = L'\0';
            break;
        }
    }
    if (!BesideAsi(g_ini, MAX_PATH, STEM L".ini")) return TRUE;

    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_wake) return TRUE;
    if (HANDLE thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(thread);
    return TRUE;
}
