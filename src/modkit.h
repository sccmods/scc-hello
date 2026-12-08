// modkit.h - the reusable part of this template: what every mod for SCC Mod Manager needs, apart
// from what the mod itself does.
//
// Keep modkit.h and modkit.cpp as they are. Write your mod in its own .cpp file (SCCHello.cpp is
// the example): it fills in the two functions of namespace `mod` below and uses `kit` for the rest.
//
// What the kit does:
//   DllMain           works out the folder and the stem from the .asi's own file name and starts
//                     one worker thread. Nothing else: the loader lock is held in DllMain.
//   The worker        calls mod::ReadSettings(true) once, then mod::Update() again and again.
//   ConvictionReload  the export that LIVE SETTINGS & CO-OP SYNC calls after the INI changed while
//                     the game runs: mod::ReadSettings(false), then the worker is woken up.
//   kit::Read*        the INI beside the .asi.
//   kit::Log          scripts\.log\<stem>.log, UTF-8, started fresh each time the game starts.
//   kit::Key          a key press, only while the game's window is in front.
//   kit::InCoopSession  whether a co-op session is running (`solo` settings must then do nothing).
//   kit::Shared<T>   a value one thread writes and others read, such as the settings.
//   kit::WriteMemory  for mods that patch the game's code or data (SCCHello doesn't).
//
// The functions marked "pure" below use nothing but their arguments; tests/hello_test.cpp calls
// them directly.

#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// =============================================================================================
// Your mod fills in these two (see SCCHello.cpp)
// =============================================================================================

namespace mod {

// Reads the INI with kit::Read* and stores the result (kit::Shared<T>::Set).
//   atStart = true:  once, on the worker thread, before the first Update.
//   atStart = false: from ConvictionReload, after the INI changed while the game runs. This may
//                    be the game's own thread: read and store, nothing slow, never wait.
// Read the keys marked `restart` in the INI only when atStart is true. The kit never runs two
// ReadSettings at once.
void ReadSettings(bool atStart);

// The mod's work, on the worker thread. `reloaded` is true on the first call and after every
// reload: fetch the settings again (kit::Shared<T>::Get). Return how many milliseconds may pass
// before the next call. The kit calls sooner after a reload, and at least twice a second.
DWORD Update(bool reloaded);

}  // namespace mod

// =============================================================================================
// What the kit gives your mod
// =============================================================================================

