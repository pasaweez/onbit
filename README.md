# Faotoh

A small desk companion on an M5Stack Gray. A robot on the screen shows what your coding agents are doing, and plays a sound when one needs you.

Faotoh is Thai for "watching the desk" (เฝ้าโต๊ะ).

![The eight screens](docs/moods.png)

## What it does

- Types on a laptop while a thread runs in T3 Code.
- Jumps and plays a tune when an agent asks a question. It stops after 45 seconds.
- Celebrates for 12 seconds when a job is done.
- Sleeps when nothing has happened for 15 minutes.
- Smokes when one of your websites is down.

| Button | Robot screen | Thread list |
|---|---|---|
| A | Open the list | Scroll up |
| B | Pet the robot | Go back |
| C | Open the list | Scroll down |
| Hold B | Sound on or off | Sound on or off |

Shake the board to make the robot dizzy.

## How it works

`mac/status.py` reads the T3 Code database on the same Mac, read-only. It draws the text as small PNG pictures, because macOS sets Thai marks correctly, and sends them over USB with the name of a mood. The board draws and moves the robot itself.

If the Mac is silent for 30 seconds, the board says that its data is old.

## Run it

You need a Mac, [uv](https://docs.astral.sh/uv/), and an M5Stack Gray on USB. If macOS asks to allow the accessory, click Allow.

```sh
uvx --from platformio --with pip pio run -d firmware -t upload
mac/start.sh
```

`start.sh` runs until you log out. To stop it, use `launchctl remove faotoh`. The log is `~/Library/Logs/faotoh.log`.

Flashing replaces what is on the board. `tools/backup.py` saves the old content first.

Change the websites (`SITES`) and the volume (`VOLUME`) at the top of `mac/status.py`.

## Limits

- The T3 Code tables are private to that app, so an update can break the reader. The screen then shows the error.
- It only sees threads on the Mac it is plugged in to.
- A question counts only when it is the last line of the reply.

## Next

The plan for a work timer, meditation, computer load, wireless use, and a small game is in [specs/companion-modes/spec.md](specs/companion-modes/spec.md).

## Credits

- The two tunes and the rule that finds a question come from [tiny-pal](https://github.com/pengpal/tiny-pal), MIT, Copyright (c) 2026 pengpal.
- The blink and gaze timing follows [m5stack-avatar](https://github.com/stack-chan/m5stack-avatar), MIT, Copyright (c) Shinya Ishikawa.

MIT license.
