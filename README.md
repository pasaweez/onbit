# OnBit

A small robot for your desk that shows what your coding agents are doing. It lives on an M5Stack Gray and plays a sound when an agent needs you.

<p align="center">
  <img src="docs/onbit.gif" width="480" alt="The robot types on a laptop, jumps because a job is done, waters a plant, follows a firefly, asks a question, and falls asleep">
</p>

The pictures come from the code that draws the screen, not from a camera. The threads and numbers in them are examples.

## What it does

- **Shows the real work.** The robot types when your agent writes code, and reads a book when your agent reads files. It has eleven jobs like this.
- **Calls you.** When an agent asks a question, the robot jumps and plays a tune. When a job is done, it celebrates.
- **Waits with you.** When a thread waits for you, the robot finds something to do, such as a plant, a rope, or a snack. An amber mark stays on the screen.
- **Counts the day.** You see the agent hours, the tokens, and about what the tokens would cost at API prices. A garden grows with the agent hours.
- **Opens a thread.** You see how full its context is, when it last worked, and one sentence about it.
- **Watches your websites.** The robot smokes when one of them is down.
- **Follows the day.** The light follows the real sun in Bangkok, or a place that you set. The robot has a hat for each day of the week and for eight feasts.
- **Keeps time.** Press C for a Pomodoro, a countdown, or a stopwatch. The robot reads with you. This works without a Mac too.
- **Is a clock without the Mac.** On power alone it shows the date and the time, and the robot lives on a farm. The camera follows it to the field, the town, and the river.
- **Sleeps.** After 15 minutes without work, the robot sleeps and the screen gets dark.

![Eleven jobs: code, documents, pictures, reading, the web, commands, thinking, leading helpers, tests, advice from an owl, and photos](docs/jobs.png)

![The list of threads, and the pages of three threads](docs/threads.png)

![The timer: picking a Pomodoro, focus, a long break, and a 30 minute timer at night](docs/timer.png)

![The clock mode: field, town, river, mine, barn, beach, forest, and home by day and by night](docs/farm.png)

The [guide](docs/guide.md) explains every icon, pose, and hat.

## What you need

