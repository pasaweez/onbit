# Wanderbit

A small desk companion on an M5Stack Gray. A robot on the screen shows what your coding agents are doing, and plays a sound when one needs you.

![The robot finishes a job, waters a plant, follows a firefly, asks a question, and falls asleep](docs/wanderbit.gif)

## What it does

- Does what your agent does, from its last tool calls: types for code, fills a page for documents, paints for pictures, reads a book, looks at a globe for the web, hits a button for commands, thinks, or leads its helpers with a megaphone. The pose changes only when the work changes.
- Works in a different way for each number of sessions. One: it does that job. Two: it goes from one job to the other. Three or more: it does each job in turn for 9 seconds, and juggles one window for each session in between, up to six. With four or more, it juggles on a ball.
- Jumps and plays a tune when an agent asks a question. It stops after 45 seconds.
- Celebrates for 12 seconds when a job is done.
- Finds something to do while a thread waits for you: ball, plant, book, skipping rope, dance, snack, butterfly, or a walk. An amber mark stays on the screen, and sometimes the robot knocks on the glass.
- Sleeps and dims the screen when nothing has worked for 15 minutes. Work, news, or a dead website turns the light up. A button gives one minute of light.
- Wears a hat for each day of the week, unless you pick one in the [dressing room](#dressing-room). It has the Thai color of that day: a yellow helmet on Monday, a pink bow on Tuesday, a green frog on Wednesday, an orange beanie on Thursday, blue headphones on Friday, a purple wizard hat on Saturday, and a red cap on Sunday.
- Dresses up for Christmas, New Year, Children's Day in Thailand, Chinese New Year, Valentine's Day, Songkran, Halloween, and Loy Krathong.
- Smokes when one of your websites is down.
- Grows a garden from your agent hours. One hour is a flower, ten hours are a tree, and the last flower is as tall as the part of the hour that is done. It starts again at midnight.
- Sends out one small helper with a box for each subagent, up to six.
- Gets a visit from a cat now and then, when nothing works.
- Shows one large robot for each session that works now, and one small robot for each subagent. When they do not fit, it shows a number.
- Shows the time and the date.
- Shows one icon for each thread that waits for you.
- Opens a thread, without the chat: how full its context is, when it last worked, and one sentence about it. The ring is full where Claude Code compacts the chat. It is yellow from 75% and red from 90%.
- Counts agent hours. This is the man-hour for agents: two agents that work for one hour at the same time are 2 agent hours. Sessions and subagents both count, from midnight. A session that waits for its subagent counts too.
- Shows the tokens you used today, and about what they would cost at API prices.
- Shows a thin bar along the bottom edge, like a health bar in a game, with one part for each Claude account on your [CLIProxyAPI](https://github.com/router-for-me/CLIProxyAPI) hub: how much of the plan is left. It counts the 5-hour or the weekly limit, whichever has less. It turns amber, then red, when a plan is nearly used up. A larger plan can have a longer part, because 50% of a large plan is more than 80% of a small one.
- Warns when the Mac is nearly full: a sign for CPU or memory comes up beside the clock, yellow from 80% and red from 90%. A Mac that is fine shows nothing.
- Has the light of the real sun in Bangkok. The sky, the ground, the hills, and the clouds go from violet to pink, blue, orange, and back, and the sun stands as high as it does outside. The Mac calculates this, so it needs no internet.

![One, two, three, four, and six sessions](docs/sessions.gif)

![A cat visits, then work starts and three helpers carry boxes](docs/garden.gif)

![Twelve screens by day and by night](docs/moods.png)

![The list of threads, and the pages of three threads](docs/threads.png)

![Eight jobs: code, documents, pictures, reading, the web, commands, thinking, and leading helpers](docs/jobs.png)

![Fifteen hats: seven for the week and eight for feasts](docs/outfits.png)

![One day in Bangkok, 29 December, from 05:30 to 23:00](docs/day.png)

The pictures show example threads and numbers.

| Icon | Meaning |
|---|---|
| Red bubble | A thread needs your answer |
| Red cross | A thread failed |
| Amber envelope | A reply you did not read yet |
| Pale bubble, or a check in the list | A reply you read |
| Window with a cross | Red: a website is down. Pale: the Mac is offline, or the first check is not done |
| Chip | The CPU of the Mac is busy, on average for 30 seconds. Yellow: 80% or more. Red: 90% or more |
| Memory stick | The memory of the Mac is nearly full. The same colors |
| Hourglass | Agent hours today |
| Lightning | Tokens today |
| Bar at the bottom | What is left of each Claude plan. Amber: 50% or less. Red: 20% or less. Dark: used. Grey: the number is more than 15 minutes old |
| Coin | About what the tokens would cost at API prices, in US dollars |

| Button | Robot screen | Thread list | One thread | Dressing room |
|---|---|---|---|---|
| A | Open the list | Up. From the first thread: back to the robot | The thread before | Next hat |
| B | Pet the robot | Open the thread | Back to the list | Next color |
| C | Open the list | Down | The next thread | Save and leave |
| Hold A | Open the dressing room | | | |
| Hold B | Sound on or off | Sound on or off | Sound on or off | Sound on or off |

The robot comes back by itself after 30 seconds in the list, or 90 seconds in a thread.

Shake the board to make the robot dizzy.

## Dressing room

You can pick the hat and the color yourself. Hold A on the robot screen. The robot stands still and wears each choice at once. Press C to save.

- A goes through the hats. The first choice is Auto: the hat and the color follow the day and the feasts.
- B goes through 10 colors. On Auto, B keeps the hat of today and changes its color.
- A saved outfit stays until you change it, also on a feast day and after a restart. It is in `~/.config/wanderbit/outfit`.
- With no button for 30 seconds, the room closes and nothing is saved.

![Eight outfits in the dressing room, by day and by night](docs/dressing.png)

## How it works

`mac/status.py` reads the T3 Code database on the same Mac, read-only. It draws the text as small PNG pictures, because macOS sets the marks of a Thai title correctly, and sends them over USB with the name of a mood. The board draws and moves the robot itself, about 30 times a second.

The scene is pixel art on a grid of 160x70 dots. Each dot is 2x2 pixels on the screen, and there are 16 colors at a time. Five of them follow the height of the sun, and change about every two minutes at dawn and dusk. The robot stretches in whole dots, so the grid holds while it moves. The text is a pixel font with finer dots, so it is easy to read. A Thai title uses a macOS font.

Every mood in `firmware/src/scene.h` sets a target pose, and the drawn pose follows it. The height is a spring. That is why the robot squashes, stretches, and folds its laptop before it celebrates.

If the Mac is silent for 30 seconds, the board says that its data is old.

## Run it

You need a Mac, [uv](https://docs.astral.sh/uv/), and an M5Stack Gray on USB. If macOS asks to allow the accessory, click Allow.

```sh
uvx --from platformio --with pip pio run -d firmware -t upload
mac/start.sh
```

`start.sh` runs until you log out. To stop it, use `launchctl remove wanderbit`. The log is `~/Library/Logs/wanderbit.log`.

Flashing replaces what is on the board. `tools/backup.py` saves the old content first.

Change the websites (`SITES`), the volume (`VOLUME`), the place of the sun (`PLACE`), the hats (`WEEK`, `FEASTS`, `MOON`), and the time until the screen dims (`DIM_AFTER`) at the top of `mac/status.py`.

## Work on the animation

You do not need a board. `tools/film.py` runs the same `scene.h` on a Mac and draws the pictures above. It needs clang++ and ffmpeg. `tools/shots.py` then checks every mood on the real board.

## Limits

- Chinese New Year and Loy Krathong follow the moon, so `MOON` has a date for each year. It has 2027 and 2028.
- The light follows the sun, not the weather. The moon has a simple path and always the same shape.
- The T3 Code tables are private to that app, so an update can break the reader. The screen then shows a red cross and the error.
- The token count comes from the file behind T3 Code's usage page, and T3 Code decides when to update it. When the count is more than 30 minutes old, the numbers turn pale. After midnight there is no count until T3 Code updates the file.
- The bar needs the address of a CLIProxyAPI hub in `~/.config/wanderbit/hub-url`, and `CLIPROXY_MGMT_KEY=...` in `~/.config/home-server/cliproxy.env` (`HUB_KEY` in `mac/status.py`). Without them there is no bar. To set the order, write one line for each account in `~/.config/wanderbit/accounts`: the email, and `big` for a large plan, such as `me@example.com big`. The order of the lines is the order on the screen. This is an admin key: the script sends it only to the hub, every 5 minutes, and never to the log or the board. Set the file to mode `600`. macOS can block a script under launchd from an address on your local network (`No route to host`). A Tailscale address works, and it encrypts the key on the way.
- The limits come from an address that Anthropic does not document, so it can change.
- It only sees threads on the Mac it is plugged in to.
- The sentence about a thread is its last line that starts with `EN:`. Without one, it is the start of the last reply. To get one, tell your agents to end each reply with `EN: <one sentence>`.
- The job is a guess. It comes from the names of the tools and files, and from the first word of the description of a command, in English. The rules are `step()` and `job()` in `mac/status.py`.
- A question counts only when it is the last line of the reply.

## Next

The plan for a work timer, meditation, computer load, wireless use, and a small game is in [specs/companion-modes/spec.md](specs/companion-modes/spec.md).

## Credits

- The two tunes and the rule that finds a question come from [tiny-pal](https://github.com/pengpal/tiny-pal), MIT, Copyright (c) 2026 pengpal.
- The blink and gaze timing follows [m5stack-avatar](https://github.com/stack-chan/m5stack-avatar), MIT, Copyright (c) Shinya Ishikawa.
- Ideas, with no code or art taken: the garden from [Rusty's Retirement](https://store.steampowered.com/app/2666510/Rustys_Retirement/) and [AgentPet](https://github.com/ntd4996/agentpet), a motion of its own for subagents from [clawd-on-desk](https://github.com/rullerzhou-afk/clawd-on-desk), and the visitor from Neko Atsume.
- The font is [Jersey 20](https://fonts.google.com/specimen/Jersey+20), SIL Open Font License 1.1. The license is in `mac/fonts/`.

MIT license.
