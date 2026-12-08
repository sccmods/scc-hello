// modkit.cpp - the reusable part of this template (see modkit.h). Keep it as it is.

#include "modkit.h"

#include <stdarg.h>

#if __has_include("version.h")
#include "version.h"  // written by build.bat from the VERSION file
#endif
#ifndef MOD_VERSION
#define MOD_VERSION L"dev"
#endif

namespace {

constexpr DWORD kLongestWaitMs = 500;  // mod::Update runs at least this often
constexpr DWORD kCoopCheckMs = 500;    // how often scripts\.sync\Status.txt is read
constexpr UINT kIniCodePage = 1252;    // how INI text is decoded (see kit::ReadText)

wchar_t g_folder[MAX_PATH];    // the scripts folder
wchar_t g_stem[MAX_PATH];      // "SCCHello"
char g_iniA[MAX_PATH];         // <folder>\<stem>.ini for GetPrivateProfile*A
wchar_t g_status[MAX_PATH];    // <folder>\.sync\Status.txt

HANDLE g_wake;                 // auto-reset event: ConvictionReload -> worker
volatile LONG g_reloaded;      // a reload happened since the worker last looked
SRWLOCK g_readLock = SRWLOCK_INIT;  // one mod::ReadSettings at a time

volatile LONG g_coop;          // kit::InCoopSession()
DWORD g_coopCheckedAt;
bool g_coopChecked;

SRWLOCK g_logLock = SRWLOCK_INIT;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
volatile LONG g_logOn;

// Appends src to dst (capacity cap characters, always terminated). False if it was cut short.
bool Append(wchar_t* dst, int cap, const wchar_t* src) {
    int n = lstrlenW(dst);
    while (*src && n < cap - 1) dst[n++] = *src++;
    dst[n] = L'\0';
    return *src == L'\0';
}

void ReadSettingsNow(bool atStart) {
    AcquireSRWLockExclusive(&g_readLock);
    mod::ReadSettings(atStart);
    ReleaseSRWLockExclusive(&g_readLock);
}

// Reads scripts\.sync\Status.txt into g_coop (see kit::InCoopSession).
void CheckCoop() {
    DWORD now = GetTickCount();
    if (g_coopChecked && now - g_coopCheckedAt < kCoopCheckMs) return;
    g_coopChecked = true;
    g_coopCheckedAt = now;

    bool coop = false;
    HANDLE file = CreateFileW(g_status, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        char text[4096];
        DWORD size = 0;
        BOOL ok = ReadFile(file, text, sizeof(text), &size, nullptr);
        CloseHandle(file);
        if (!ok) return;  // being replaced right now: keep the last answer
        coop = kit::CoopInStatus(text, size, GetCurrentProcessId());
    } else {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return;  // keep the last answer
    }
    if (InterlockedExchange(&g_coop, coop ? 1 : 0) != (coop ? 1 : 0)) {
        kit::Log(L"Co-op session: %s", coop ? L"yes (settings marked solo are off)" : L"no");
    }
}

DWORD WINAPI Worker(void*) {
    ReadSettingsNow(true);
    bool reloaded = true;
    for (;;) {
        CheckCoop();
        DWORD wait = mod::Update(reloaded);
        if (wait > kLongestWaitMs) wait = kLongestWaitMs;
        WaitForSingleObject(g_wake, wait);
        reloaded = InterlockedExchange(&g_reloaded, 0) != 0;
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// Files

const wchar_t* kit::Stem() { return g_stem; }
const wchar_t* kit::Folder() { return g_folder; }
const char* kit::IniPath() { return g_iniA; }

// ---------------------------------------------------------------------------------------------
// The INI

namespace {

// The value as text (GetPrivateProfileStringA drops the blanks around it). False when the key is
// missing.
bool ReadRaw(const char* section, const char* key, char* out, DWORD cap) {
    // A default no INI value can be (a control character) tells "missing" from "empty".
    GetPrivateProfileStringA(section, key, "\x01", out, cap, g_iniA);
    return !(out[0] == '\x01' && out[1] == '\0');
}

// The whole number the value starts with ("60", "-5", "60.0"). False if it doesn't start with one.
bool ReadNumber(const char* section, const char* key, long long& n) {
    char text[32];
    if (!ReadRaw(section, key, text, sizeof(text))) return false;
    const char* c = text;
    bool minus = *c == '-';
    if (*c == '-' || *c == '+') ++c;
    if (*c < '0' || *c > '9') return false;
    n = 0;
    for (; *c >= '0' && *c <= '9'; ++c) {
        if (n < 10000000000LL) n = n * 10 + (*c - '0');
    }
    if (minus) n = -n;
    return true;
}

}  // namespace

int kit::ReadInt(const char* section, const char* key, int def, int lo, int hi) {
    long long n;
    if (!ReadNumber(section, key, n)) return def;
    return n < lo ? lo : n > hi ? hi : static_cast<int>(n);
}

bool kit::ReadSwitch(const char* section, const char* key, bool def) {
    long long n;
    return ReadNumber(section, key, n) ? n != 0 : def;
}

int kit::ReadChoice(const char* section, const char* key, const char* const* values, int count, int def) {
    char text[kTextMax];
    if (!ReadRaw(section, key, text, sizeof(text))) return def;
    for (int i = 0; i < count; ++i) {
        if (lstrcmpiA(text, values[i]) == 0) return i;
    }
    Log(L"[%hs] %hs=%hs is not one of its choices; using %hs.", section, key, text, values[def]);
    return def;
}

void kit::ReadText(const char* section, const char* key, const char* def, wchar_t* out, int cap) {
    char text[kTextMax];
    if (!ReadRaw(section, key, text, sizeof(text))) lstrcpynA(text, def, sizeof(text));
    if (cap <= 0) return;
    int n = MultiByteToWideChar(kIniCodePage, 0, text, -1, out, cap);
    if (n == 0) out[0] = L'\0';  // too long for `out`: rather nothing than half
}

int kit::ReadKey(const char* section, const char* key, const char* def) {
    char text[64];
    if (!ReadRaw(section, key, text, sizeof(text))) lstrcpynA(text, def, sizeof(text));
    int vk = KeyCode(text);
    if (vk < 0) {
        Log(L"[%hs] %hs=%hs is not a key name this mod knows; the key does nothing.", section, key, text);
        return 0;
    }
    return vk;
}

int kit::ReadTable(const char* section, Row* rows, int max) {
    const DWORD cap = 32767;  // the most GetPrivateProfileSection returns
    char* text = static_cast<char*>(HeapAlloc(GetProcessHeap(), 0, cap));
    if (!text) return 0;
    DWORD size = GetPrivateProfileSectionA(section, text, cap, g_iniA);
    int n = 0;
    // "name=value\0name=value\0\0"
    for (char* line = text; line < text + size && *line && n < max; line += lstrlenA(line) + 1) {
        if (*line == ';' || *line == '#') continue;
        char* eq = line;
        while (*eq && *eq != '=') ++eq;
        if (!*eq || eq == line) continue;
        *eq = '\0';
        char* name = line;
        char* value = eq + 1;
        for (char* end = eq; end > name && (end[-1] == ' ' || end[-1] == '\t');) *--end = '\0';
        while (*value == ' ' || *value == '\t') ++value;
        for (char* end = value + lstrlenA(value); end > value && (end[-1] == ' ' || end[-1] == '\t');) *--end = '\0';
        Row& row = rows[n];
        if (!MultiByteToWideChar(kIniCodePage, 0, name, -1, row.name, kNameMax)) continue;
        if (!MultiByteToWideChar(kIniCodePage, 0, value, -1, row.value, kTextMax)) continue;
        ++n;
    }
    HeapFree(GetProcessHeap(), 0, text);
    return n;
}

// ---------------------------------------------------------------------------------------------
// The log: scripts\.log\<stem>.log

void kit::SetLogging(bool on) {
    if (InterlockedExchange(&g_logOn, on ? 1 : 0) == (on ? 1 : 0)) return;
    if (!on) return;
    wchar_t exe[MAX_PATH] = L"";
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* name = exe;
    for (DWORD i = 0; i < n; ++i) {
        if (exe[i] == L'\\' || exe[i] == L'/') name = exe + i + 1;
    }
    Log(L"%s %s in %s (process %lu)", g_stem, MOD_VERSION, name, GetCurrentProcessId());
}

void kit::Log(const wchar_t* format, ...) {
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
        wchar_t path[MAX_PATH] = L"";
        if (Append(path, MAX_PATH, g_folder) && Append(path, MAX_PATH, L"\\.log")) {
            CreateDirectoryW(path, nullptr);  // fails harmlessly if it exists
            if (Append(path, MAX_PATH, L"\\") && Append(path, MAX_PATH, g_stem) && Append(path, MAX_PATH, L".log")) {
                g_logFile = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            }
        }
    }
    if (g_logFile != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(g_logFile, utf8, static_cast<DWORD>(bytes - 1), &written, nullptr);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}

// ---------------------------------------------------------------------------------------------
// Keys and co-op

bool kit::GameInFront() {
    DWORD owner = 0;
    HWND front = GetForegroundWindow();  // the window the player is using, if any
    return front && GetWindowThreadProcessId(front, &owner) != 0 && owner == GetCurrentProcessId();
}

bool kit::InCoopSession() { return g_coop != 0; }

// ---------------------------------------------------------------------------------------------
// The exports

// LIVE SETTINGS & CO-OP SYNC calls this (by name, from the export table) after <stem>.ini changed
// while the game runs, on the game's thread. Every setting not marked `restart` takes effect from
// here. Returns 1: the new settings are in use (the worker follows within a moment). Returning 0
// would tell the player to restart the game instead.
extern "C" __declspec(dllexport) int __cdecl ConvictionReload() {
    if (!g_wake) return 1;  // idle (see DllMain): nothing to apply
    ReadSettingsNow(false);
    InterlockedExchange(&g_reloaded, 1);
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

    // <folder>\<stem>.asi
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return TRUE;  // path too long: stay idle
    DWORD slash = n, dot = n;
    while (slash > 0 && path[slash - 1] != L'\\' && path[slash - 1] != L'/') --slash;
    for (DWORD i = n; i > slash; --i) {
        if (path[i - 1] == L'.') {
            dot = i - 1;
            break;
        }
    }
    if (slash == 0 || dot == slash) return TRUE;
    path[dot] = L'\0';
    lstrcpynW(g_stem, path + slash, MAX_PATH);
    path[slash - 1] = L'\0';
    lstrcpynW(g_folder, path, MAX_PATH);

    wchar_t ini[MAX_PATH] = L"";
    if (!Append(ini, MAX_PATH, g_folder) || !Append(ini, MAX_PATH, L"\\") || !Append(ini, MAX_PATH, g_stem) ||
        !Append(ini, MAX_PATH, L".ini")) {
        return TRUE;
    }
    // The ANSI path. A folder name the ANSI code page can't write would come out with "?" in it;
    // GetShortPathNameW gives a plain one then (where Windows keeps short names).
    BOOL lossy = FALSE;
    if (!WideCharToMultiByte(CP_ACP, 0, ini, -1, g_iniA, MAX_PATH, nullptr, &lossy) || lossy) {
        wchar_t shortIni[MAX_PATH];
        DWORD s = GetShortPathNameW(ini, shortIni, MAX_PATH);
        if (!s || s >= MAX_PATH || !WideCharToMultiByte(CP_ACP, 0, shortIni, -1, g_iniA, MAX_PATH, nullptr, &lossy) ||
            lossy) {
            return TRUE;
        }
    }
    g_status[0] = L'\0';
    if (!Append(g_status, MAX_PATH, g_folder) || !Append(g_status, MAX_PATH, L"\\.sync\\Status.txt")) return TRUE;

    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_wake) return TRUE;
    HANDLE thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (!thread) {
        CloseHandle(g_wake);
        g_wake = nullptr;
        return TRUE;
    }
    CloseHandle(thread);
    return TRUE;
}