| Part | Which one | Why |
|---|---|---|
| Board | M5Stack Gray | We built and tried the firmware only for this board. |
| Cable | USB, for data | It gives power to the board and carries the status. |
| Computer | A Mac with [T3 Code](https://github.com/pingdotgg/t3code) | OnBit reads the threads from T3 Code on the same Mac. |
| Tool | [uv](https://docs.astral.sh/uv/) | It gets Python and the packages for you. |

## Put it on the device

**Flashing replaces what is on the board.** To keep the old content, [save it first](docs/guide.md#save-the-old-content-of-the-board).

1. Connect the board. If macOS asks to allow the accessory, click Allow.
2. To watch your websites, write one address in a line in `~/.config/onbit/sites`. You can skip this.
3. Flash the board and start the Mac side:

   ```sh
   uvx --from platformio --with pip pio run -d firmware -t upload
   mac/start.sh
   ```

The first build takes a minute or two. The board then shows the [clock mode](docs/guide.md#clock-mode), and the robot comes up after `start.sh`. If it does not, look in `~/Library/Logs/onbit.log`. The line `connected /dev/cu.usbserial-...` means that the Mac found the board.

`start.sh` runs until you log out. To stop it, use `launchctl remove onbit`.

Or give the work to your agent:

```text
Set up OnBit from this repo on my M5Stack Gray. Follow "Put it on the device" in README.md.
Ask me which websites to watch. Stop and ask me before you flash, because it replaces what is on the board.
```

## Use it

| Button | Robot | Thread list | One thread | Dressing room |
|---|---|---|---|---|
| A | Open the list | Up. From the first thread: back to the robot | The thread before | Next hat |
| B | Pet the robot | Open the thread | Back to the list | Next color |
| C | Open the timer | Down | The next thread | Save and leave |
| Hold A | Open the dressing room | | | |
| Hold B | Sound on or off | Sound on or off | Sound on or off | Next [theme](docs/guide.md#dot-theme) |

Shake the board to make the robot dizzy.

With a timer on the screen, A and C pick the time, and B starts and stops it. The [guide](docs/guide.md#timer) has the details.

More settings are at the top of `mac/status.py`, such as the volume and the place of the sun. Run `mac/start.sh` again after a change, because it runs a copy of the file. The guide has [all the settings](docs/guide.md#settings).

## How it works

1. `mac/status.py` reads the T3 Code database on your Mac. It never writes to it.
2. It draws the text as small pictures and sends them over USB with the name of a mood.
3. The board draws and moves the robot itself, about 30 times a second.

Your thread titles and messages go only to the board, over USB. The script on the Mac uses the internet for three things:

- It opens each website in `~/.config/onbit/sites` once a minute.
- It opens a test page of Apple once a minute, to see if the Mac is online.
- It asks your CLIProxyAPI hub what is left of your Claude plans, if you [set one up](docs/guide.md#show-what-is-left-of-your-claude-plans).

The board uses the internet only to get the time, and only after you give it your Wi-Fi.

## Limits

- It shows only the threads of T3 Code on the Mac that it is connected to.
- The T3 Code database is private to that app, so an update can break the reader. The screen then shows a red cross and the error.
- The job of the robot is a guess from the names of tools and files, and from the English description of a command.
- A question in a reply counts only when it is the last line.
- The token count can be old, because T3 Code decides when to update it. After 30 minutes the numbers turn pale.
- We used it with one board and one Mac (macOS 27, Apple silicon).

## Work on it

You can see a change without a board. `tools/film.py` runs the same `scene.h` on a Mac and draws the pictures on this page. You need uv, clang++, and ffmpeg.

```sh
uv run --with pyserial --with pillow --with psutil --with pyobjc-framework-Cocoa --with pyobjc-framework-CoreText --no-project python tools/film.py
```

You see the new pictures in `docs/`. To test the rules of the Mac side, run `uv run mac/status.py --test`. To test the timer and the clock mode, run `tools/sim/test.sh`. For pictures of the clock mode, run `tools/farm_film.py`. Each prints `ok`.

Where this goes: [the vision](docs/vision.md). Ideas for later are in [specs/companion-modes/spec.md](specs/companion-modes/spec.md).

## Where it goes

We build OnBit in public. The [long-term vision](docs/vision.md), the specs, and the experiments are in this repo, also the ideas that may fail.

| Step | Status |
|---|---|
| A robot on your desk, for T3 Code | Works |
| A timer on the board | Works |
| A Mac app for T3 Code and plain Claude Code | [Next](specs/open-source/spec.md) |
| Your own mascot, made with your own AI | [Tried on the simulator](spikes/mascot-pack/README.md) |
| A release to download | Planned |
| A small OnBit that you carry, and answer by voice | [Vision](docs/vision.md) |

You have another board or an idea? Open an issue. We can test only the M5Stack Gray.

## Credits

- The two tunes and the rule that finds a question come from [tiny-pal](https://github.com/pengpal/tiny-pal), MIT, Copyright (c) 2026 pengpal.
- The blink and gaze timing follows [m5stack-avatar](https://github.com/stack-chan/m5stack-avatar), MIT, Copyright (c) Shinya Ishikawa.
- Ideas, with no code or art taken: the garden from [Rusty's Retirement](https://store.steampowered.com/app/2666510/Rustys_Retirement/) and [AgentPet](https://github.com/ntd4996/agentpet), a motion of its own for subagents from [clawd-on-desk](https://github.com/rullerzhou-afk/clawd-on-desk), and the visitor from Neko Atsume.
- The font is [Jersey 20](https://fonts.google.com/specimen/Jersey+20), SIL Open Font License 1.1. The license is in `mac/fonts/`.

## License

[MIT](LICENSE)
