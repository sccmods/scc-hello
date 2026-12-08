// Test host for the mod: it plays the game's part.
//
//   hello_test.exe <folder> <stem>          the kit's checks, then the mod (part 1 and 2)
//   hello_test.exe <folder> <stem> delay    the mod started with Delay=2 (part 3)
//
// <folder> holds a copy of <stem>.asi and <stem>.ini (tests\run.bat sets it up). Exit code 0 when
// every check passed.
//
// Part 1 checks the template's pure functions from src\modkit.h directly: key names, key presses,
// the co-op status file and WriteMemory. Keep it when you make your own mod.
// Parts 2 and 3 are about SCCHello: they open a window, load the mod like an ASI loader would and
// check that the window title follows the INI, also after ConvictionReload. Replace them with
// checks of what your mod does.
//
// What can't be checked here: real key presses (they would need this test's window in front,
// taking the keyboard from whoever runs it; part 1 checks the logic instead) and the beep of
// [List] Sound.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "modkit.h"

namespace {

int g_failed;

void Check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", what);
    fflush(stdout);
    if (!ok) ++g_failed;
}

// =============================================================================================
// Part 1: the kit
// =============================================================================================

void TestKeyNames() {
    // Every name SCC Mod Manager writes when a key is pressed in its key box, apart from letters,
    // digits, F keys and NumPad digits (the loops below), grouped by where the keys are.
    struct Expected {
        const char* text;
        int code;
    };
    const Expected named[] = {
        // Punctuation, left to right on a US keyboard
        {"`", VK_OEM_3}, {"-", VK_OEM_MINUS}, {"=", VK_OEM_PLUS}, {"[", VK_OEM_4},
        {"]", VK_OEM_6}, {",", VK_OEM_COMMA}, {".", VK_OEM_PERIOD}, {"/", VK_OEM_2},
        // Editing and moving around
        {"Backspace", VK_BACK}, {"Tab", VK_TAB}, {"CapsLock", VK_CAPITAL},
        {"Insert", VK_INSERT}, {"Delete", VK_DELETE}, {"Home", VK_HOME}, {"End", VK_END},
        {"PageUp", VK_PRIOR}, {"PageDown", VK_NEXT}, {"Up", VK_UP}, {"Down", VK_DOWN},
        {"Left", VK_LEFT}, {"Right", VK_RIGHT}, {"ScrollLock", VK_SCROLL}, {"Pause", VK_PAUSE},
        // The number pad's other keys
        {"Divide", VK_DIVIDE}, {"Multiply", VK_MULTIPLY}, {"Subtract", VK_SUBTRACT},
        {"Add", VK_ADD}, {"Decimal", VK_DECIMAL},
        // Modifiers, left side then right side
        {"LShift", VK_LSHIFT}, {"LCtrl", VK_LCONTROL}, {"LAlt", VK_LMENU},
        {"RAlt", VK_RMENU}, {"RCtrl", VK_RCONTROL}, {"RShift", VK_RSHIFT},
        // Mouse buttons
        {"Mouse3", VK_MBUTTON}, {"Mouse4", VK_XBUTTON1}, {"Mouse5", VK_XBUTTON2},
    };
    bool ok = true;
    char name[16];
    for (char c = 'A'; c <= 'Z'; ++c) {
        name[0] = c;
        name[1] = '\0';
        ok &= kit::KeyCode(name) == c;
        name[0] = static_cast<char>(c - 'A' + 'a');
        ok &= kit::KeyCode(name) == c;
    }
    for (char c = '0'; c <= '9'; ++c) {
        name[0] = c;
        name[1] = '\0';
        ok &= kit::KeyCode(name) == c;
        sprintf_s(name, "NumPad%c", c);
        ok &= kit::KeyCode(name) == VK_NUMPAD0 + (c - '0');
    }
    for (int f = 1; f <= 24; ++f) {
        sprintf_s(name, "F%d", f);
        ok &= kit::KeyCode(name) == VK_F1 + f - 1;
    }
    for (const Expected& e : named) {
        if (kit::KeyCode(e.text) != e.code) {
            printf("         KeyCode(\"%s\") = %d, wanted %d\n", e.text, kit::KeyCode(e.text), e.code);
            ok = false;
        }
    }
    Check(ok, "every key name SCC Mod Manager writes: letters, digits, F keys, NumPad keys and the rest");

    const Expected other[] = {
        {"MMB", VK_MBUTTON}, {"PgUp", VK_PRIOR},     {"PgDn", VK_NEXT}, {"Ins", VK_INSERT},
        {"Del", VK_DELETE},  {"Ctrl", VK_CONTROL},   {"Shift", VK_SHIFT}, {"Alt", VK_MENU},
        {"f10", VK_F10},     {"numpad5", VK_NUMPAD5}, {"pageup", VK_PRIOR}, {"  F7 ", VK_F7},
    };
    ok = true;
    for (const Expected& e : other) ok &= kit::KeyCode(e.text) == e.code;
    Check(ok, "the other spellings the manager shows, any case, blanks around");

    Check(kit::KeyCode("None") == 0 && kit::KeyCode("none") == 0 && kit::KeyCode("") == 0 &&
              kit::KeyCode("   ") == 0 && kit::KeyCode(nullptr) == 0,
          "None and nothing are unbound (0)");
    Check(kit::KeyCode("0") == '0', "\"0\" is the 0 key (what the manager writes for it)");
    const char* unknown[] = {"F0", "F25", "Space", "Enter", ";", "NumPad10", "Esc", "Mouse1", "AB", "0x41"};
    ok = true;
    for (const char* n : unknown) ok &= kit::KeyCode(n) == -1;
    Check(ok, "names the manager never writes are unknown (-1)");
}

