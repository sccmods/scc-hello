![scc-hello](.github/assets/scc-hello-banner.png)

# scc-hello

The example mod for **SCC Mod Manager**, the mod manager for *Splinter Cell: Conviction* on
Windows, and the template to start your own mod from.

It does one small, harmless thing: it adds a greeting to the game's window title, like
`<game title> - Hello from scc-hello`. The greeting can come from a list, change by itself every
few seconds, or change when you press a key. It uses no hooks and patches no memory, so the code
stays short and the rest of a mod is easy to see:

- a settings file that SCC Mod Manager turns into a settings page, using every option it offers;
- translations of that page;
- settings that change while the game runs;
- keys that only work while the game is in front, and settings that are off during co-op;
- a log, a build, tests and automatic releases.

| File | What it is |
| --- | --- |
| [`src/modkit.h`](src/modkit.h), [`src/modkit.cpp`](src/modkit.cpp) | The reusable part, the same for every mod: loading, the INI, the log, keys, co-op, live reloads |
| [`src/SCCHello.cpp`](src/SCCHello.cpp) | The mod itself; replace it with yours. Built into a 32-bit DLL named `SCCHello.asi` |
| [`SCCHello.ini`](SCCHello.ini) | Its settings, described with `;@` lines for the manager |
| [`SCCHello.lang`](SCCHello.lang) | The text of those `;@` lines in every language the manager offers |
| [`build.bat`](build.bat) | Builds the mod, the release zip and `mods.json` |
| [`tests/`](tests) | A small program that loads the mod and checks what it does |
| [`tools/`](tools) | `stem.bat` finds the mod's name, `manifest.py` writes `mods.json`, `vsenv.bat` finds Visual Studio |
| [`VERSION`](VERSION) | The version; change it on `main` to publish a release |
| [`docs/releases/`](docs/releases) | Release notes, one file per version |

## How SCC Mod Manager finds mods

Mods are 32-bit DLLs named `.asi` that the game loads from its `src\system\scripts\` folder.
SCC Mod Manager (1.1 or newer) installs them from GitHub:

- It looks at **sources**: GitHub users and organizations. The mods of
  [sccmods](https://github.com/sccmods) are listed already. To add anyone else, copy their GitHub
  name or a link to their page, then press **+ → SOURCES → PASTE SOURCE** in SCC Mod Manager.
- Every repository of a source whose name starts with `scc-` is a mod repository. The manager
  uses its newest release that has a `mods.json`.
- **Only add sources you trust.** A mod is native code that runs inside the game with the same
  rights as the game itself.

## What a release looks like

The manager expects a GitHub release tagged `vMAJOR.MINOR.PATCH` (for example `v1.2.0`) with
these files attached:

- `mods.json`: the list of mods in the release (one repository may hold up to 20).
- `<stem>.zip` for each mod in that list. Everything at the root of the zip goes into the game's
  `src\system\scripts\` folder. For this mod: `SCCHello.asi`, `SCCHello.ini`, `SCCHello.lang`.

Pre-releases tagged `vX.Y.Z-rc.N` are for testing: while a normal release exists, the manager
installs and updates to the newest normal release, and players can still pick a pre-release by
hand from the mod's version list.

The **stem** is the mod's file name without `.asi`. It may use letters, digits, `.`, `-` and `_`
(up to 64 characters, not starting with `.` or `-` or ending with `.`, and not a Windows device
name such as `CON` or `COM1`). It must not be a stem another mod already uses: the manager skips a
mod whose stem is taken.

`mods.json` (written by `build.bat`, you don't edit it):

```json
[
  {
    "stem": "SCCHello",
    "title": "HELLO WORLD",
    "tip": "Example mod: adds a greeting to the game's window title.",
    "server": false,
    "experimental": false,
    "hash": "<BLAKE3 hash of SCCHello.asi>",
    "repo": "sccmods/scc-hello",
    "tr": { "fr": ["BONJOUR LE MONDE", "Mod d'exemple : ..."], "...": ["..."] }
  }
]
```

`title`, `tip`, `server` and `experimental` come from the INI's `;@mod` line. `tr` holds the title
and tip in other languages, from the `.lang` file. The manager uses `hash` to tell whether the
installed copy is the released build.

## Versions and releases

Versions follow [Semantic Versioning](https://semver.org):

- **patch** (`1.0.0` -> `1.0.1`): fixes only.
- **minor** (`1.0.1` -> `1.1.0`): new settings or features; existing INIs keep working.
- **major** (`1.1.0` -> `2.0.0`): breaking changes, such as renamed or removed INI keys or
  different behaviour for the same settings.

Releases are automatic. Change `VERSION` on `main` and the
[Release workflow](.github/workflows/release.yml) builds and tests the mod, then publishes
`v<VERSION>` with the zip and `mods.json`. If that release exists already, it does nothing.

- Release notes come from `docs/releases/v<VERSION>.md` if it exists. Otherwise GitHub writes
  them from the commits.
- A version with a `-`, like `1.1.0-rc.1`, is published as a pre-release.
- The [Build workflow](.github/workflows/build.yml) builds and tests every push and pull request.
  The release files are attached to each run as the `release` artifact.

## The settings file and its `;@` lines

SCC Mod Manager builds each mod's settings page from comment lines that begin with `;@` in the
mod's INI. Only the manager reads them; to the game and to the mod they are ordinary comments.
[`SCCHello.ini`](SCCHello.ini) uses every word described here, so you can see each one in place.

### How the words are written

- A bare word is a flag: `adv`, `switch`, `master`.
- `name=value` gives a value without spaces: `unit=s`.
- `name="value"` gives any value. Inside the quotes, write `\"` for a quote and `\\` for a
  backslash; no other character may follow a backslash. SCCHello's `CHANGE EVERY` tip uses
  `\"`: `tip="Moves on to the next greeting, as \"NEXT GREETING\" does."`
