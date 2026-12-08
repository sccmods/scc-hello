// SCCHello.cpp - the example mod: a greeting in the game's window title.
//
// This file is "your mod": replace it with your own. The template's reusable part (modkit.h and
// modkit.cpp) loads it, calls the two functions at the bottom of this file, and gives it the INI,
// the log, keys and the co-op state.
//
// SCCHello doesn't touch the game itself (no hooks, no patched memory), so it works with every
// build of the game. It changes the title of the game's main window by sending it messages:
//   mod::ReadSettings  reads SCCHello.ini into a Settings value: at start, and again from
//                      ConvictionReload each time the INI is saved while the game runs.
//   mod::Update        runs on the kit's worker thread: watches the keys, moves on to the next
//                      greeting (CHANGE EVERY) and keeps the window's title right, also when the
//                      game re-creates its window or sets a title of its own.
// Only the worker talks to the window, so a reload never waits for it.

#include "modkit.h"

namespace {

constexpr int kTitleMax = 512;    // characters of a window title we read or write
constexpr int kListMax = 16;      // lines of [Greetings] that are used
constexpr int kDelayMax = 60;     // [Hello] Delay, seconds
constexpr int kEveryMax = 3600;   // [List] Every, seconds
constexpr DWORD kCheckMs = 1000;  // how often the title is checked
constexpr DWORD kIdleMs = 250;    // how often Update runs without keys to watch
constexpr DWORD kKeyMs = 20;      // ...and with keys to watch
constexpr UINT kAnswerMs = 1000;  // longest wait for the window to answer a message
constexpr int kMaxUndone = 5;     // the window undid our title this often in a row: leave it be

// ---------------------------------------------------------------------------------------------
// The settings: one member per key of SCCHello.ini

const char* const kPositions[] = {"End", "Start"};  // [Hello] Position, a choice

struct Settings {
    // [Hello]
    bool enabled;                     // Enabled (master)
    wchar_t greeting[kit::kTextMax];  // Greeting
    bool before;                      // Position=Start
    bool log;                         // Log (hide)
    // [List]
    wchar_t pick[kit::kNameMax];      // Greeting: Own, or the name of a line of [Greetings]
    int every;                        // Every: seconds, 0 = never (solo)
    bool sound;                       // Sound (local)
    // [Keys], a solo section
    bool keys;                        // Enabled
    int next;                         // Next: virtual-key code, 0 = none
    int toggle;                       // Toggle
    // [Greetings], a hidden table
    int rows;
    kit::Row table[kListMax];
};

kit::Shared<Settings> g_settings;
int g_delay;  // [Hello] Delay. Marked `restart`: read at start only.

// ---------------------------------------------------------------------------------------------
// The greeting list: your own greeting (when there is one), then the lines of [Greetings]

int ListSize(const Settings& s) { return (s.greeting[0] ? 1 : 0) + s.rows; }

const wchar_t* ListItem(const Settings& s, int i) {
    if (s.greeting[0]) {
        if (i == 0) return s.greeting;
        --i;
    }
    return s.table[i].value;
}

// Where [List] Greeting points in the list: -1 for an empty own greeting (no greeting).
int Picked(const Settings& s) {
    for (int i = 0; i < s.rows; ++i) {
        if (lstrcmpiW(s.pick, s.table[i].name) == 0) return (s.greeting[0] ? 1 : 0) + i;
    }
    return s.greeting[0] ? 0 : -1;  // Own (or a name the table doesn't have)
}

// ---------------------------------------------------------------------------------------------
// The worker's state (only mod::Update and what it calls touch it)

Settings g_s;              // the settings in use
bool g_coop;               // kit::InCoopSession() when last looked at
int g_step;                // NEXT GREETING and CHANGE EVERY: how far past the picked greeting
bool g_hidden;             // SHOW / HIDE
DWORD g_changedAt;         // when the greeting last changed (for CHANGE EVERY)
kit::Key g_nextKey, g_toggleKey;

HWND g_window;             // the game's main window, once found
bool g_known;              // g_original holds this window's own title
bool g_firstWindow = true; // Delay only applies to the first window
bool g_waiting;            // Delay: not yet
DWORD g_waitUntil;
DWORD g_checkedAt;
int g_undone;              // checks in a row that found our title replaced

// Kept out of the stack on purpose: a message that timed out may still be answered later, and
// its buffer must still be ours when that happens.
wchar_t g_original[kTitleMax];  // the game's own title
wchar_t g_written[kTitleMax];   // the title as we last left it
wchar_t g_sent[kTitleMax];      // a title we sent that the window didn't confirm in time
wchar_t g_current[kTitleMax];
wchar_t g_wanted[kTitleMax];

// The greeting to show now ("" for none).
const wchar_t* Greeting() {
    if (!g_s.enabled || g_hidden) return L"";
    int n = ListSize(g_s);
    int i = Picked(g_s);
    if (n == 0 || (i < 0 && g_step == 0)) return L"";
    return ListItem(g_s, (i + g_step) % n);
}

// NEXT GREETING, or CHANGE EVERY.
void NextGreeting(DWORD now, const wchar_t* why) {
    int n = ListSize(g_s);
    if (n > 0) g_step = g_step % n + 1;  // 1..n: round the list, never back to "none"
    g_hidden = false;
    g_changedAt = now;
    if (g_s.sound) MessageBeep(MB_OK);
    kit::Log(L"%s: \"%s\"", why, Greeting());
}

// ---------------------------------------------------------------------------------------------
// The window

void Append(wchar_t* dst, int cap, const wchar_t* src) {
    int n = lstrlenW(dst);
    while (*src && n < cap - 1) dst[n++] = *src++;
    dst[n] = L'\0';
}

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
void Compose(const wchar_t* original, wchar_t* out) {
    const wchar_t* greeting = Greeting();
    out[0] = L'\0';
    if (!greeting[0]) {
        Append(out, kTitleMax, original);
    } else if (!original[0]) {
        Append(out, kTitleMax, greeting);
    } else if (g_s.before) {
        Append(out, kTitleMax, greeting);
        Append(out, kTitleMax, L" - ");
        Append(out, kTitleMax, original);
    } else {
        Append(out, kTitleMax, original);
        Append(out, kTitleMax, L" - ");
        Append(out, kTitleMax, greeting);
    }
}

// Brings the window's title in line with the settings.
void Apply() {
    if (g_undone >= kMaxUndone) return;           // paused until a reload or a new window
    if (!GetTitle(g_window, g_current)) return;   // busy: try again next time
    bool ours = g_known && (lstrcmpW(g_current, g_written) == 0 || (g_sent[0] && lstrcmpW(g_current, g_sent) == 0));
    g_sent[0] = L'\0';
    if (ours) {
        g_undone = 0;
    } else {
        // A new window, or a title the game set itself: that is the title to build on. A window
        // that cuts titles short or keeps its own would undo ours every time: give up after a few.
        if (g_known && ++g_undone == kMaxUndone) {
            kit::Log(L"The window keeps replacing its title; leaving it alone until the settings change.");
            return;
        }
        lstrcpynW(g_original, g_current, kTitleMax);
        g_known = true;
        kit::Log(L"Window title of the game: \"%s\"", g_original);
    }
    Compose(g_original, g_wanted);
    if (lstrcmpW(g_current, g_wanted) == 0) {
        lstrcpynW(g_written, g_current, kTitleMax);
        return;
    }
    if (!SetTitle(g_window, g_wanted)) {
        // Busy: try again next time. The window may still take this title once it catches up;
        // then it is ours, not one the game set (don't add the greeting to it a second time).
        lstrcpynW(g_sent, g_wanted, kTitleMax);
        kit::Log(L"The window is busy; sent \"%s\" without an answer.", g_wanted);
        return;
    }
    lstrcpynW(g_written, g_wanted, kTitleMax);
    kit::Log(L"Window title set to \"%s\"", g_wanted);
}

}  // namespace