void TestKeyEdge() {
    const int vk = VK_F7;
    kit::KeyEdge e;
    bool ok = !e.Step(vk, false, true);   // first look: the binding is new
    ok &= e.Step(vk, true, true);         // pressed with the game in front
    ok &= !e.Step(vk, true, true);        // held: no repeat
    ok &= !e.Step(vk, false, true);       // let go
    ok &= e.Step(vk, true, true);         // pressed again
    Check(ok, "a key press counts once, holding it doesn't repeat");

    ok = !e.Step(vk, false, false);
    ok &= !e.Step(vk, true, false);       // pressed in another window
    ok &= !e.Step(vk, true, true);        // still held when the game comes to the front
    ok &= !e.Step(vk, false, true);
    ok &= e.Step(vk, true, true);
    Check(ok, "presses in other windows don't count, not even when the game comes to the front");

    ok = !e.Step(VK_F8, true, true);      // binding changed while a key is down
    ok &= !e.Step(VK_F8, true, true);
    ok &= !e.Step(VK_F8, false, true);
    ok &= e.Step(VK_F8, true, true);
    ok &= !e.Step(0, true, true) && !e.Step(0, false, true) && !e.Step(0, true, true);
    Check(ok, "a new binding waits for the next press; no binding never counts");
}

void TestCoopStatus() {
    const DWORD pid = GetCurrentProcessId();
    char text[256];
    auto coop = [&](const char* format, DWORD id) {
        int n = sprintf_s(text, format, static_cast<unsigned long>(id));
        return kit::CoopInStatus(text, static_cast<size_t>(n), pid);
    };
    Check(coop("; a comment\r\nPid=%lu\r\nOther=1\r\nRole=host\r\nMore=x\r\n", pid),
          "Status.txt: Role=host of this process (other lines don't matter)");
    Check(coop("Pid=%lu\r\nRole=guest\r\n", pid), "Status.txt: Role=guest of this process");
    Check(!coop("Pid=%lu\r\nRole=solo\r\n", pid), "Status.txt: Role=solo is no co-op session");
    Check(!coop("Pid=%lu\r\nRole=host\r\n", pid + 4), "Status.txt of another process (left over) doesn't count");
    Check(coop("Role = Guest\nPid = %lu\n", pid), "Status.txt: any order, blanks and case, \\n line ends");
    Check(!coop("Pid=%lu9\r\nRole=host\r\n", pid) && !coop("Pid=%lu\r\nRole=hostess\r\n", pid) &&
              !coop("Role=host\r\nPid=x%lu\r\n", pid) && !kit::CoopInStatus("", 0, pid),
          "Status.txt: other values and an empty file are no co-op session");
}