- Each word may appear only once per key, section or preset, and words the manager doesn't know
  are mistakes.
- The words of one key may be spread over several `;@` lines. `SHOW` and `CHANGE EVERY` in
  SCCHello put their tip on a second line.

### The mod: `;@mod`

One line, anywhere in the file:

```ini
;@mod title="HELLO WORLD" tip="Example mod: adds a greeting to the game's window title."
```

| Word | Meaning | In SCCHello |
| --- | --- | --- |
| `title="..."` | Name in the mod list, in capitals. Required. | `HELLO WORLD` |
| `tip="..."` | One short sentence about the mod. Required. | yes |
| `server` | The mod changes something both co-op players must share: enemy behaviour, weapons, physics, rules. Every setting not marked `local` is then part of the check that both players run the same mods, and in co-op they follow the host's choices. Leave it off for mods that only change how the game looks or sounds, or anything else that is only on one PC. | not set (a window title is only on one PC); explained in a comment at the top of the INI |
| `experimental` | The mod isn't finished yet. The list marks it EXPERIMENTAL. | not set; explained in the same comment |

### A setting: `;@` above its key

Put a key's `;@` lines among the comment lines just above it. Other comment lines may sit
between them and the key; a blank line breaks the link.

```ini
; Any text. Leave it empty to show only the game's own title.
;@ label="GREETING" field tip="The text added to the window title."
Greeting=Hello from scc-hello
```

Each setting gets exactly one **control**:

| Control | Shows | In SCCHello |
| --- | --- | --- |
| `switch` | An on/off box. The value must be `0` or `1`. | `[Hello] Enabled`, `[List] Sound`, `[Keys] Enabled` |
| `field` | A text box, for text or a number | `[Hello] Greeting` (text), `[Hello] Delay` and `[List] Every` (numbers) |
| `key` | A box that records the key you press | `[Keys] Next`, `[Keys] Toggle` |
| `choice="End=AFTER THE TITLE\|Start=BEFORE THE TITLE"` | A list. Each option is `value written to the INI=LABEL SHOWN`, separated by `\|`. The value in the INI must be one of them (any case). | `[Hello] Position`, `[List] Greeting` |

It also gets a **label** and a **tip**, both required unless the key is hidden:

| Word | Effect | In SCCHello |
| --- | --- | --- |
| `label="..."` | The setting's name on the page, in capitals | every key but `Log` |
| `tip="..."` | A short sentence shown when the pointer rests on it | every key but `Log` |

The other words are optional:

