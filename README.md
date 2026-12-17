# Totally Elden Chaos

**[English](#english)** · **[Deutsch](#deutsch)**

![Fish Eye and Wavy Time running (top right) while chat votes on the next effect](docs/images/fish-eye.jpg)

| ![Slow Motion and Infinite Items running at the same time](docs/images/slow-motion.jpg) | ![Vote panel with three effects](docs/images/vote.jpg) |
|---|---|
| Slow Motion in mid-jump, together with Infinite Items · *Zeitlupe mitten im Sprung, dazu Unendliche Gegenstände* | Chat votes on the next effect · *Der Chat stimmt über den nächsten Effekt ab* |

---

## English

A chaos mod in the style of the GTA V chaos mod for **Elden Ring** (DLL for ModEngine 2).
Every 30 seconds something random happens, or something Twitch chat voted for: your runes are gone, you play in first
person, you land in front of a boss, or every enemy is suddenly immortal. A timer bar runs along the top, the active
effects with their remaining time are on the right, the vote panel on the left, all in the look of Elden Ring's menus:
gold on black, Roman capitals and fading lines.
In-game texts, chat messages and the config tool are available in **English and German**.

### Requirements (game)

| | |
|---|---|
| Elden Ring | Steam version, `eldenring.exe` **2.7.2.0** (see [After a game patch](#after-a-game-patch)) |
| ModEngine 2 | [2.1.0](https://github.com/soulsmods/ModEngine2/releases) |
| Shadow of the Erdtree | not needed |

> [!WARNING]
> Play **offline and without Easy Anti-Cheat** only, as with every ModEngine mod. `launchmod_eldenring.bat` starts the
> game that way. Going online with a modified game can get your account banned.

### Installation

1. Download `TotallyEldenChaos-<version>.zip` from the [releases](https://github.com/sempt3x/TotallyEldenChaos/releases).
2. Put the `TotallyEldenChaos` folder from the zip into the ModEngine folder, next to `config_eldenring.toml`
   (not into its `mod` folder).
3. Open `config_eldenring.toml` and change the line `external_dlls` to:
   ```toml
   external_dlls = [ "TotallyEldenChaos\\TotallyEldenChaos.dll" ]
   ```
4. Start the game with `launchmod_eldenring.bat`.

Once your character is loaded, the timer bar runs along the top of the screen. If nothing happens, check the path in step 3 first. If
there is a `TotallyEldenChaos.log` in the mod folder, the DLL was loaded and the log says what is wrong.

**Updating:** close the game and the config tool, then copy the new files over the old ones, **except
`TotallyEldenChaos.ini`**, which holds your settings. The Twitch login is stored elsewhere and is kept.

### Controls

| Key | Function |
|---|---|
| **End** | Pause / resume chaos. Pausing ends the running effects |
| **Page Down** | Trigger the next effect right away (ends a running vote) |
| **Page Up** | Test mode: trigger all effects one after another |
| **Ctrl+End** | Reset: end all effects, clear the cooldowns and warp to the first Site of Grace (the warp can be turned off) |
| **Insert** | Twitch: sign in again / switch account (only with chat messages) |
| **Ctrl+F8** | Toggle: spirit ashes can be summoned anywhere |
| **Ctrl+F9** | Toggle: block the Mimic Tear (greyed out, as a challenge) |
| **Ctrl+F10** | Switch the chaos UI between the game and [OBS only](#streamer-mode-in-obs) for this session |

All keys can be changed in the config tool or in the INI under `[Hotkeys]`, e.g. `sToggle = F7`.

### Settings (config tool)

**`TotallyEldenChaos-Konfig.exe`** is in the mod folder. Changes take effect the next time the game starts.

| Page | Contents |
|---|---|
| General | Language, time between effects, effect durations, chaos active right away, save backup |
| Effects | Turn every effect on or off, its weight, duration and cooldown |
| Toggles | Permanent changes: spirit ashes anywhere, give the Spirit Calling Bell, block the Mimic Tear |
| Keys | Click a key and press the new one |
| Twitch | Channel, voting mode, chat messages, **"Sign in with Twitch"**, own Client ID |
| Display | Streamer mode, size, timer bar, effect list, banner, vote panel, font, colour |

| ![Config tool: General page](docs/images/config-general.png) | ![Config tool: Effects page](docs/images/config-effects.png) |
|---|---|
| *General:* language, timing, save backup | *Effects:* turn on/off and weight every effect |
| ![Config tool: Twitch page](docs/images/config-twitch.png) | ![Config tool: Display page](docs/images/config-display.png) |
| *Twitch:* channel, voting mode, chat messages | *Display:* size, bars, font and colour |

**Save** (or Ctrl+S) writes to `TotallyEldenChaos.ini`. Comments and order are kept. The tool is a single .exe with the
.NET runtime included, so nothing has to be installed. You can also edit the INI directly.

**Language:** by default the mod follows Windows (German Windows = German, anything else = English). To choose yourself:
*General → Language* in the tool, or `sLanguage = en` / `de` in the INI.

### Twitch voting

1. Enter your channel name in the config tool on the page *Twitch* (or in the INI: `sChannel = yourchannel`).
2. Start the game. The vote panel with three effects appears on the left.
3. Chat types `1`, `2` or `3`. Every viewer has one vote per round and can change it with a new message.
4. When the timer at the top runs out, the winner starts and a new vote begins.

> [!IMPORTANT]
> **Streaming with OBS Studio?** For a surprise vote, use [streamer mode](#streamer-mode-in-obs).
> To show the in-game overlay to both you and your viewers, follow these steps.
> In OBS, open the properties of your [**Game Capture**](https://obsproject.com/kb/game-capture-source) source,
> choose **Capture specific window** and select `eldenring.exe`. Enable **Capture third-party overlays (such as Steam)**.
> This option is off by default and unavailable in **Window Capture**. Check the OBS preview before going live.
> If the overlay is still missing, restart Elden Ring and check again.

For voting, the mod only reads the public chat, anonymously and encrypted. That needs no login. Without a channel, the
mod picks the effects itself.

| Setting in `[Twitch]` | Effect |
|---|---|
| `bProportionalVoting = true` | Chance matches the share of votes instead of "most votes win" |
| `bRandomEffectOption = true` | Extra option "Random effect" |
| `bAlternateVoteNumbers = true` | Every other round uses the next numbers (4, 5, 6), so late votes don't count for the wrong option |

**Chat messages (optional):** if the mod should also write the options and the winner into chat, it needs a login. Turn
on chat messages in the config tool, click **"Sign in with Twitch"** and confirm in the browser with the account that
should write. You never type a password or token into the mod. The login is stored encrypted for your Windows user in
`%LOCALAPPDATA%\TotallyEldenChaos\TwitchLogin.dat`. If it has expired, the mod opens the browser again at the next start.
To use your own Twitch application, enter its Client ID at `sClientId`.

### Streamer mode in OBS

Keep the vote, timer, effects and optional banner off your game screen while everyone watching the stream sees them.
Elden Ring's own interface stays visible. Voting also works while you switch modes.

1. In OBS, add a [Browser source](https://obsproject.com/kb/browser-source) **above** your game capture.
   Check **Local file** and choose `TotallyEldenChaos/OBS.html` in the installed mod folder.
2. Set the browser width and height to the game resolution (e.g. 1920 × 1080) and line it up with the game in the scene.
3. In the config tool, enable **Display → Streamer mode**, save and start the game. Load a character and check the OBS preview.
   During play, press **Ctrl+F10** to switch modes without restarting or interrupting the vote.

The browser source goes transparent when the mode is off, on loading screens and shortly after you exit.
You can leave it in your scene. Only the regular in-game overlay needs **Capture third-party overlays**.
The source uses the bundled fonts and reads `OBS-state.json` from the same folder. The mod needs write access there.
The INI defaults are `bStreamerMode = false` under `[UI]` and `sStreamerMode = Ctrl+F10` under `[Hotkeys]`.
If you also read chat, turn off the optional chat messages to avoid seeing the choices and winner there.

### Effects (71)

**Instant:** Instant Death · Down to 1 HP · Full Heal · Half Health · HP Roulette · Life Swap · Russian Roulette ·
Up, Up and Away · Random Teleport · Boss Teleport · Random Reward · Wheel of Fortune · Runes Halved · Rune Gift ·
Runes Gone · Double Runes · Rune Lottery · Level Up\* · Maxed Stat\*\* · Withered Stat\*\* · Back to Level 1\*\* ·
Random Blessing / Curse · Nothing · Sudden Midnight · Sudden Noon · Time Warp

**Timed:** Middle of Nowhere ·
God Mode · Pacifist · No FP · One Hit and You're Dead · Regeneration · Second Chance · FP Drain ·
Infinite FP · Double Pain · Shield Wall · Lucky Shield · Cursed Healing · Keep Moving! · Don't Move! · Frozen ·
Controller Unplugged · Rewind · Lag King · Teleport Fever · Rooted · No Stamina · Infinite Stamina · Heavy Legs ·
Empty Flasks · Infinite Items · No Mimic · First Person · Fish Eye · Bird's Eye View · Runes in Escrow · Rune Tax ·
Rune Leak · Rune Spring · One Punch Man · Immortal Enemies · Ceasefire · Time Stop · Ghost Mode · Speedrunner ·
Random Animation · Slow Motion · Turbo · Wavy Time · Battle Fever

\* changes your character permanently · \*\* changes your character permanently and is **off** by default

*Random Teleport* goes to a random Site of Grace. *Middle of Nowhere* drops you from the sky anywhere in the open world,
which can be a lake, a cliff or deep water. The fall itself does not hurt, but the place can.

Long effects run for 90 s and short ones for 30 s by default, so several are often active at once. Effects that would
get in each other's way (e.g. *Slow Motion* and *Turbo*) never run together.

### Your save

- At every start the mod copies your save to `%APPDATA%\EldenRing\<ID>\TotallyEldenChaos-Backups` and keeps the 10 newest
  copies by default. Change the limit with `iBackupsToKeep` or turn backups off under *General* (`bBackupSave = false`).
- The mod backs up `ER0000.sl2` and `ER0000.co2`. An empty file cancels the backup. Cleanup only considers snapshots
  whose save files are also present in the new copy. To keep a snapshot permanently, rename its folder to something like
  `Before DLC`. Cleanup considers only folders named `YYYY-MM-DD_HH-MM-SS` containing only save files.
- *Runes in Escrow* pays back the original save slot. If you switch characters, return to that slot before closing
  the game. Pending refunds are held in memory for the current session only. The effect requires the
  `PlayerSaveSlot` entry in the supplied `offsets.json`.
- **Restoring:** close the game and copy the files from the backup folder you want back to `%APPDATA%\EldenRing\<ID>`.
  Steam Cloud may offer the newer save afterwards; keep the local one.
- Lost runes, level changes and received items are saved by the game like everything else. Use a separate character if
  you don't want to risk your main one.

### After a game patch

The memory addresses are not built into the DLL but stored in `offsets.json` (byte patterns and pointer chains). Many
patterns survive a patch. If one is no longer found, the mod turns off only the effects that need it and lists them in
`TotallyEldenChaos.log`. Corrected values can be entered in `offsets.json` without rebuilding the mod.

`teleports.json` contains the targets of *Boss Teleport*. With `"includeDlc": true`, places from Shadow of the Erdtree
are used too (only if you own the DLC).

### Problems

**Spirit ashes are greyed out:** *Spirit ashes anywhere* is off by default. Turn it on with **Ctrl+F8** or in the config
tool. It only removes the distance to the Rebirth Monument. You still need the **Spirit Calling Bell** and enough FP or HP:
the Mimic Tear costs **660 HP**, not FP. If the bell or the HP for the Mimic Tear are missing, the mod tells you when you
turn it on. *Give the Spirit Calling Bell* on the page *Toggles* (`bGiveSpiritBell = true`) gives you the bell right from
the start; it stays in your save.

`TotallyEldenChaos.log` in the mod folder lists the game version, the patterns found, the Twitch connection and every
effect. If the game crashes, the mod writes a crash report at the end of it. The log is overwritten at the next start, so
save it first and attach it when you open an [issue](https://github.com/sempt3x/TotallyEldenChaos/issues).

### Building

You need Visual Studio 2026 with the C++ workload (including vcpkg) and the .NET 10 SDK.

```powershell
.\build.ps1                                     # build\mod\TotallyEldenChaos and dist\TotallyEldenChaos-<version>.zip
.\build.ps1 -DeployDir "C:\Path\to\ModEngine2" # also copies the mod into the ModEngine folder
.\build.ps1 -Fresh                              # configure CMake from scratch
```

### Tests

After configuring the release build, run these commands in a Developer PowerShell with CMake on PATH.
The tests use temporary files and run without the game or a Twitch login.

```powershell
cmake --build build --config Release --target ChaosTests
.\build\Release\ChaosTests.exe
dotnet run --project tests/ConfigTool/IniTests.csproj -c Release
```

### Project structure

```
src/
  main.cpp              Entry point of the DLL, startup
  Controller.*          Timer, weighted random pick, vote rounds, hotkeys, pause
  HUD.* / Overlay.*     In-game display (Dear ImGui) and the DirectX 12 hook
  StreamOverlay.*       Live display data for the local OBS browser source
  Config.* / Hotkey.*   INI and key names
  CrashLog.*            Crash report in the log
  Game/                 Memory access, pattern search, game functions, teleports, save backup
  Effects/              The effects, grouped by topic
  Twitch/               Chat, voting and login
data/TotallyEldenChaos/ INI, offsets.json, teleports.json, OBS.html, fonts
tools/ConfigTool/       Config tool (C#, WPF, .NET 10)
docs/images/            Images for this README
```

### Credits

- **Development:** [sempt3x](https://github.com/sempt3x) together with Claude (Anthropic).
- **Idea:** inspired by [Chaos Mod V](https://github.com/gta-chaos-mod/ChaosModV) for GTA V. Sister project:
  [Totally Skyrim Chaos](https://github.com/sempt3x/TotallySkyrimChaos).
- **Game data:** patterns, pointers and params are based on the community's Cheat Engine tables, in particular by
  **The Grand Archives** and **Hexinton**. The tables themselves are not included.
- The save slot field follows the [GameMan layout in the eldenring crate](https://docs.rs/eldenring/latest/src/eldenring/cs/game_man.rs.html#83).
- **Libraries:** [Dear ImGui](https://github.com/ocornut/imgui), [MinHook](https://github.com/TsudaKageyu/minhook),
  [nlohmann/json](https://github.com/nlohmann/json) and [spdlog](https://github.com/gabime/spdlog).
- **Fonts:** [Cinzel](https://github.com/NDISCOVER/Cinzel) and
  [EB Garamond](https://github.com/octaviopardo/EBGaramond12) (SIL Open Font License 1.1).
- **Config tool:** built on [.NET](https://github.com/dotnet/runtime) and [WPF](https://github.com/dotnet/wpf) (MIT).
- **Required, not included:** [ModEngine 2](https://github.com/soulsmods/ModEngine2).
- **Screenshots:** taken in game with this mod (German texts).

Elden Ring is a trademark of FromSoftware, Inc. / Bandai Namco Entertainment Inc., Twitch is a trademark of Twitch
Interactive, Inc. This is an unofficial fan mod. It is not affiliated with or endorsed by them and contains none of the
game's files.

### License

GPL-3.0-or-later, see [`LICENSE`](LICENSE). The licenses of the bundled libraries and fonts are in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md). Both files are also in the zip.

---

## Deutsch

Eine Chaos-Mod im Stil der GTA-V-Chaos-Mod für **Elden Ring** (DLL für ModEngine 2).
Alle 30 Sekunden passiert etwas Zufälliges oder etwas, das der Twitch-Chat ausgewählt hat: Deine Runen sind weg, du
spielst in der Ego-Perspektive, stehst plötzlich vor einem Boss oder alle Gegner sind unsterblich. Oben läuft eine
Timer-Leiste, rechts stehen die aktiven Effekte mit ihren Restzeiten, links das Abstimmungsfeld, alles im Look der
Menüs von Elden Ring: Gold auf Schwarz, römische Großbuchstaben und auslaufende Linien.
Texte im Spiel, Chatnachrichten und Konfig-Tool gibt es auf **Deutsch und Englisch**.

### Voraussetzungen (Spiel)

| | |
|---|---|
| Elden Ring | Steam-Version, `eldenring.exe` **2.7.2.0** (siehe [Nach einem Spiel-Patch](#nach-einem-spiel-patch)) |
| ModEngine 2 | [2.1.0](https://github.com/soulsmods/ModEngine2/releases) |
| Shadow of the Erdtree | nicht nötig |

> [!WARNING]
> Nur **offline und ohne Easy Anti-Cheat** spielen, wie bei jeder ModEngine-Mod. `launchmod_eldenring.bat` startet das
> Spiel so. Wer mit verändertem Spiel online geht, riskiert eine Sperre des Accounts.

### Installation

1. `TotallyEldenChaos-<Version>.zip` unter [Releases](https://github.com/sempt3x/TotallyEldenChaos/releases)
   herunterladen.
2. Den Ordner `TotallyEldenChaos` aus der Zip in den ModEngine-Ordner legen, neben `config_eldenring.toml`
   (nicht in dessen Ordner `mod`).
3. `config_eldenring.toml` öffnen und die Zeile `external_dlls` ändern in:
   ```toml
   external_dlls = [ "TotallyEldenChaos\\TotallyEldenChaos.dll" ]
   ```
4. Das Spiel mit `launchmod_eldenring.bat` starten.

Sobald dein Charakter geladen ist, läuft oben die Timer-Leiste. Passiert nichts, prüfe zuerst den Pfad aus Schritt 3.
Liegt im Mod-Ordner eine `TotallyEldenChaos.log`, wurde die DLL geladen, und im Log steht, was nicht stimmt.

**Update:** Spiel und Konfig-Tool schließen und die neuen Dateien über die alten kopieren, **außer
`TotallyEldenChaos.ini`**, denn darin stehen deine Einstellungen. Die Twitch-Anmeldung liegt woanders und bleibt erhalten.

### Bedienung

| Taste | Funktion |
|---|---|
| **Ende** | Chaos pausieren / fortsetzen. Pausieren beendet die laufenden Effekte |
| **Bild ab** | Nächsten Effekt sofort auslösen (beendet eine laufende Abstimmung) |
| **Bild auf** | Testmodus: alle Effekte nacheinander auslösen |
| **Strg+Ende** | Zurücksetzen: alle Effekte beenden, Abklingzeiten löschen und zur ersten Gnade teleportieren (Teleport abschaltbar) |
| **Einfg** | Twitch: neu anmelden / Konto wechseln (nur mit Chatnachrichten) |
| **Strg+F8** | Schalter: Geisterasche überall beschwörbar |
| **Strg+F9** | Schalter: Mimic-Träne sperren (ausgegraut, als Herausforderung) |
| **Strg+F10** | Für diese Spielsitzung zwischen der Chaos-UI im Spiel und [nur in OBS](#streamer-modus-in-obs) wechseln |

Alle Tasten lassen sich im Konfig-Tool oder in der INI unter `[Hotkeys]` ändern, z. B. `sToggle = F7`.

### Einstellungen (Konfig-Tool)

**`TotallyEldenChaos-Konfig.exe`** liegt im Mod-Ordner. Änderungen gelten ab dem nächsten Spielstart.

| Seite | Inhalt |
|---|---|
| Allgemein | Sprache, Zeit zwischen Effekten, Effektdauern, Chaos sofort aktiv, Sicherung des Spielstands |
| Effekte | Jeden Effekt an- oder ausschalten, dazu Gewichtung, Dauer und Abklingzeit |
| Schalter | Dauerhafte Änderungen: Geisterasche überall, Geisterglocke geben, Mimic-Träne sperren |
| Tasten | Taste anklicken und die neue drücken |
| Twitch | Kanal, Abstimmungsart, Chatnachrichten, **„Mit Twitch anmelden“**, eigene Client-ID |
| Anzeige | Streamer-Modus, Größe, Timer-Leiste, Effektliste, Banner, Abstimmungsfeld, Schrift, Farbe |

Bilder des Tools findest du [im englischen Teil](#settings-config-tool).

**Speichern** (oder Strg+S) schreibt in die `TotallyEldenChaos.ini`. Kommentare und Reihenfolge bleiben erhalten. Das
Tool ist eine einzelne .exe mit eingebauter .NET-Laufzeit, es muss also nichts installiert werden. Du kannst die INI auch
direkt bearbeiten.

**Sprache:** Standardmäßig richtet sich die Mod nach Windows (deutsches Windows = Deutsch, sonst Englisch). Selbst
festlegen: im Tool unter *Allgemein → Sprache* oder in der INI mit `sLanguage = de` / `en`.

### Twitch-Abstimmung

1. Den Kanalnamen im Konfig-Tool auf der Seite *Twitch* eintragen (oder in der INI: `sChannel = deinkanal`).
2. Das Spiel starten. Links erscheint das Abstimmungsfeld mit drei Effekten.
3. Der Chat schreibt `1`, `2` oder `3`. Jeder Zuschauer hat eine Stimme pro Runde und kann sie mit einer neuen Nachricht
   ändern.
4. Läuft der Timer oben ab, startet der Gewinner und eine neue Abstimmung beginnt.

> [!IMPORTANT]
> **Du streamst mit OBS Studio?** Wenn du dich überraschen lassen willst, nutze den [Streamer-Modus](#streamer-modus-in-obs).
> Damit du und deine Zuschauer die UI im Spiel sehen, richte die Spielaufnahme wie folgt ein.
> Öffne in OBS die Eigenschaften der [**Spielaufnahme**](https://obsproject.com/kb/game-capture-source),
> wähle **Bestimmtes Fenster erfassen** und dann `eldenring.exe`. Aktiviere **Drittanbieter-Overlays aufnehmen (z. B. Steam)**.
> Diese Option ist standardmäßig aus. Bei der **Fensteraufnahme** gibt es sie nicht.
> Prüfe vor dem Stream die OBS-Vorschau. Fehlt das Overlay noch, starte Elden Ring neu und prüfe die Vorschau erneut.

Für die Abstimmung liest die Mod nur den öffentlichen Chat mit, anonym und verschlüsselt. Dafür ist keine Anmeldung nötig.
Ohne Kanal wählt die Mod die Effekte selbst aus.

| Einstellung in `[Twitch]` | Wirkung |
|---|---|
| `bProportionalVoting = true` | Die Chance entspricht dem Stimmenanteil, statt „die meisten Stimmen gewinnen“ |
| `bRandomEffectOption = true` | Zusätzliche Option „Zufälliger Effekt“ |
| `bAlternateVoteNumbers = true` | Jede zweite Runde nutzt die nächsten Nummern (4, 5, 6), damit späte Stimmen nicht für die falsche Option zählen |

**Chatnachrichten (optional):** Soll die Mod die Optionen und den Gewinner auch in den Chat schreiben, braucht sie eine
Anmeldung. Schalte die Chatnachrichten im Konfig-Tool ein, klicke auf **„Mit Twitch anmelden“** und bestätige im Browser
mit dem Konto, das schreiben soll. Du gibst nie ein Passwort oder einen Token in der Mod ein. Die Anmeldung liegt
verschlüsselt für deinen Windows-Benutzer in `%LOCALAPPDATA%\TotallyEldenChaos\TwitchLogin.dat`. Ist sie abgelaufen,
öffnet die Mod beim nächsten Start wieder den Browser. Für eine eigene Twitch-Anwendung trägst du deren Client-ID bei
`sClientId` ein.

### Streamer-Modus in OBS

Im Stream sehen alle Zuschauer die Abstimmung, die Timer-Leiste, die Effekte und das optionale Banner. Im Spiel bleibt die Chaos-UI ausgeblendet.
Die normale Oberfläche von Elden Ring bleibt für dich sichtbar. Laufende Abstimmungen bleiben beim Umschalten erhalten.

1. Füge in OBS **über der Spielaufnahme** eine [Browserquelle](https://obsproject.com/kb/browser-source) hinzu.
   Aktiviere **Lokale Datei** und wähle `TotallyEldenChaos/OBS.html` im installierten Mod-Ordner.
2. Stelle Breite und Höhe auf die Spielauflösung ein (z. B. 1920 × 1080) und lege die Quelle in der Szene genau über das Spielbild.
3. Aktiviere im Konfig-Tool **Anzeige → Streamer-Modus**, speichere und starte das Spiel. Lade einen Charakter und prüfe die
   OBS-Vorschau. Mit **Strg+F10** kannst du während des Spielens jederzeit umschalten.

Bei ausgeschaltetem Modus, auf Ladebildschirmen und kurz nach Spielende wird die Browserquelle transparent.
Du kannst sie in der Szene lassen. **Drittanbieter-Overlays aufnehmen** brauchst du nur für die normale Anzeige im Spiel.
Die Quelle nutzt die mitgelieferten Schriften und liest `OBS-state.json` aus demselben Ordner. Dafür braucht die Mod dort
Schreibzugriff. In der INI sind `bStreamerMode = false` unter `[UI]` und `sStreamerMode = Ctrl+F10` unter `[Hotkeys]` voreingestellt.
Wenn du den Chat mitliest, schalte die optionalen Chatnachrichten aus, damit die Mod dort keine Optionen oder Gewinner verrät.

### Effekte (71)

**Sofort:** Sofortiger Tod · Nur noch 1 HP · Volle Heilung · Halbe HP · HP-Roulette · Lebenstausch ·
Russisches Roulette · Ab in die Luft · Zufälliger Teleport · Boss-Teleport · Zufallsbelohnung · Glücksrad ·
Runen halbiert · Runen-Geschenk · Runen weg · Doppelte Runen · Runen-Lotterie · Stufenaufstieg\* ·
Attribut maximal\*\* · Attribut verkümmert\*\* · Zurück auf Stufe 1\*\* · Segen oder Fluch · Nichts ·
Plötzlich Mitternacht · Plötzlich Mittag · Zeitsprung

**Mit Dauer:** Irgendwo im Nirgendwo ·
Gottmodus · Pazifist · Keine FP · Ein Treffer und tot · Regeneration · Zweite Chance · FP-Abfluss ·
Unendlich FP · Doppelter Schmerz · Schildwall · Glücksschild · Verfluchte Heilung · Bleib in Bewegung! ·
Nicht bewegen! · Eingefroren · Controller weg · Zurückspulen · Lag-König · Teleport-Fieber · Wurzeln geschlagen ·
Keine Ausdauer · Unendlich Ausdauer · Schwere Beine · Leere Tränke · Unendliche Gegenstände · Kein Mimic ·
Ego-Perspektive · Fischauge · Vogelperspektive · Runen auf Treuhand · Runensteuer · Runen-Leck · Runenquelle ·
One Punch Man · Unsterblich – alle · Waffenstillstand · Zeitstopp · Tarnkappe · Speedrunner · Zufällige Animation ·
Zeitlupe · Turbo · Wellenzeit · Kampfrausch

\* verändert deinen Charakter dauerhaft · \*\* verändert deinen Charakter dauerhaft und ist ab Werk **aus**

*Zufälliger Teleport* führt zu einem zufälligen Ort der Gnade. *Irgendwo im Nirgendwo* lässt dich irgendwo in der offenen
Welt vom Himmel fallen, auch in einen See, auf eine Klippe oder in tiefes Wasser. Der Sturz selbst tut nicht weh, der Ort
vielleicht schon.

Lange Effekte laufen standardmäßig 90 s, kurze 30 s, deshalb sind oft mehrere gleichzeitig aktiv. Effekte, die sich
gegenseitig stören würden (z. B. *Zeitlupe* und *Turbo*), laufen nie zusammen.

### Dein Spielstand

- Bei jedem Start kopiert die Mod deinen Spielstand nach `%APPDATA%\EldenRing\<ID>\TotallyEldenChaos-Backups` und behält
  standardmäßig die 10 neuesten Kopien. Mit `iBackupsToKeep` änderst du die Anzahl. Unter *Allgemein* kannst du die
  Sicherung abschalten (`bBackupSave = false`).
- Die Mod sichert `ER0000.sl2` und `ER0000.co2`. Ist eine Datei leer, bricht sie die Sicherung ab. Beim Aufräumen
  bleiben Kopien erhalten, die eine in der neuen Sicherung fehlende Datei enthalten. Um eine Kopie dauerhaft zu behalten,
  benenne ihren Ordner z. B. in `Vor dem DLC` um. Die Mod berücksichtigt nur Ordner im Format
  `JJJJ-MM-TT_HH-MM-SS`, die ausschließlich Spielstandsdateien enthalten.
- *Runen auf Treuhand* zahlt die Runen an den ursprünglichen Speicherplatz zurück. Wenn du die Figur wechselst,
  lade diesen Speicherplatz vor dem Schließen des Spiels erneut. Offene Rückzahlungen bleiben nur für die laufende
  Spielsitzung im Arbeitsspeicher. Der Effekt braucht den Eintrag `PlayerSaveSlot` aus der mitgelieferten `offsets.json`.
- **Wiederherstellen:** Spiel schließen und die Dateien aus dem gewünschten Sicherungsordner zurück nach
  `%APPDATA%\EldenRing\<ID>` kopieren. Bietet die Steam Cloud danach den neueren Stand an, behalte den lokalen.
- Verlorene Runen, geänderte Stufen und erhaltene Gegenstände speichert das Spiel wie alles andere. Nimm einen eigenen
  Charakter, wenn du deinen Hauptcharakter nicht riskieren willst.

### Nach einem Spiel-Patch

Die Speicheradressen sind nicht fest in der DLL eingebaut, sondern stehen in `offsets.json` (Byte-Muster und
Zeigerketten). Viele Muster überstehen einen Patch. Wird eines nicht mehr gefunden, schaltet die Mod nur die Effekte ab,
die es brauchen, und nennt sie in `TotallyEldenChaos.log`. Korrigierte Werte kannst du in `offsets.json` eintragen, ohne
die Mod neu zu bauen.

In `teleports.json` stehen die Ziele von *Boss-Teleport*. Mit `"includeDlc": true` kommen auch Orte aus Shadow of the
Erdtree vor (nur wenn du den DLC besitzt).

### Probleme

**Geisterasche ist ausgegraut:** *Geisterasche überall* ist ab Werk aus. Einschalten kannst du es mit **Strg+F8** oder im
Konfig-Tool. Es hebt nur den Abstand zum Wiedergeburtsmonument auf. Nötig bleiben die **Geisterglocke (Spirit Calling
Bell)** und genug FP oder HP: Die Mimic-Träne kostet **660 HP**, keine FP. Fehlen die Glocke oder die HP für die
Mimic-Träne, sagt dir die Mod das beim Einschalten. Mit *Geisterglocke automatisch geben* auf der Seite *Schalter*
(`bGiveSpiritBell = true`) bekommst du die Glocke von Anfang an. Sie bleibt im Spielstand.

In `TotallyEldenChaos.log` im Mod-Ordner stehen die Spielversion, die gefundenen Muster, die Twitch-Verbindung und jeder
Effekt. Stürzt das Spiel ab, schreibt die Mod einen Absturzbericht ans Ende. Das Log wird beim nächsten Start
überschrieben. Sichere es also vorher und hänge es an, wenn du ein
[Issue](https://github.com/sempt3x/TotallyEldenChaos/issues) eröffnest.

### Bauen

Du brauchst Visual Studio 2026 mit C++ (inklusive vcpkg) und das .NET 10 SDK.

```powershell
.\build.ps1                                     # build\mod\TotallyEldenChaos und dist\TotallyEldenChaos-<Version>.zip
.\build.ps1 -DeployDir "C:\Pfad\zu\ModEngine2" # kopiert die Mod zusätzlich in den ModEngine-Ordner
.\build.ps1 -Fresh                              # CMake neu konfigurieren
```

Die [Tests](#tests) arbeiten mit temporären Dateien und laufen ohne Spiel oder Twitch-Anmeldung.
Den Aufbau des Projekts zeigt die Übersicht unter [Project structure](#project-structure).

### Mitwirkende und Quellen

- **Entwicklung:** [sempt3x](https://github.com/sempt3x) zusammen mit Claude (Anthropic).
- **Idee:** inspiriert von [Chaos Mod V](https://github.com/gta-chaos-mod/ChaosModV) für GTA V. Schwesterprojekt:
  [Totally Skyrim Chaos](https://github.com/sempt3x/TotallySkyrimChaos).
- **Spieldaten:** Muster, Zeiger und Parameter beruhen auf den Cheat-Engine-Tabellen der Community, vor allem von
  **The Grand Archives** und **Hexinton**. Die Tabellen selbst sind nicht enthalten.
- **Bibliotheken, Schriften und Konfig-Tool:** siehe [Credits](#credits) und
  [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).
- **Screenshots:** im Spiel mit dieser Mod aufgenommen.

Elden Ring ist eine Marke von FromSoftware, Inc. / Bandai Namco Entertainment Inc., Twitch eine Marke von Twitch
Interactive, Inc. Dies ist eine inoffizielle Fan-Mod. Sie steht in keiner Verbindung zu den genannten Firmen und enthält
keine Dateien des Spiels.

### Lizenz

GPL-3.0-or-later, siehe [`LICENSE`](LICENSE). Die Lizenzen der enthaltenen Bibliotheken und Schriften stehen in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md). Beide Dateien liegen auch in der Zip.
