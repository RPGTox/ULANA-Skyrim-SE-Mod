# ULANA for Skyrim Special Edition

Talk with the characters of *The Elder Scrolls V: Skyrim Special Edition* through **ULANA**, the desktop app for AI
conversations (speech-to-text, a language model, text-to-speech, memories and an overlay).

This mod is the game's side. It tells ULANA who is there, who you play and what happens, plays the characters' lines
from their mouths with lip sync, and carries out ULANA's commands in the game. ULANA keeps the dialogue, the voices,
the memories and every setting.

## Requirements

| | |
|---|---|
| Game | Skyrim Special Edition / Anniversary Edition **1.6.x** (tested target: 1.6.1170) |
| Script extender | [SKSE64](https://skse.silverlock.org/) for your game version |
| Library | [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444) (AE files) |
| ULANA | running on the same computer, a build that speaks version 1 of the game protocol |
| Display | windowed or borderless (see *Display mode*) |

Optional: PROTEUS and Multiple Characters of Skyrim are supported, with the setting *Monitor character switching*.

## Install

1. Install SKSE64 and Address Library.
2. Install `ULANA-SkyrimSE-<version>.zip` with your mod manager (Vortex, Mod Organizer 2). It holds
   `SKSE\Plugins\ULANA.dll`, `ULANA.esp` (a light plugin), its scripts, the voice slot files and this file.
3. Activate `ULANA.esp`.
4. In ULANA, open **Settings > Game > Import game** and choose `skyrim_se-profile-<version>.zip`. It replaces ULANA's
   built-in profile for this game with the one made for this mod (characters, lore, actions and the mod's settings).
5. Start ULANA, then the game through SKSE, and load a save.

### Display mode

ULANA's overlay (subtitles, text box, participants) cannot show over a game in exclusive fullscreen. In
`Documents\My Games\Skyrim Special Edition\SkyrimPrefs.ini`, section `[Display]`:

```ini
bFull Screen=0
bBorderless=1
```

You can also choose borderless in the launcher or in SSE Display Tweaks. The mod warns you in game when it finds
exclusive fullscreen.

### Connection

There is nothing to configure. The mod talks to ULANA over a local WebSocket. It connects once a game is loaded.
Without ULANA the game plays normally, and the mod keeps looking for it in the background.

## Use

### Commands

Look at a character, or talk to them, and use **Add to Conversation**. Each command has a key and a lesser power:

| Command | Default key | Lesser power | What it does |
|---|---|---|---|
| Add to Conversation | not assigned | *ULANA: Add to conversation* | Starts a conversation with the target, or brings them into the running one. |
| Remove from Conversation | not assigned | *ULANA: Remove from conversation* | The target leaves. The last one leaving ends the conversation. Nothing happens on anyone else. |
| End Conversation | not assigned | *ULANA: End conversation* | Ends the conversation. |
| Add Followers to Conversation | not assigned | *ULANA: Add Followers to Conversation* | Brings every follower close by into the conversation at once. |

Choose the keys in ULANA, under **Settings > Game Mod**. The same commands also exist as spells (off by default).
Characters also have two lines in their own dialogue:
"Let's talk. (Add to ULANA conversation)" and "That will be all. (Remove from ULANA conversation)".

### Speaking

You speak with ULANA's own keys. This game's profile sets them to:

| Key | |
|---|---|
| **Alt Gr+U** | type a line |
| **Alt Gr+I** | microphone |
| **Alt Gr+O** | the character speaks again |
| **Alt Gr+G** | describe an event |
| **Alt Gr+H** | history |
| **Alt Gr+P** | participants panel |

### During a conversation

- **Who leaves.** A participant who dies, goes out of earshot or unloads leaves the conversation. One who is bleeding
  out stays. Fast travel keeps the conversation, as your followers come along. Your character's death, loading a save
  or going back to the main menu ends it.
- **Voices.** The game plays ULANA's lines from the character's head (3D sound, with the game's Voice volume), with
  lip sync from the phoneme timings or, without them, from the voice's loudness. With ULANA's *Voice my own lines* on,
  your character says your lines the same way.
- **Subtitles.** ULANA's lines show in the game's own subtitle area, unless ULANA is set to show subtitles in its
  overlay only.
- **Pauses.** A menu that pauses the game pauses the line too, and ULANA waits. While a menu, the console or another
  mod's text box is open, ULANA does not take your voice or text. While you type in ULANA, the game's keys are held so
  that your character does not move.
- **The game comes first.** Opening the game's own dialogue with a speaker, or a quest line of theirs, stops ULANA's
  line.
- **Notifications.** The game shows ULANA's messages in the corner, as "ULANA: ...".

### Actions

Characters can act on what is said. Each action can be switched off in ULANA's **Actions** tab.

| Action | In the game |
|---|---|
| Follow | the character follows you (the game's own follower system) |
| Inventory | the character opens their inventory to you |
| Offended | the character's relationship with you drops one rank, never to hostility |
| Forgiven | the rank taken by *Offended* comes back |

## Settings

Every setting is in ULANA, under **Settings > Game Mod**, with Skyrim selected. Changes reach the game at once. The mod
has no settings file and no in-game menu (no MCM page).

### Mod settings

| Setting | Default | |
|---|---|---|
| Add to Conversation / Remove from Conversation / End Conversation / Add Followers to Conversation | not assigned | the command keys; `Ctrl`, `Alt`, `Shift` and `AltGr` combinations allowed |
| Target | dialogue_first | the character you talk to, else the one in the crosshair; or crosshair only |
| Give ULANA lesser powers / Give ULANA spells | on / off | adds them to your character or takes them away |
| Add ULANA dialogues | on | the two lines in everyone's dialogue (creatures only when their race allows dialogue) |
| Automatically start a conversation with Followers on load | off | after a save is loaded, a conversation starts with every follower within the radius below (once per load, when ULANA is running) |
| Add Followers radius (m) | 50 | followers farther away are not added (5 to 200) |
| Earshot (m) | 100 | a participant farther away leaves the conversation (0 to 200); 0 turns this off |
| Position updates per second | 8 | speakers' positions, for spatial voices (5 to 10) |
| Keep participants in place | on | participants stay where they are and look at you; followers keep following you (one told to wait stays waiting), and characters a quest drives are left free |
| Lip sync | phonemes | phonemes: the mouth follows the words, else the loudness; envelope: always the loudness |
| Monitor character switching (Multiple Characters of Skyrim/PROTEUS compatibility) | off | tells ULANA when you switch to another character, about 3 s after it settles. Your name is then read from the character's base record, so another mod's display-name override is ignored |
| Vanilla dialogue blacklist | empty | game lines never sent to ULANA: texts separated by `;`. A line containing one is left out (case ignored) |
| Debug log | off | more detail in the mod's log |

### Game events

Each kind has two switches: whether the characters are told, and **Participants react** (they answer at once instead
of with your next message). Events are told only during a conversation.

| Event | Told by default | React by default | |
|---|---|---|---|
| `participant_death` | yes | yes | a participant dies and leaves the conversation, with the killer's name |
| `participant_downed` | yes | yes | a participant is knocked unconscious (bleeding out) and stays, with the attacker's name when known |
| `participant_kill` | yes | no | your character or a participant (or their summon) kills someone who is not a participant |
| `participant_hit` | no | no | your character or a participant is hit, with who struck and with which spell (a weapon is not named); at most once every 5 seconds per pair |
| `combat` | no | yes | a participant starts or stops fighting |
| `item` | yes | no | your character gives an item to a participant, or a participant gives one to your character |
| `spell` | yes | no | your character or a participant casts a spell (not the ULANA powers) |
| `location` | yes | no | your character arrives in a new place (a city, a dungeon, a building) |
| `vanilla_dialogue` | no | no | experimental: what a participant says in the game's own dialogues, and your choices in the dialogue menu, are added to the conversation |

### Character and world context

What ULANA is told about the characters and the world. Equipment has one switch for your character and one for the
others.

| Context | Default | |
|---|---|---|
| equipment | off | what each character wears and has in hand, e.g. "Lydia wears Steel Armor, Steel Helmet and Steel Shield. In hand: Steel Sword (right)." |
| location | on | the building or cave, then the city or hold, e.g. "Dragonsreach, Whiterun"; in the wilds, the hold or "Skyrim" |
| time | on | the game's clock, e.g. "21:15" |
| weather | on | outdoors only, e.g. "It is snowing." |

## For mod authors

Other mods can tell ULANA something that happened. The event reaches the conversation only while one runs and
**External mods game_event** is on in ULANA's Game Mod tab (it is by default). They use Papyrus mod events. Three kinds:

| Mod event | Effect |
|---|---|
| `SendModEvent("RoleplayEvent", "<text>")` | context for the participants' next line |
| `SendModEvent("RoleplayEventNeedingReaction", "<text>")` | the participants answer it, after the current reply |
| `SendModEvent("RoleplayEventNeedingImmediateReaction", "<text>")` | the reply in progress is cut short, then the participants answer |

The text is a sentence written for the characters, in the present tense ("A dragon roars over the hills.").

## Limitations

- ULANA's lines are not the game's own dialogue: the speaker does not turn their head to their listener or gesture as
  they would in it.
- Characters from different plugins whose local reference ids are equal can share an id in ULANA.
- Nearby characters who are not in the conversation are not reported.
- Do not run another AI-conversation mod that uses the same keys at the same time.

## Troubleshooting

| Problem | What to check |
|---|---|
| Logs | `Documents\My Games\Skyrim Special Edition\SKSE\`: `ULANA.log` (the mod) and `ULANA_protocol.log` (every message). Turn on *Debug log* for more. ULANA logs the same messages in its `user\logs\protocol.log`. |
| "ULANA is not running." | Start ULANA: the mod connects by itself within a few seconds. |
| No powers | `ULANA.esp` is not active, or *Give ULANA lesser powers* is off. |
| No voice | Check that `Sound\ULANA\voice_0.wav` to `voice_7.wav` came with the mod and that `ULANA.esp` is active. The mod writes each line over one of these files; with MO2 the new ones go to the overwrite folder. |
| Lips only follow the loudness | The line came without phoneme timings. The mod's log says why once: `no_model` (a language ULANA has no aligner data for), `failed` or `late`. |
| Overlay missing | The game is in exclusive fullscreen: use borderless or windowed. |

## For developers

### Build and test

`tools\build.ps1` is the single entry point. It needs Visual Studio 2022 (C++ x64 tools), CMake, Ninja, vcpkg, Python 3
and the CommonLibSSE-NG submodule (`git submodule update --init --recursive`). The scenario and reconnect tests also
need ULANA's `bench` build (`fake_game.exe`).

| Command | Does |
|---|---|
| `powershell -ExecutionPolicy Bypass -File tools\build.ps1` | builds `ULANA.dll` and the tests, runs the unit tests |
| `tools\build.ps1 -Test` | + the scenario test: a whole session against ULANA's fake (`fake_game.exe --as-ulana`) |
| `tools\build.ps1 -Reconnect` | + the reconnect test: the fake is killed and restarted while the mod runs |
| `tools\build.ps1 -Package` | build, unit and scenario tests, then the Papyrus scripts, `ULANA.esp`, `dist\ULANA-SkyrimSE-<version>.zip` and `dist\skyrim_se-profile-<version>.zip` |
| `-Clean` | wipes `build\` first |

No machine path is stored in the repository. Each one comes from its parameter, else its environment variable, else
`tools\build.local.ps1` (git-ignored: copy `tools\build.local.example.ps1`):

| Parameter | Variable | |
|---|---|---|
| `-Vcpkg` | `VCPKG_ROOT` | vcpkg (required) |
| `-SkyrimDir` | `SKYRIM_DIR` | the game folder, for the Papyrus compiler (`-Package`) |
| `-Spriggit` | `SPRIGGIT_CLI` | `Spriggit.CLI.exe`, which builds `ULANA.esp` (`-Package`) |
| `-Ulana` | `ULANA_DIR` | the ULANA repository (default: `Documents\ULANA`) |
| `-Mingw` | `ULANA_MINGW` | the fake's runtime DLLs, when they are not on the PATH |

The unit tests check every message against ULANA's protocol schemas, and the profile's `mod_settings` against the
manifest (`build\unit_tests.exe --print-mod-settings` prints them). When ULANA itself is running, the scenario and
reconnect tests use the file bridge in `build\bridge` instead of the WebSocket.

### Layout

| Path | |
|---|---|
| `src/core` | no game API: manifest, messages, settings, facts, roster, keys, texts, lip sync tracks, the game clock |
| `src/link` | the only user of the ULANA SDK |
| `src/features` | one module per contract item, each declaring its own capability |
| `src/game` | Skyrim: the adapter, hooks, voices, lip sync, Papyrus actions, dialogues |
| `src/entry` | the SKSE plugin entry and the lifecycle mapping |
| `game_data/` | `ULANA.esp` as Spriggit YAML (`esp/`), Papyrus sources (`scripts/`), the voice slot files (`Sound/`) |
| `profile/skyrim_se/` | the game profile imported in ULANA |
| `tests/` | the unit, scenario (the real link and features with a stub game) and reconnect tests |
| `extern/CommonLibSSE-NG` | the SKSE plugin library (submodule) |
| `third_party/ulana_sdk/` | the SDK, unmodified (`VERSION.txt`) |

### Lifecycle mapping

| Game | Mod |
|---|---|
| SKSE `kDataLoaded` | installs the hooks, the adapter and the features; nothing is sent |
| SKSE `kPostLoadGame` / `kNewGame` | `hello_ULANA` (first time), else `game_session` on the running link: a new session, the conversation ends |
| SKSE `kSaveGame` | `game_saved` |
| a menu pauses the game / closes | `game_paused` |
| the main menu opens | `goodbye_ULANA` (`main_menu`) |
| the game closes | `goodbye_ULANA` (`game_closing`) |

## Licence

- **The mod's code:** MIT (`LICENSE`).
- **`ULANA.dll` as distributed:** GPL-3.0-or-later, because it statically links CommonLibSSE-NG (GPL-3.0-or-later with
  the modding exceptions). Its source is this repository.
- **The ULANA SDK** (`third_party/ulana_sdk`): MIT.
- **The prompts** (`profile/skyrim_se`): from ULANA, AGPL-3.0, partly derived from
  [Mantella](https://github.com/art-from-the-machine/Mantella) (AGPL-3.0).
- **The character bios** (`profile/skyrim_se/characters.csv`): CC BY-SA 3.0. See
  `profile/skyrim_se/characters_csv_attribution.txt`, which must stay with them.
