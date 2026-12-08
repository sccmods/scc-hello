![scc-hello](.github/assets/scc-hello-banner.png)

# scc-hello

The example mod for **SCC Mod Manager**, the mod manager for *Splinter Cell: Conviction* on
Windows, and the template to start your own mod from.

It does one small, harmless thing: it adds a greeting to the game's window title, like
`<game title> - Hello from scc-hello`. It uses no hooks and patches no memory. That keeps the code
short, so the rest of a mod is easy to see: a settings file that SCC Mod Manager turns into a
settings page, translations, settings that change while the game runs, a build, tests and
automatic releases.

| File | What it is |
| --- | --- |
| [`src/SCCHello.cpp`](src/SCCHello.cpp) | The mod: a 32-bit DLL named `SCCHello.asi` |
| [`SCCHello.ini`](SCCHello.ini) | Its settings, described with `;@` lines for the manager |
| [`SCCHello.lang`](SCCHello.lang) | The text of those `;@` lines in every language the manager offers |
| [`build.bat`](build.bat) | Builds the mod, the release zip and `mods.json` |
| [`tests/`](tests) | A small program that loads the mod and checks what it does |
| [`tools/manifest.py`](tools/manifest.py) | Writes `mods.json` |
| [`VERSION`](VERSION) | The version; change it on `main` to publish a release |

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
[`SCCHello.ini`](SCCHello.ini) uses most of what is described here.

### The mod: `;@mod`

One line, anywhere in the file:

```ini
;@mod title="HELLO WORLD" tip="Example mod: adds a greeting to the game's window title."
```

| Word | Meaning |
| --- | --- |
| `title="..."` | Name in the mod list, in capitals. Required. |
| `tip="..."` | One short sentence about the mod. Required. |
| `server` | Set this for mods that change gameplay both co-op players must share: enemy behaviour, weapons, physics, rules. Their settings are then part of the check that both players run the same mods. Leave it off for mods that only change how the game looks or sounds. |
| `experimental` | The mod isn't finished yet. The list marks it EXPERIMENTAL. |

### A setting: `;@` above its key

Put a key's `;@` line among the comment lines just above it. A blank line in between breaks the
link.

```ini
; Any text. Leave it empty to show only the game's own title.
;@ label="GREETING" field tip="The text added to the window title."
Greeting=Hello from scc-hello
```

Each setting gets one **control**:

| Control | Shows | In SCCHello |
| --- | --- | --- |
| `switch` | An on/off box for `0` / `1` | `Enabled` |
| `field` | A text box for text or a number | `Greeting`, `Delay` |
| `choice="End=AFTER THE TITLE\|Start=BEFORE THE TITLE"` | A list. Each option is `value written to the INI=LABEL SHOWN` | `Position` |
| `key` | A box that records the key you press | (not used) |

It also gets a **label** and a **tip**: `label="..."` (in capitals) and `tip="..."` (a short sentence).
Both are required, except on hidden keys. The other words are optional:

| Word | Effect | In SCCHello |
| --- | --- | --- |
| `unit="s"` | Text shown after the value | `Delay` |
| `zero="NONE"` | Text shown instead of the value 0 | `Delay` |
| `range="0..60"` | Lowest and highest sensible number for a `field`; the manager shows a slider | `Delay` |
| `adv` | Listed under ADVANCED instead of on the main page | `Position`, `Delay` |
| `hide` | Not listed at all | `Log` |
| `master` | The mod's on/off switch: not a row on the page but the checkbox next to the mod in the list. Must be a `switch`. | `Enabled` |
| `local` | Only matters on this player's PC (picture, sound, logging), so co-op partners may choose differently. Key bindings always count as local. | (whole section) |
| `solo` | Can't work in co-op. The mod must ignore it during a co-op session; the manager shows it locked there. | (not used) |
| `restart` | Read only when the game starts. Changing it does nothing until the next start. | `Delay` |

### Sections: `;@section`

A `;@section` line goes right above a `[Section]` header:

| Word | Effect |
| --- | --- |
| `title="..."` | Heading for the section's settings (`WINDOW TITLE` in SCCHello). |
| `hide` | The whole section is hidden, and its keys need no `;@` lines. Useful for data tables. |
| `local`, `solo` | As above, for every key in the section. |

### Presets: `;@preset`

`;@preset` lines can go anywhere, but the last one must be followed by a blank line. `name="..."`
and `tip="..."` open a preset, and `Key=value` pairs fill it in. A long preset can carry on over
several lines:

```ini
;@preset name="CLASSIC" tip="The greeting after the game's name."
;@preset Greeting="Hello from scc-hello" Position=End
;@preset name="UP FRONT" tip="A short greeting before the game's name." Greeting=Hi Position=Start
```

- Put values with spaces in quotes.
- When the same key name exists in two sections, write `Section.Key=value`.

The manager checks that:

- there are at least two presets;
- all of them list the same keys;
- every value is one its key accepts;
- the INI as shipped equals one of the presets, which the manager treats as the default.

### Translations: `<stem>.lang`

Every name, label, tip and choice label from the `;@` lines needs a translation in `<stem>.lang`,
next to the INI. The same goes for `zero` texts and any `unit` with a space in it. Save it as
UTF-8. `#` starts a comment line. Each group opens with the English, written exactly as in the
INI, followed by one line per language:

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
player sees the English.

### Changes while the game runs: `ConvictionReload`

Players can change settings while the game runs. SCC Mod Manager then saves the INI and has the
game call this function in your mod, if your mod exports it:

```cpp
extern "C" __declspec(dllexport) int __cdecl ConvictionReload();
```

- Read the INI again, put every key that isn't marked `restart` into effect, and return 1.
- The manager looks the function up by name, so keep `extern "C"`.
- It may run on the game's own thread, so return quickly and never wait there. SCCHello only reads
  the INI and wakes its own thread, which then changes the window title.
- A mod without this export has all its keys treated as `restart`.

Logs go in `src\system\scripts\.log\<stem>.log`, so players can attach them to bug reports.

## Make your own mod

1. Press **Use this template** on GitHub (or copy the files). Name the repository
   `scc-<yourmod>`: only `scc-` repositories are offered as mods.
2. Choose a stem, for example `MyMod`. Rename `SCCHello.ini` and `SCCHello.lang` to
   `MyMod.ini` and `MyMod.lang`. Set `STEM` in `build.bat`, `src/SCCHello.cpp` and
   `tests/run.bat` to it, and `REPO` in `build.bat` to your repository.
3. Write your settings with their `;@` lines, translate them in the `.lang`, and write your code
   in `src/`. Replace the test in `tests/` with one for your mod (or keep it as a smoke test).
4. Update this README, the copyright line in `LICENSE`, and the log file name in
   `.github/ISSUE_TEMPLATE/bug_report.yml`.
5. Set `VERSION` (for example `0.1.0`) and push to `main`. The Release workflow publishes it.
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
into the game's `src\system\scripts\` folder. The release files go in `out\release\`.
`tests\run.bat` opens a small window off-screen, loads the mod into it, and checks the title
through a few INI changes and reloads.

## License

[MIT](LICENSE)
