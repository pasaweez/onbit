# Wanderbit for everyone

Status: proposed, 2026-12-29. Nothing here is built. The owner has not chosen the scope yet.

## The goal

A person with the right board downloads a release, plugs the board in, and sees their own agents and their own mascot. The author runs the same release, as the first user.

- **Sources:** T3 Code and plain Claude Code. Codex comes when someone asks, because the author cannot test it.
- **Plan quota:** read from the hub that T3 Code knows, or from a hub address that the user types.
- **Mascot:** the user describes it, and their own AI makes it. Wanderbit pays for no AI.
- **Mac side:** an icon in the menu bar, not a terminal.

## Is it possible?

| Part | Answer | Evidence |
|---|---|---|
| Plain Claude Code: working, idle, needs permission | **Proven** | One terminal session on 2.1.358. `claude agents --json` said `busy`, `idle`, and `waiting` with `waitingFor: "permission prompt"`. No hooks needed. One call took 0.06 s |
| Plain Claude Code: which job, how full the context is | **Likely** | The session transcripts have the tool names and token counts. The file format is private to Claude Code |
| Plain Claude Code: "new" and "seen" | **No** | T3 Code stores when you last looked at a thread. We found nothing like it in the session data |
| Hub address from T3 Code | **Proven** | T3 Code's `settings.json` has `usageLimitSources.<id>.url` |
| Hub key from T3 Code | **No** | The file has only a mask. The real key is in a folder that T3 Code marks as not for reading. The user types it once |
| Plan quota without a hub | **Not proven** | The docs say the status line gets `rate_limits` on Pro, Max, and Ultra. Our test got none, but it ran through a proxy |
| A mascot from one sentence | **Proven on the simulator** | [The spike](../../spikes/mascot-pack/README.md): three wishes, three usable mascots |
| The same mascot on the board | **Likely** | It needs a new command, a place to save the file, and more colors |
| Menu bar icon | **Likely** | `status.py` already uses PyObjC, which can make one. Not tried |
| One app file to download | **Not tested** | Packing Python and PyObjC into an app |
| Any ESP32 with any screen | **No, not in v1** | See below |

### Why not any ESP32

- The layout is fixed at 320x240 with three buttons.
- Each kind of board needs its own screen driver, and we can test only the boards that we own.
- The firmware ran on one board only, the M5Stack Gray. We did not find the Gray in the M5Stack shop search.
- The nearest board on sale is the **M5Stack Basic V2.7**, 39.90 USD on 2026-12-29. It has the same screen size and buttons. Nobody has tried Wanderbit on it.

So v1 says: M5Stack Gray, tested; M5Stack Basic V2.7, wanted, needs one tester. Other boards come from people who own them.

## Who does this already

From a few GitHub searches on 2026-12-29. We can have missed some.