void TestWriteMemory() {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    auto* page = static_cast<unsigned char*>(VirtualAlloc(nullptr, si.dwPageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!page) {
        Check(false, "WriteMemory: a page to try it on");
        return;
    }
    memset(page, 0xCC, 64);
    DWORD old = 0;
    VirtualProtect(page, si.dwPageSize, PAGE_EXECUTE_READ, &old);  // like the game's code
    const unsigned char patch[] = {0x90, 0x90, 0xC3};
    bool ok = kit::WriteMemory(page + 16, patch, sizeof(patch));
    ok &= page[15] == 0xCC && page[16] == 0x90 && page[17] == 0x90 && page[18] == 0xC3 && page[19] == 0xCC;
    MEMORY_BASIC_INFORMATION mbi = {};
    VirtualQuery(page + 16, &mbi, sizeof(mbi));
    ok &= mbi.Protect == PAGE_EXECUTE_READ;
    ok &= !kit::WriteMemory(nullptr, patch, sizeof(patch)) && !kit::WriteMemory(page, patch, 0);
    Check(ok, "WriteMemory patches read-only code and restores its protection");
    VirtualFree(page, 0, MEM_RELEASE);
}

// =============================================================================================
// Parts 2 and 3: SCCHello
// =============================================================================================

const wchar_t kTitle[] = L"SCC Hello Test";
constexpr DWORD kStartMs = 10000;   // first title change: the worker thread has to start
constexpr DWORD kChangeMs = 5000;   // after a reload or a title change
constexpr DWORD kStallMs = 1500;    // a "busy game": longer than the mod waits for an answer
constexpr DWORD kCoopMs = 1500;     // the mod looks at .sync\Status.txt every 500 ms: wait this long

HWND g_window;
wchar_t g_ini[MAX_PATH], g_log[MAX_PATH], g_status[MAX_PATH];
bool g_stallNext;  // be slow with the mod's next WM_SETTEXT
bool g_stalled;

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

void Title(wchar_t* out, int cap) { GetWindowTextW(g_window, out, cap); }

// Handles the window's messages (the mod talks to it by message) for `ms`.
void Pause(DWORD ms) {
    const DWORD start = GetTickCount();
    while (GetTickCount() - start < ms) {
        Pump();
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
    }
}

// Handles the window's messages and waits up to `ms` for its title to become `want`.
bool WaitForTitle(const wchar_t* want, DWORD ms) {
    const DWORD start = GetTickCount();
    wchar_t title[600] = L"";
    for (;;) {
        Pump();
        Title(title, ARRAYSIZE(title));
        if (wcscmp(title, want) == 0) return true;
        if (GetTickCount() - start > ms) {
            wprintf(L"         wanted \"%ls\", the title is \"%ls\"\n", want, title);
            return false;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
    }
}

// Waits up to `ms` for the title to be anything but `from`.
bool WaitForChange(const wchar_t* from, DWORD ms) {
    const DWORD start = GetTickCount();
    wchar_t title[600] = L"";
    for (;;) {
        Pump();
        Title(title, ARRAYSIZE(title));
        if (wcscmp(title, from) != 0) return true;
        if (GetTickCount() - start > ms) {
            wprintf(L"         the title stayed \"%ls\"\n", title);
            return false;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
    }
}

// Handles the window's messages for `ms` and checks that its title stays `want` all the time.
bool TitleStays(const wchar_t* want, DWORD ms) {
    const DWORD start = GetTickCount();
    wchar_t title[600] = L"";
    while (GetTickCount() - start < ms) {
        Pump();
        Title(title, ARRAYSIZE(title));
        if (wcscmp(title, want) != 0) {
            wprintf(L"         wanted \"%ls\", the title became \"%ls\"\n", want, title);
            return false;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
    }
    return true;
}

bool SetIni(const wchar_t* section, const wchar_t* key, const wchar_t* value) {
    bool ok = WritePrivateProfileStringW(section, key, value, g_ini) != 0;
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, g_ini);  // flush to disk
    return ok;
}

// Writes scripts\.sync\Status.txt with the two lines the kit reads; nullptr deletes it.
bool SetStatus(DWORD pid, const char* role) {
    if (!role) return DeleteFileW(g_status) != 0;
    char text[200];
    int n = sprintf_s(text, "Pid=%lu\r\nRole=%s\r\n", static_cast<unsigned long>(pid), role);
    HANDLE f = CreateFileW(g_status, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(f, text, static_cast<DWORD>(n), &written, nullptr) && written == static_cast<DWORD>(n);
    CloseHandle(f);
    return ok;
}

// True if the log (UTF-8) has `text` in it.
bool LogHas(const char* text) {
    HANDLE f = CreateFileW(g_log, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    static char data[1 << 20];
    DWORD size = 0;
    ReadFile(f, data, sizeof(data) - 1, &size, nullptr);
    CloseHandle(f);
    data[size] = '\0';
    bool found = strstr(data, text) != nullptr;
    if (!found) printf("         the log has no \"%s\"\n", text);
    return found;
}

using Reload = int(__cdecl*)();

HMODULE LoadMod(const wchar_t* folder, const wchar_t* stem, Reload* reload) {
    wchar_t asi[MAX_PATH];
    swprintf(asi, MAX_PATH, L"%ls\\%ls.asi", folder, stem);
    HMODULE mod = LoadLibraryW(asi);
    Check(mod != nullptr, "the .asi loads");
    if (!mod) return nullptr;
    *reload = reinterpret_cast<Reload>(GetProcAddress(mod, "ConvictionReload"));
    Check(*reload != nullptr, "it exports ConvictionReload");
    return *reload ? mod : nullptr;
}

// Part 2: SCCHello through INI changes and reloads.
void TestMod(const wchar_t* folder, const wchar_t* stem) {
    Reload reload = nullptr;
    if (!LoadMod(folder, stem, &reload)) return;

    // ---- [Hello], as in SCCHello 1.0
    Check(WaitForTitle(L"SCC Hello Test - Hello from scc-hello", kStartMs), "the greeting is added at start");

    Check(SetIni(L"Hello", L"Greeting", L"Hi") && SetIni(L"Hello", L"Position", L"Start"), "INI: Greeting=Hi, Position=Start");
    Check(reload() == 1, "ConvictionReload returns 1");
    Check(WaitForTitle(L"Hi - SCC Hello Test", kChangeMs), "after the reload: new greeting, before the title (field, choice)");

    Check(SetIni(L"Hello", L"Enabled", L"0") && reload() == 1, "INI: Enabled=0, reload");
    Check(WaitForTitle(kTitle, kChangeMs), "the original title is back (master switch off)");
    Check(SetIni(L"Hello", L"Enabled", L"1") && reload() == 1, "INI: Enabled=1, reload");
    Check(WaitForTitle(L"Hi - SCC Hello Test", kChangeMs), "the greeting is back");

    SetWindowTextW(g_window, L"SCC Hello Test 2");
    Check(WaitForTitle(L"Hi - SCC Hello Test 2", kChangeMs), "a title the game sets itself gets the greeting too");

    // A busy game: the mod's new title arrives after it stopped waiting. That title is still the
    // mod's own and must not get the greeting a second time.
    Check(SetIni(L"Hello", L"Greeting", L"Busy") && reload() == 1, "INI: Greeting=Busy, reload");
    g_stallNext = true;
    Check(WaitForTitle(L"Busy - SCC Hello Test 2", kChangeMs + kStallMs), "with the game busy for a moment: new greeting");
    Check(g_stalled, "the game was busy while the mod set the title");
    Check(TitleStays(L"Busy - SCC Hello Test 2", 2500), "the greeting is not added twice");

    Check(SetIni(L"Hello", L"Position", L"Middle") && reload() == 1, "INI: Position=Middle (not a choice), reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Busy", kChangeMs), "an unknown choice falls back to End");
    Check(LogHas("[Hello] Position=Middle is not one of its choices"), "...and the log says so");
    Check(SetIni(L"Hello", L"Position", L"start") && reload() == 1, "INI: Position=start, reload");
    Check(WaitForTitle(L"Busy - SCC Hello Test 2", kChangeMs), "choices match in any case, as in the manager");
    Check(SetIni(L"Hello", L"Position", L"End") && reload() == 1, "INI: Position=End, reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Busy", kChangeMs), "back after the title");

    // ---- [List] and the hidden table [Greetings]
    Check(SetIni(L"List", L"Greeting", L"Welcome") && reload() == 1, "INI: [List] Greeting=Welcome, reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Welcome back", kChangeMs), "the choice picks a line of the hidden table");
    Check(SetIni(L"Greetings", L"Welcome", L"Welcome back, tester") && reload() == 1, "INI: [Greetings] Welcome=..., reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Welcome back, tester", kChangeMs), "the hidden table changes live too");
    Check(SetIni(L"List", L"Greeting", L"evening") && reload() == 1, "INI: [List] Greeting=evening, reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Good evening", kChangeMs), "any case");
    Check(SetIni(L"List", L"Greeting", L"Nope") && reload() == 1, "INI: [List] Greeting=Nope, reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Busy", kChangeMs), "a name the table doesn't have: your own greeting");
    Check(SetIni(L"Hello", L"Greeting", L"") && SetIni(L"List", L"Greeting", L"Own") && reload() == 1,
          "INI: [Hello] Greeting= (empty), [List] Greeting=Own, reload");
    Check(WaitForTitle(L"SCC Hello Test 2", kChangeMs), "no greeting: only the game's title");

    // ---- [List] Every (solo) and co-op
    Check(SetIni(L"Hello", L"Greeting", L"Hi") && SetIni(L"List", L"Greeting", L"Hello") &&
              SetIni(L"List", L"Every", L"1") && reload() == 1,
          "INI: Greeting=Hi, [List] Greeting=Hello, Every=1, reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Hello from scc-hello", kChangeMs), "the picked greeting first");
    Check(WaitForTitle(L"SCC Hello Test 2 - Welcome back, tester", 4000), "after a second: the next one of the list");
    Check(WaitForTitle(L"SCC Hello Test 2 - Good evening", 4000), "and the next");
    Check(WaitForTitle(L"SCC Hello Test 2 - Hi", 4000), "and round to your own greeting");

    const DWORD pid = GetCurrentProcessId();
    Check(SetStatus(pid, "host"), "co-op: .sync\\Status.txt says this process hosts");
    Pause(kCoopMs);
    Check(WaitForTitle(L"SCC Hello Test 2 - Hello from scc-hello", kChangeMs), "co-op: back to the picked greeting");
    Check(TitleStays(L"SCC Hello Test 2 - Hello from scc-hello", 2500), "co-op: CHANGE EVERY (solo) does nothing");
    Check(LogHas("Co-op session: yes"), "co-op: the log says so");

    Check(SetStatus(pid, "solo"), "co-op over: Role=solo");
    Check(WaitForTitle(L"SCC Hello Test 2 - Welcome back, tester", kCoopMs + 3000), "CHANGE EVERY works again");
    Check(SetStatus(pid + 4, "host"), "Status.txt of another process (left over from an earlier game)");
    Check(WaitForChange(L"SCC Hello Test 2 - Welcome back, tester", 3000) &&
              WaitForChange(L"SCC Hello Test 2 - Good evening", 3000),
          "...is no co-op session: CHANGE EVERY goes on");
    Check(SetStatus(pid, "guest"), "co-op: Role=guest");
    Pause(kCoopMs);
    Check(WaitForTitle(L"SCC Hello Test 2 - Hello from scc-hello", kChangeMs) &&
              TitleStays(L"SCC Hello Test 2 - Hello from scc-hello", 2500),
          "co-op as guest: CHANGE EVERY does nothing either");
    Check(SetStatus(pid, nullptr), "no Status.txt (LIVE SETTINGS & CO-OP SYNC not installed)");
    Check(WaitForChange(L"SCC Hello Test 2 - Hello from scc-hello", kCoopMs + 3000), "no co-op session: CHANGE EVERY goes on");

    Check(SetIni(L"List", L"Every", L"0") && reload() == 1, "INI: Every=0, reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Hello from scc-hello", kChangeMs) &&
              TitleStays(L"SCC Hello Test 2 - Hello from scc-hello", 2000),
          "a reload goes back to the picked greeting, which stays");

    // ---- [Keys]: the names reach the mod (presses can't be made here; part 1 checks the logic)
    Check(SetIni(L"Keys", L"Next", L"PgDn") && SetIni(L"Keys", L"Toggle", L"numpad5") && reload() == 1,
          "INI: Next=PgDn, Toggle=numpad5, reload");
    Check(LogHas("Next=0x22 Toggle=0x65"), "the mod reads them as Page Down and NumPad 5");
    Check(SetIni(L"Keys", L"Next", L"Space") && SetIni(L"Keys", L"Toggle", L"None") && reload() == 1,
          "INI: Next=Space, Toggle=None, reload");
    Check(LogHas("[Keys] Next=Space is not a key name") && LogHas("Next=0x00 Toggle=0x00"),
          "an unknown name and None: no key");

    // ---- restart: Delay is read at start only
    Check(SetIni(L"Hello", L"Delay", L"30") && SetIni(L"Hello", L"Greeting", L"Later") &&
              SetIni(L"List", L"Greeting", L"Own") && reload() == 1,
          "INI: Delay=30 (restart), Greeting=Later, [List] Greeting=Own, reload");
    Check(WaitForTitle(L"SCC Hello Test 2 - Later", kChangeMs), "the live setting applies at once, Delay waits");
    Check(LogHas("Delay=30 applies from the next start"), "...and the log says Delay waits for the next start");
    Check(SetIni(L"Hello", L"Delay", L"0") && reload() == 1, "INI: Delay=0, reload");

    // ---- Text beyond ASCII: SCC Mod Manager writes INIs in Latin-1
    if (GetACP() == 1252) {
        char ini[MAX_PATH];
        WideCharToMultiByte(CP_ACP, 0, g_ini, -1, ini, MAX_PATH, nullptr, nullptr);
        // "Grüße à tous" in Latin-1 bytes, as the manager writes it
        bool ok = WritePrivateProfileStringA("Hello", "Greeting", "Gr\xFC\xDF" "e \xE0 tous", ini) != 0;
        WritePrivateProfileStringA(nullptr, nullptr, nullptr, ini);
        Check(ok && reload() == 1, "INI: Greeting=Gr\xC3\xBC\xC3\x9F" "e \xC3\xA0 tous in Latin-1, reload");
        Check(WaitForTitle(L"SCC Hello Test 2 - Grüße à tous", kChangeMs), "letters beyond ASCII arrive as written");
    } else {
        printf("  skip  letters beyond ASCII (this PC's ANSI code page is %u, not 1252)\n", GetACP());
    }

    Check(GetFileAttributesW(g_log) != INVALID_FILE_ATTRIBUTES, "the log is written to .log\\<stem>.log");
}