| Word | Effect | In SCCHello |
| --- | --- | --- |
| `unit="s"` | Text shown after the value | `Delay`, `Every` |
| `zero="NONE"` | Text shown instead of the value `0` | `Delay` (`NONE`), `Every` (`NEVER`) |
| `range="0..60"` | Lowest and highest sensible number. Only with `field`. The manager shows a slider, and the value as shipped must be inside. | `Delay` (`0..60`), `Every` (`0..3600`) |
| `adv` | Listed under ADVANCED instead of on the main page | `Position`, `Delay` |
| `hide` | Not listed at all. It then needs no control, label or tip. | `[Hello] Log` |
| `master` | The mod's on/off switch: not a row on the page but the checkbox next to the mod in the list. Turning it off also renames the `.asi` so the game doesn't load it. Must be a `switch`. | `[Hello] Enabled` |
| `local` | Only matters on this player's PC (picture, sound, logging), so co-op partners may choose differently. It only makes a difference for `server` mods; key bindings always count as local. | `[List] Sound` (and the whole `[Hello]` section) |
| `solo` | Can't work in co-op. The mod must ignore it while a co-op session runs; the manager locks it there. See [Co-op and `solo`](#co-op-and-solo). | `[List] Every` (and the whole `[Keys]` section) |
| `restart` | Only read when the game starts; a change waits for the next start. | `[Hello] Delay` |

Use at most one of `adv`, `hide` and `master` on a key.

### Sections: `;@section`

A `;@section` line goes right above a `[Section]` header:

| Word | Effect | In SCCHello |
| --- | --- | --- |
| `title="..."` | Heading for the section's settings | `WINDOW TITLE`, `GREETING LIST`, `KEYS` |
| `hide` | The whole section is hidden, and its keys need no `;@` lines. Useful for data tables. | `[Greetings]`: the list of greetings, one `Name=text` per line |
| `local` | As above, for every key in the section | `[Hello]` |
| `solo` | As above, for every key in the section | `[Keys]` |

### Presets: `;@preset`

`;@preset` lines can go anywhere, but the last one must be followed by a blank line.
`name="..."` and `tip="..."` (both required) open a preset, and `Key=value` pairs fill it in. One
preset may take several lines. From SCCHello:

```ini
;@preset name="CLASSIC" tip="The greeting after the game's name."
;@preset Hello.Greeting="Hello from scc-hello" Position=End List.Greeting=Own
;@preset name="UP FRONT" tip="A short greeting before the game's name."
;@preset Hello.Greeting=Hi Position=Start List.Greeting=Own
;@preset name="WELCOME" tip="A greeting from the list." Hello.Greeting="Hello from scc-hello" Position=End List.Greeting=Welcome
```

- `CLASSIC` and `UP FRONT` take two lines each; `WELCOME` fits on one.
- Put values with spaces in quotes: `"Hello from scc-hello"`.
- When the same key name exists in two sections, write `Section.Key=value`. SCCHello has
  `Greeting` in `[Hello]` and in `[List]`, so its presets say `Hello.Greeting` and
  `List.Greeting`. `Position` exists once, so it needs no section.

The manager checks that:

- there are at least two presets;
- all of them set the same keys;
- every value is one its key accepts;
- the INI as shipped equals one of the presets, which the manager treats as the default
  (`CLASSIC` for SCCHello).

During co-op, a preset that sets a `solo` setting is locked like that setting, so SCCHello's
presets leave `Every` and the `[Keys]` section out.

### Values

- SCC Mod Manager reads and writes the INI as Latin-1, and a text box takes up to 255 printable
  Latin-1 characters. Read text values with code page 1252, as `kit::ReadText` does: it is the
  same for everything the manager writes, and also right for a `€` typed in Notepad.
- Put comments on lines of their own. The manager treats `//` at the start of a value, or after a
  space, as the start of a note (`Key=1 // note` is `1` to it), but Windows reads the whole
  `1 // note`. The manager never saves a value like that.
- Some values are shown as words instead: an empty value, `-1` and `keep` as DEFAULT, `auto` as
  AUTO, `unlimited` as UNLIMITED, and `None` on a `key` as UNBOUND. In SCCHello an empty
  `GREETING` is shown as DEFAULT, and `SHOW / HIDE` starts out UNBOUND.