// =============================================================================================
// The two functions the kit calls (see modkit.h)
// =============================================================================================

void mod::ReadSettings(bool atStart) {
    static Settings s;  // a few KB: kept off the stack of the thread calling ConvictionReload

    s.log = kit::ReadSwitch("Hello", "Log", true);
    kit::SetLogging(s.log);  // first, so the rest can be logged
    s.enabled = kit::ReadSwitch("Hello", "Enabled", true);
    kit::ReadText("Hello", "Greeting", "Hello from scc-hello", s.greeting, kit::kTextMax);
    s.before = kit::ReadChoice("Hello", "Position", kPositions, 2, 0) == 1;

    kit::ReadText("List", "Greeting", "Own", s.pick, kit::kNameMax);
    s.every = kit::ReadInt("List", "Every", 0, 0, kEveryMax);
    s.sound = kit::ReadSwitch("List", "Sound", false);

    s.keys = kit::ReadSwitch("Keys", "Enabled", true);
    s.next = kit::ReadKey("Keys", "Next", "F7");
    s.toggle = kit::ReadKey("Keys", "Toggle", "None");

    s.rows = kit::ReadTable("Greetings", s.table, kListMax);

    // A `restart` key: read it at start only. Reading it again here only serves the log.
    int delay = kit::ReadInt("Hello", "Delay", 0, 0, kDelayMax);
    if (atStart) {
        g_delay = delay;
    } else if (delay != g_delay) {
        kit::Log(L"Delay=%d applies from the next start (marked restart); still %d now.", delay, g_delay);
    }

    kit::Log(L"Settings (%s): Enabled=%d Greeting=\"%s\" Position=%hs Delay=%d", atStart ? L"start" : L"reload",
             s.enabled ? 1 : 0, s.greeting, kPositions[s.before ? 1 : 0], g_delay);
    kit::Log(L"  List: Greeting=%s Every=%d Sound=%d; Keys: Enabled=%d Next=0x%02X Toggle=0x%02X; %d greetings",
             s.pick, s.every, s.sound ? 1 : 0, s.keys ? 1 : 0, s.next, s.toggle, s.rows);
    bool found = lstrcmpiW(s.pick, L"Own") == 0;
    for (int i = 0; i < s.rows && !found; ++i) found = lstrcmpiW(s.pick, s.table[i].name) == 0;
    if (!found) kit::Log(L"  [List] Greeting=%s is not a line of [Greetings]; using your own greeting.", s.pick);

    g_settings.Set(s);
}