| Project | Stars | Same | Different |
|---|---|---|---|
| [Clawdmeter](https://github.com/HermannBjorgvin/Clawdmeter) | 2,448 | Desktop app, flashing in the app, about 33 boards, a mascot | Its center is plan usage. It uses Anthropic's mascot and fonts, and has no license |
| [claude-desktop-buddy](https://github.com/anthropics/claude-desktop-buddy) | 2,776 | Desk pet, custom GIF packs | Works with the Claude desktop app over Bluetooth. An example, not a product |
| [Lump](https://github.com/joebentham/desk-buddy) | 54 | Pet for Claude Code on a Mac | One board, set up with scripts |
| [claude-buddy](https://github.com/madhusoodhans/claude-buddy) | 0 | Menu bar app on a Mac, answers permission prompts | One board, Bluetooth |

What we did not find elsewhere: **T3 Code threads**, and **a mascot from one sentence that gets all poses at once**. The living scene is also our own. "Shows Claude Code on an ESP32" alone is not new.

Take no code or art from Clawdmeter.

## Decisions to make

### 1. The Mac app: keep Python, add a menu bar icon

| | Python and PyObjC | Tauri |
|---|---|---|
| Work | Add an icon and a small window to `status.py` | Write 1,100 lines again |
| Tests | Keep them | Write them again |
| Windows and Linux | No. The text is drawn by macOS | Possible |
| Download size | Larger | Smaller |

Proposal: Python for v1, on the Mac only. Change to Tauri when people ask for Windows.

There is no Apple signing certificate on this Mac. Without one, a user must click Open Anyway in System Settings the first time. Clawdmeter and claude-buddy ship like this too.

### 2. Sources

Each source gives the same list: id, title, state, job, context, last time. The rest of the code does not know where it came from.

- **T3 Code:** the reader of today.
- **Claude Code:** `claude agents --json` for the state, and the transcript for the job, the context, and the question at the end.
- **Both on:** leave out sessions with `entrypoint` `t3-code`, or they count twice. Leave out `sdk-cli`, because those are background runs. The entry point is in `~/.claude/sessions/<pid>.json`.

### 3. Plan quota

1. If T3 Code has a hub, show its address and ask only for the key.
2. If not, the user can type an address and a key.
3. With no hub, the bar is hidden.

The key goes in the macOS Keychain. It is an admin key, so the window must say so. It must also warn when the address is `http://`.

Quota from the status line waits until somebody can test it without a proxy.

### 4. Mascot packs

- The user opens **Make a mascot** in the menu, and types a wish.
- The app copies a full prompt. The user pastes it into any AI, and pastes the answer back.
- The app checks the file, shows a moving preview with the same `scene.h`, and sends it to the board.
- A pack is one small JSON file, so it is easy to share. No image model is needed.
- Check each file as untrusted input: exact size, known letters, and valid colors. It never holds code.

Later, if wanted: a button that runs the user's own `claude` instead of copy and paste, and own hats and scene items in the same way.

Not chosen: the [Codex pet format](https://github.com/openai/skills/blob/main/skills/.curated/hatch-pet/references/codex-pet-contract.md). It is a 1536x1872 picture with nine rows of frames, made with an image tool. It has no pose for our eight jobs.

## Personal values to move into settings

| Today | In the release |
|---|---|
| `SITES`: the author's websites | Empty |
| `PLACE`: Bangkok | From the time zone, or typed |
| Hub key in the author's own config file | Keychain |
| The summary comes from an `EN:` line | Keep as an option. The default is the start of the last reply |
| Hats for Thai days and feasts | A list that the user can turn off |
| "FRIDAY" on the start screen | "Wanderbit" |
| The first `/dev/cu.usbserial-*` | Ask the port "is this a Wanderbit?" first. It can be another device |

## Folders

```text
app/                 the Mac side (now mac/)
  sources/           t3.py, claude_code.py
  quota.py  draw.py  board.py  menu.py  settings.py
firmware/            the board side
mascots/             packs that come with it, and PROMPT.md
tools/               simulator, pictures, backup
docs/  specs/  spikes/
```

Split `status.py` only when a step below touches that part.

## Steps

Each step ends with something to try on the author's board.

1. **Settings and Claude Code.** A settings file, the two sources, and the port check. Try: turn T3 Code off and see a terminal session.
2. **Your mascot.** The pack command on the board, the prompt, the check, and the preview. Try: make one and see it on the desk. Measure the frame time.
3. **Menu bar.** An icon with status, settings, mascot, and start at login. Try: use it for a day with no terminal.
4. **Release.** The app file, the firmware file, and a button that flashes the board. It warns first, because flashing replaces what is on the board. Try: install on a second Mac from the release only.
5. **Public.** See below.

## Before the repo is public

A check on 2026-12-29 covered the text of all commits, the pull request text, and the first scene of the 25 old versions of `moods.png`.

- We found no keys, no email addresses of people, and no account names. Old pictures show the letters A, B, and C.
- The history does show the author's website addresses and the name of a config folder.
- Not checked: old GIF files frame by frame.

Run a secret scanner on the full history just before the change. Going public is the owner's decision.

## Not now

- **Codex, Windows, Linux:** when somebody asks.
- **Wi-Fi and Bluetooth:** USB works, and thread names stay on the cable.
- **Answering permission prompts from the board:** two projects have it, but a wrong press runs a command.
- **A gallery of mascots:** start with a `mascots/community/` folder and pull requests. Make a page when there are about ten.