- A `key` setting holds a key name as the manager writes it, or `None`:
  - `F1` to `F24`, a single letter or digit, and `NumPad0` to `NumPad9`;
  - the punctuation keys `` ` `` `-` `=` `[` `]` `,` `.` `/`;
  - `Backspace`, `Tab`, `CapsLock`, `Insert`, `Delete`, `Home`, `End`, `PageUp`, `PageDown`,
    `Up`, `Down`, `Left`, `Right`, `ScrollLock`, `Pause`;
  - the number pad's `Divide`, `Multiply`, `Subtract`, `Add`, `Decimal`;
  - `LShift`, `LCtrl`, `LAlt`, `RAlt`, `RCtrl`, `RShift`, and `Mouse3` to `Mouse5`.

  `kit::ReadKey` understands all of them, plus the other spellings the manager shows (`MMB`,
  `PgUp`, `PgDn`, `Ins`, `Del`, `Ctrl`, `Shift`, `Alt`). The manager writes `0` for the 0 key
  but shows a stored `0` as UNBOUND; the kit reads it as the 0 key.

### Translations: `<stem>.lang`

Everything from the `;@` lines that the player sees needs a translation in `<stem>.lang`, next to
the INI:

- the mod's title and tip;
- each preset's name and tip;
- each section title (not of hidden sections);
- each setting's label, tip, choice labels and `zero` text (not of hidden keys);
- a `unit` with a space in it (a short one like `s` or `%` stays as it is).

Save it as UTF-8. `#` starts a comment line. Each group opens with the English, written exactly
as in the INI, followed by one line per language:

```text
en=GREETING
fr=SALUTATION
it=SALUTO
de=GRUSS
es=SALUDO
nb=HILSEN
nl=BEGROETING
sv=HÄLSNING
da=HILSEN
ru=ПРИВЕТСТВИЕ
uk=ПРИВІТАННЯ
zh=问候语
```

The language codes are `fr it de es nb nl sv da ru uk zh`. Where a translation is missing, the
player sees the English. The names in the `[Greetings]` table are the mod's data, not page text,
so they aren't translated.

## Changes while the game runs: `ConvictionReload`

Players can change settings while the game runs. With the **LIVE SETTINGS & CO-OP SYNC** mod
installed, SCC Mod Manager saves the INI and that mod calls this function in your mod:

```cpp
extern "C" __declspec(dllexport) int __cdecl ConvictionReload();
```

- It runs on the game's own thread, so return quickly and never wait there.
- Read the INI again, put every key that isn't marked `restart` into effect, and return 1.
  Returning 0 tells the manager the change needs a restart.
- Without that mod, a change waits until the game starts again.
- A mod without this export has all its keys treated as `restart`.
- Read the INI with the `GetPrivateProfile*A` functions and its full path, as the kit does.

The kit in `modkit.cpp` exports it for you: it calls your `mod::ReadSettings(false)`, wakes the
worker thread and returns 1. In SCCHello every setting but `Delay` takes effect within a fraction
of a second; a changed `Delay` is logged and waits for the next start.

## Co-op and `solo`

A `solo` setting must do nothing while the player is playing co-op. The manager locks it on its
page then, but switching it off is the mod's job. The kit's `kit::InCoopSession()` tells it
when:

- **LIVE SETTINGS & CO-OP SYNC**, the mod that co-op through SCC Mod Manager needs, keeps a
  status file in `src\system\scripts\.sync\` while the game runs. The manager reads the same file
  to lock `solo` settings, so the mod and the page agree.
- The kit reads it every half second and answers true when it was written by this game process
  and names it the co-op host or guest. The answer can be up to a second late, and later while
  the game loads a level.
- Without that mod there is no file, and the answer is always false. A mod whose `solo` settings
  must stay off in every kind of co-op, with or without that mod, has to ask the game itself,
  which takes knowledge of the game's internals that this template doesn't include.

In SCCHello, during co-op, `CHANGE EVERY` stops and the greeting goes back to the one `SHOW`
picks, and the keys of the `KEYS` section do nothing. The log says when a session begins and
ends.

## Logs

`kit::Log` writes `src\system\scripts\.log\<stem>.log` in UTF-8, started fresh each time the game
starts, so players can attach it to bug reports. It stays off until the mod calls
`kit::SetLogging(true)`; SCCHello does that from its hidden `Log` key, then writes its version,
the settings it read and everything it changes.

## The template: what to keep, what to replace

**Keep** these as they are:

| File | What it does for your mod |
| --- | --- |
| `src/modkit.h`, `src/modkit.cpp` | Works out the stem and the scripts folder from the `.asi`'s own name, starts one worker thread, exports `ConvictionReload`, and gives your mod `kit::Read*` (numbers, switches, choices, text, keys, hidden tables), `kit::Log`, `kit::Key` (presses while the game is in front), `kit::InCoopSession`, `kit::Shared<T>` (settings shared between threads) and `kit::WriteMemory` |
| `build.bat` | Change only `REPO`, the `owner/name` of your repository |
| `tools/`, `.github/workflows/` | Finding the stem, Visual Studio and `mods.json`; building and releasing on GitHub |
| `tests/run.bat`, part 1 of `tests/hello_test.cpp` | Build the test and check the kit's own functions |

**Replace** these with your own:

| File | What goes in it |
| --- | --- |
| `src/SCCHello.cpp` | Your mod. Fill in two functions: `mod::ReadSettings(atStart)` reads the INI and stores the settings; `mod::Update(reloaded)` does the work on the worker thread and returns how many milliseconds may pass before the next call. Any number of `.cpp` files in `src/` is built. |
| `SCCHello.ini`, `SCCHello.lang` | Your settings and their translations |
| Parts 2 and 3 of `tests/hello_test.cpp` | Checks of what your mod does (SCCHello's check the window title) |
| `README.md`, `docs/releases/`, `VERSION`, `.github/assets/` | Your mod's description, notes, version and banner |

`kit::WriteMemory` is there for mods that change the game's code or data: it makes the bytes
writable, copies yours, restores their protection and flushes the instruction cache. SCCHello
doesn't use it. Only use it with addresses you have checked for the exact game build that is
running: a wrong address crashes the game, or quietly corrupts it.

## Make your own mod

1. Press **Use this template** on GitHub (or copy the files). Name the repository
   `scc-<yourmod>`: only `scc-` repositories are offered as mods.
2. Choose a stem, for example `MyMod`, and rename `SCCHello.ini` and `SCCHello.lang` to
   `MyMod.ini` and `MyMod.lang`. That is all the renaming the code needs: `build.bat` and
   `tests\run.bat` take the stem from the INI that has the `;@mod` line, and the mod takes it from
   its own file name. Rename `src/SCCHello.cpp` too if you like.
3. Set `REPO` in `build.bat` to your repository. (On GitHub the workflows use the repository
   they run in anyway.)
4. Write your settings with their `;@` lines, translate them in the `.lang`, and write your mod in
   `src/`. Replace parts 2 and 3 of `tests/hello_test.cpp` with checks of your mod.
5. Update this README, the copyright line in `LICENSE`, the log file name in
   `.github/ISSUE_TEMPLATE/bug_report.yml`, and the release notes in `docs/releases/`.
6. Set `VERSION` (for example `0.1.0`) and push to `main`. The Release workflow publishes it.
   Players who added your account as a source will see your mod in SCC Mod Manager.

## Building

You need:

- Visual Studio 2022 (any edition, or the free Build Tools) with **Desktop development with C++**,
  which includes the x86/x64 C++ tools.
- Python 3. For the hash in `mods.json`, also run `python -m pip install blake3`. Without it,
  `build.bat` leaves the hash out with a warning.

Then, from the repository folder:

```bat
build.bat
tests\run.bat
```

`build.bat` writes `out\SCCHello.asi`, `.ini` and `.lang`. To try the mod, copy those three files
into the game's `src\system\scripts\` folder. The release files go in `out\release\`. The mod
only needs `KERNEL32.dll` and `USER32.dll`; `build.bat` fails if it needs anything else, or if it
doesn't export `ConvictionReload`.

`tests\run.bat` builds a small test program and runs it twice. It first checks the kit's
functions on their own (every key name, key presses, the co-op status, `WriteMemory`). Then it
opens a small window off-screen, loads the mod into it like the game would, and checks the title
through INI changes, reloads, the greeting list, co-op and a start with `Delay=2`.

## License

[MIT](LICENSE)