DWORD mod::Update(bool reloaded) {
    DWORD now = GetTickCount();
    bool check = false;  // look at the title now, not just every kCheckMs

    if (reloaded) {
        // New settings: start again from the greeting they pick, shown.
        g_s = g_settings.Get();
        g_step = 0;
        g_hidden = false;
        g_changedAt = now;
        g_undone = 0;
        check = true;
    }

    // Everything solo (CHANGE EVERY and the whole [Keys] section) does nothing in co-op, and what
    // it changed is undone when a session begins.
    bool coop = kit::InCoopSession();
    if (coop != g_coop) {
        g_coop = coop;
        if (coop) {
            g_step = 0;
            g_hidden = false;
        }
        g_changedAt = now;
        check = true;
    }

    // [Keys]: 0 tells kit::Key the key does nothing now.
    bool keys = g_s.enabled && g_s.keys && !coop;
    bool front = kit::GameInFront();
    if (g_nextKey.Pressed(keys ? g_s.next : 0, front)) {
        NextGreeting(now, L"NEXT GREETING");
        check = true;
    }
    if (g_toggleKey.Pressed(keys ? g_s.toggle : 0, front)) {
        g_hidden = !g_hidden;
        g_changedAt = now;
        if (g_s.sound) MessageBeep(MB_OK);
        kit::Log(L"SHOW / HIDE: the greeting is %s", g_hidden ? L"hidden" : L"shown");
        check = true;
    }

    // [List] Every.
    if (g_s.enabled && g_s.every > 0 && !coop && !g_hidden && ListSize(g_s) > 1 &&
        now - g_changedAt >= static_cast<DWORD>(g_s.every) * 1000) {
        NextGreeting(now, L"CHANGE EVERY");
        check = true;
    }

    // The window.
    if (g_window && !IsWindow(g_window)) {
        kit::Log(L"The window closed; looking for the next one.");
        g_window = nullptr;
    }
    if (!g_window) {
        g_window = MainWindow();
        if (!g_window) return kIdleMs;
        g_known = false;
        g_undone = 0;
        check = true;
        if (g_firstWindow) {
            g_firstWindow = false;
            if (g_delay > 0) {
                kit::Log(L"Window found; waiting %d s (Delay).", g_delay);
                g_waiting = true;
                g_waitUntil = now + static_cast<DWORD>(g_delay) * 1000;
            }
        }
    }
    if (g_waiting) {
        if (static_cast<LONG>(now - g_waitUntil) < 0) return kIdleMs;
        g_waiting = false;
        check = true;
    }
    if (check || now - g_checkedAt >= kCheckMs) {
        g_checkedAt = now;
        Apply();
    }
    return keys && (g_s.next || g_s.toggle) ? kKeyMs : kIdleMs;
}