namespace kit {

constexpr int kTextMax = 256;   // characters of a text value, with the terminating zero
                                // (SCC Mod Manager allows 255 characters per value)
constexpr int kNameMax = 32;    // characters of a table row's name, with the terminating zero

// ---- Files ----------------------------------------------------------------------------------

const wchar_t* Stem();    // the .asi's file name without ".asi", e.g. L"SCCHello"
const wchar_t* Folder();  // the folder it was loaded from: the game's scripts folder
const char* IniPath();    // <Folder>\<Stem>.ini, as the GetPrivateProfile*A functions want it

// ---- The INI --------------------------------------------------------------------------------
// All of them read <stem>.ini with the ANSI GetPrivateProfile*A functions and its full path.
// A missing key, or a value they can't use, gives `def`.

// A whole number, clamped to lo..hi.
int ReadInt(const char* section, const char* key, int def, int lo, int hi);
// A `switch`: 0 = false, any other number = true.
bool ReadSwitch(const char* section, const char* key, bool def);
// A `choice`: the index of the value in `values` (any case), or `def`.
int ReadChoice(const char* section, const char* key, const char* const* values, int count, int def);
// A `field` of text. SCC Mod Manager writes INIs in Latin-1; this decodes them as Windows-1252,
// which is the same for everything the manager writes and also right for "€" typed in Notepad.
void ReadText(const char* section, const char* key, const char* def, wchar_t* out, int cap);
// A `key`: its virtual-key code, or 0 for none. An unknown name is logged and counts as none.
int ReadKey(const char* section, const char* key, const char* def);

// One `Name=value` line of a table section (a section marked `;@section hide`).
struct Row {
    wchar_t name[kNameMax];
    wchar_t value[kTextMax];
};
// Reads up to `max` rows of `section` in file order; returns how many. Comment lines are skipped.
int ReadTable(const char* section, Row* rows, int max);

// ---- The log --------------------------------------------------------------------------------

// Logging is off until the mod switches it on (usually from a hidden `Log` key in its INI).
void SetLogging(bool on);
// One line, wsprintf format: %s is a wide string, %hs a narrow one. At most 1024 characters.
void Log(const wchar_t* format, ...);

// ---- Keys -----------------------------------------------------------------------------------

// Is the game in front? That is, is the window the player is using now one of this process's?
bool GameInFront();

// Pure. The virtual-key code for a key name as SCC Mod Manager writes it for a `key` setting.
// That is F1 to F24, a single letter or digit, NumPad0 to NumPad9, the punctuation keys
// ` - = [ ] , . /, the names of the editing and arrow keys (Backspace, Tab, CapsLock, Insert,
// Delete, Home, End, PageUp, PageDown, Up, Down, Left, Right, ScrollLock, Pause), of the number
// pad's other keys (Divide, Multiply, Subtract, Add, Decimal), of the modifiers (LShift, LCtrl,
// LAlt, RAlt, RCtrl, RShift) and Mouse3 to Mouse5. The other spellings the manager shows also
// work: MMB, PgUp, PgDn, Ins, Del, Ctrl, Shift, Alt. Any case.
// 0: unbound ("None", which the manager writes when a key is unbound, or nothing). -1: unknown.
// Note: "0" is the 0 key. The manager writes it when you press 0 but shows it as UNBOUND.
inline int KeyCode(const char* name);

// Pure. Turns "is the key down now?" into "was it just pressed?". Call it every 20 ms or so.
class KeyEdge {
public:
    // vk: the bound key (0 = none). down: it is held now. front: the game's window is in front.
    // True once per press that begins while the game is in front: holding the key doesn't repeat,
    // and a key that went down in another window doesn't count. After the binding changes, the
    // next press counts.
    bool Step(int vk, bool down, bool front) {
        if (vk != vk_) {
            vk_ = vk;
            held_ = down;
            return false;
        }
        bool pressed = vk > 0 && down && !held_ && front;
        held_ = down;
        return pressed;
    }

private:
    int vk_ = 0;
    bool held_ = false;
};

// One key setting of your mod: Pressed() is true once per press while the game is in front.
// Pass 0 while the key should do nothing (switched off, or `solo` during co-op), so a key held
// at that moment doesn't count when it comes back.
class Key {
public:
    bool Pressed(int vk, bool front) {
        bool down = vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        return edge_.Step(vk, down, front);
    }

private:
    KeyEdge edge_;
};

// ---- Co-op ----------------------------------------------------------------------------------

// True while this game is in a co-op session: from joining or hosting a co-op lobby until
// leaving it. A setting marked `solo` in the INI must do nothing while this is true (SCC Mod
// Manager shows it locked then).
//
// How it knows: LIVE SETTINGS & CO-OP SYNC, the mod that co-op through SCC Mod Manager needs,
// writes scripts\.sync\Status.txt while the game runs, and SCC Mod Manager reads the same file to
// lock `solo` settings. The kit reads it every half second (see kit::CoopInStatus), so the answer
// can be up to a second late, and longer while the game is busy loading a level. Without that mod
// there is no file and this returns false. A mod whose `solo` settings must never be active in
// co-op, with or without that mod, has to ask the game itself, which takes knowledge of the
// game's internals this template doesn't have. Any thread may call it.
bool InCoopSession();

// Pure. Reads the text of scripts\.sync\Status.txt: true if it was written by process `pid` (its
// `Pid=` line) and says `Role=host` or `Role=guest`. `Role=solo`, another process (a file left
// over from an earlier run) or no such lines: false.
inline bool CoopInStatus(const char* text, size_t size, DWORD pid);

// ---- Sharing values between threads --------------------------------------------------------

// A value that one thread replaces and others read, such as the settings: ReadSettings may run on
// the game's thread while the worker uses them. Get returns a copy.
template <typename T>
class Shared {
public:
    T Get() {
        AcquireSRWLockShared(&lock_);
        T copy = value_;
        ReleaseSRWLockShared(&lock_);
        return copy;
    }
    void Set(const T& value) {
        AcquireSRWLockExclusive(&lock_);
        value_ = value;
        ReleaseSRWLockExclusive(&lock_);
    }

private:
    SRWLOCK lock_ = SRWLOCK_INIT;
    T value_{};
};

// ---- Patching memory ------------------------------------------------------------------------

// Copies `length` bytes from `data` to `target` in this process, also where that memory is code
// or read-only: it makes the bytes writable for the copy, restores their protection and flushes
// the processor's instruction cache. Returns false if Windows refuses.
//
// This is how mods change the game's code or data. Use it only with addresses you have checked
// for the exact game build that is running: a wrong address crashes the game or corrupts it
// quietly. SCCHello doesn't use it (it doesn't touch the game); tests/hello_test.cpp tries it on
// memory of its own.
inline bool WriteMemory(void* target, const void* data, size_t length) {
    if (target == nullptr || data == nullptr || length == 0) return false;
    DWORD before = 0;  // the protection the bytes had, put back afterwards
    if (!VirtualProtect(target, length, PAGE_EXECUTE_READWRITE, &before)) return false;
    auto* out = static_cast<volatile unsigned char*>(target);
    auto* in = static_cast<const unsigned char*>(data);
    for (size_t n = 0; n < length; ++n) out[n] = in[n];
    DWORD unused = 0;
    VirtualProtect(target, length, before, &unused);
    FlushInstructionCache(GetCurrentProcess(), target, length);
    return true;
}

// =============================================================================================
// The pure functions (inline, so the tests can use them without the rest)
// =============================================================================================

namespace detail {

inline char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
inline bool Blank(char c) { return c == ' ' || c == '\t'; }

// [begin, end) equals `word` (any case).
inline bool Same(const char* begin, const char* end, const char* word) {
    for (; begin < end; ++begin, ++word) {
        if (!*word || Lower(*begin) != Lower(*word)) return false;
    }
    return !*word;
}

// [begin, end) as a number of 1 to `digits` digits, or -1.
inline int Number(const char* begin, const char* end, int digits) {
    if (begin == end || end - begin > digits) return -1;
    int n = 0;
    for (; begin < end; ++begin) {
        if (*begin < '0' || *begin > '9') return -1;
        n = n * 10 + (*begin - '0');
    }
    return n;
}

}  // namespace detail

inline int KeyCode(const char* name) {
    if (!name) return 0;
    const char* begin = name;
    while (detail::Blank(*begin)) ++begin;
    const char* end = begin;
    while (*end) ++end;
    while (end > begin && detail::Blank(end[-1])) --end;
    if (begin == end || detail::Same(begin, end, "none")) return 0;

    const int length = static_cast<int>(end - begin);
    if (length == 1) {
        char c = detail::Lower(*begin);
        if (c >= 'a' && c <= 'z') return 'A' + (c - 'a');
        if (c >= '0' && c <= '9') return c;
        // The punctuation keys, in keyboard order (US layout).
        switch (c) {
            case '`': return VK_OEM_3;
            case '-': return VK_OEM_MINUS;
            case '=': return VK_OEM_PLUS;
            case '[': return VK_OEM_4;
            case ']': return VK_OEM_6;
            case ',': return VK_OEM_COMMA;
            case '.': return VK_OEM_PERIOD;
            case '/': return VK_OEM_2;
            default: return -1;
        }
    }
    if (length <= 3 && detail::Lower(*begin) == 'f') {  // F1 to F24
        int number = detail::Number(begin + 1, end, 2);
        return number >= 1 && number <= 24 ? VK_F1 + (number - 1) : -1;
    }
    if (length == 7 && detail::Same(begin, end - 1, "numpad")) {  // NumPad0 to NumPad9
        int digit = detail::Number(end - 1, end, 1);
        return digit >= 0 ? VK_NUMPAD0 + digit : -1;
    }
    // Every other name, A to Z. (alias) marks the other spellings SCC Mod Manager shows for a
    // key; players may type them into the INI.
    struct KeyWord {
        const char* text;
        unsigned char code;
    };
    static const KeyWord kWords[] = {
        {"add", VK_ADD},           {"alt", VK_MENU} /* alias */,
        {"backspace", VK_BACK},    {"capslock", VK_CAPITAL},
        {"ctrl", VK_CONTROL} /* alias */,
        {"decimal", VK_DECIMAL},   {"del", VK_DELETE} /* alias */,
        {"delete", VK_DELETE},     {"divide", VK_DIVIDE},
        {"down", VK_DOWN},         {"end", VK_END},
        {"home", VK_HOME},         {"ins", VK_INSERT} /* alias */,
        {"insert", VK_INSERT},     {"lalt", VK_LMENU},
        {"lctrl", VK_LCONTROL},    {"left", VK_LEFT},
        {"lshift", VK_LSHIFT},     {"mmb", VK_MBUTTON} /* alias */,
        {"mouse3", VK_MBUTTON},    {"mouse4", VK_XBUTTON1},
        {"mouse5", VK_XBUTTON2},   {"multiply", VK_MULTIPLY},
        {"pagedown", VK_NEXT},     {"pageup", VK_PRIOR},
        {"pause", VK_PAUSE},       {"pgdn", VK_NEXT} /* alias */,
        {"pgup", VK_PRIOR} /* alias */,
        {"ralt", VK_RMENU},        {"rctrl", VK_RCONTROL},
        {"right", VK_RIGHT},       {"rshift", VK_RSHIFT},
        {"scrolllock", VK_SCROLL}, {"shift", VK_SHIFT} /* alias */,
        {"subtract", VK_SUBTRACT}, {"tab", VK_TAB},
        {"up", VK_UP},
    };
    for (const KeyWord& word : kWords) {
        if (detail::Same(begin, end, word.text)) return word.code;
    }
    return -1;
}

inline bool CoopInStatus(const char* text, size_t size, DWORD pid) {
    bool ours = false, coop = false;
    const char* end = text + size;
    for (const char* line = text; line < end;) {
        const char* stop = line;
        while (stop < end && *stop != '\n' && *stop != '\r') ++stop;
        const char* eq = line;
        while (eq < stop && *eq != '=') ++eq;
        if (eq < stop && *line != ';') {
            const char* k0 = line;
            const char* k1 = eq;
            const char* v0 = eq + 1;
            const char* v1 = stop;
            while (k0 < k1 && detail::Blank(*k0)) ++k0;
            while (k1 > k0 && detail::Blank(k1[-1])) --k1;
            while (v0 < v1 && detail::Blank(*v0)) ++v0;
            while (v1 > v0 && detail::Blank(v1[-1])) --v1;
            if (detail::Same(k0, k1, "pid")) {
                unsigned long long n = 0;
                ours = v0 < v1 && v1 - v0 <= 10;
                for (const char* c = v0; ours && c < v1; ++c) {
                    ours = *c >= '0' && *c <= '9';
                    n = n * 10 + static_cast<unsigned>(*c - '0');
                }
                ours = ours && n == pid;
            } else if (detail::Same(k0, k1, "role")) {
                coop = detail::Same(v0, v1, "host") || detail::Same(v0, v1, "guest");
            }
        }
        line = stop;
        while (line < end && (*line == '\n' || *line == '\r')) ++line;
    }
    return ours && coop;
}

}  // namespace kit