// Part 3: SCCHello started with Delay=2. Delay is marked `restart`: it only counts at start.
void TestDelay(const wchar_t* folder, const wchar_t* stem) {
    Check(SetIni(L"Hello", L"Delay", L"2"), "INI before the start: Delay=2");
    Reload reload = nullptr;
    if (!LoadMod(folder, stem, &reload)) return;
    Check(TitleStays(kTitle, 1200), "the title stays as it is for a while");
    Check(WaitForTitle(L"SCC Hello Test - Hello from scc-hello", kStartMs), "then the greeting is added");
    Check(LogHas("waiting 2 s (Delay)"), "the log says it waited");
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 3 || argc > 4 || (argc == 4 && wcscmp(argv[3], L"delay") != 0)) {
        fprintf(stderr, "usage: hello_test.exe <folder> <stem> [delay]\n");
        return 2;
    }
    const wchar_t* folder = argv[1];
    const wchar_t* stem = argv[2];
    const bool delay = argc == 4;
    swprintf(g_ini, MAX_PATH, L"%ls\\%ls.ini", folder, stem);
    swprintf(g_log, MAX_PATH, L"%ls\\.log\\%ls.log", folder, stem);
    swprintf(g_status, MAX_PATH, L"%ls\\.sync\\Status.txt", folder);

    if (!delay) {
        printf("The kit (src\\modkit.h):\n");
        TestKeyNames();
        TestKeyEdge();
        TestCoopStatus();
        TestWriteMemory();
        printf("The mod:\n");
    }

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

    wchar_t sync[MAX_PATH];
    swprintf(sync, MAX_PATH, L"%ls\\.sync", folder);
    CreateDirectoryW(sync, nullptr);

    if (delay) {
        TestDelay(folder, stem);
    } else {
        TestMod(folder, stem);
    }

    printf(g_failed ? "%d check(s) failed.\n" : "All checks passed.\n", g_failed);
    fflush(stdout);
    // Return without FreeLibrary: an ASI stays loaded for the whole run, like in the game.
    return g_failed ? 1 : 0;
}
