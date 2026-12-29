# Wanderbit guide

The [README](../README.md) shows how to start. This page explains what you see on the screen and how to change it.

## The robot

![Twelve screens by day and by night](moods.png)

| When | The robot |
|---|---|
| An agent works | Does the same job as the agent |
| An agent asks a question | Jumps and plays a tune, for 45 seconds at most |
| A job is done | Celebrates for 12 seconds |
| A thread waits for you | Plays with a ball, waters a plant, reads, skips rope, dances, eats a snack, follows a butterfly, or walks. Sometimes it knocks on the glass. |
| A website is down | Smokes |
| Nothing worked for 15 minutes | Sleeps, and the screen gets dark. Work, news, or a dead website turns the light up. A button gives one minute of light. |

When nothing works, a cat visits now and then.

If the Mac is silent for 30 seconds, the board says that its data is old.

### Jobs

The job comes from the last tool calls of the agent. The robot changes its pose only when the work changes.

| The agent | The robot |
|---|---|
| Writes code | Types on a laptop |
| Writes documents | Fills a page |
| Makes pictures | Paints |
| Reads files | Reads a book |
| Uses the web | Looks at a globe |
| Runs commands | Hits a button |
| Uses no tool for a while | Thinks |
| Leads subagents | Speaks through a megaphone |

The rules are `step()` and `job()` in `mac/status.py`.

### More than one session

![One, two, three, four, and six sessions](sessions.gif)

- **One session:** the robot does that job.
- **Two sessions:** it goes from one job to the other.
- **Three or more:** it does each job in turn for 9 seconds. In between, it juggles one window for each session, up to six.
- **Four or more:** it juggles on a ball.

Each subagent is one small helper with a box, up to six.

![A cat visits, then work starts and three helpers carry boxes](garden.gif)

### Garden

The garden shows the agent hours of today. One hour is a flower, and ten hours are a tree. The last flower grows with the part of the hour that is done. The garden starts again at midnight.

An agent hour is like a man-hour. Two agents that work for one hour at the same time are 2 agent hours. Sessions and subagents both count. A session that waits for its subagent counts too.

## Icons

| Icon | Meaning |
|---|---|
| Red bubble | A thread needs your answer |
| Red cross | A thread failed |
| Amber envelope | A reply you did not read yet |
| Pale bubble, or a check in the list | A reply you read |
| Window with a cross | Red: a website is down. Pale: the Mac is offline, or the first check is not done |
| Chip | The CPU of the Mac is busy, on average for 30 seconds. Yellow: 80% or more. Red: 90% or more |
| Memory stick | The memory of the Mac is nearly full. The same colors |
| Large robot | A session that works now |
| Small robot | A subagent that works now |
| Hourglass | Agent hours today |
| Lightning | Tokens today |
| Coin | About what the tokens would cost at API prices, in US dollars |
| Bar at the bottom | What is left of each Claude plan. Amber: 50% or less. Red: 20% or less. Dark: used. Grey: the number is more than 15 minutes old |

The time and the date are always at the top. The chip and the memory stick come up only when the Mac is nearly full. When the robots do not fit, the screen shows a number.

After midnight there is no token count until T3 Code updates its usage file.

## Threads

The ring shows how full the context of a thread is. The ring is full where Claude Code compacts the chat. It is yellow from 75% and red from 90%.

The sentence is the last line of a thread that starts with `EN:`. Without one, it is the start of the last reply. To get one, tell your agents to end each reply with `EN: <one sentence>`.

The robot comes back by itself after 30 seconds in the list, or 90 seconds in a thread.

## Hats

![Fifteen hats: seven for the week and eight for feasts](outfits.png)

Each day of the week has a hat in the Thai color of that day:

| Day | Hat |
|---|---|
| Monday | Yellow helmet |
| Tuesday | Pink bow |
| Wednesday | Green frog |
| Thursday | Orange beanie |
| Friday | Blue headphones |
| Saturday | Purple wizard hat |
| Sunday | Red cap |

The robot also dresses up for Christmas, New Year, Children's Day in Thailand, Chinese New Year, Valentine's Day, Songkran, Halloween, and Loy Krathong.

Chinese New Year and Loy Krathong follow the moon, so `MOON` has a date for each year. It has 2027 and 2028.

### Dressing room

You can pick the hat and the color yourself. Hold A on the robot screen. The robot stands still and wears each choice at once. Press C to save.

- A goes through the hats. The first choice is Auto: the hat and the color follow the day and the feasts.
- B goes through 10 colors. On Auto, B keeps the hat of today and changes its color.
- A saved outfit stays until you change it, also on a feast day and after a restart. It is in `~/.config/wanderbit/outfit`.
- With no button for 30 seconds, the room closes and nothing is saved.

![Eight outfits in the dressing room, by day and by night](dressing.png)

## Light

![One day in Bangkok, 29 December, from 05:30 to 23:00](day.png)

The sky goes from violet to pink, blue, orange, and back. The sun stands as high as it does outside. The Mac calculates this, so it needs no internet.

The light does not follow the weather. The moon has a simple path and always the same shape.

## Settings

Change these at the top of `mac/status.py`, or search for the name. Then run `mac/start.sh` again.

| Name | What it sets |
|---|---|
| `SITES` | The websites to watch |
| `VOLUME` | The volume, 0 to 255 |
| `DIM_AFTER` | The time without work until the screen gets dark, in seconds |
| `PLACE` | The place of the sun, as latitude and longitude |
| `WEEK`, `FEASTS`, `MOON` | The hats and their dates |
| `HUB_KEY` | The file with the key of your CLIProxyAPI hub |

## Show what is left of your Claude plans

The bar at the bottom of the screen needs a [CLIProxyAPI](https://github.com/router-for-me/CLIProxyAPI) hub. Without one, there is no bar. It has one part for each Claude account on the hub. It counts the 5-hour or the weekly limit, whichever has less.

1. Write the address of the hub in `~/.config/wanderbit/hub-url`.
2. Write `CLIPROXY_MGMT_KEY=...` in `~/.config/home-server/cliproxy.env`.
3. Set that file to mode `600`. **This is an admin key.** The script sends it only to the hub, every 5 minutes, and never to the log or the board.
4. To set the order, write one line for each account in `~/.config/wanderbit/accounts`. Write the email, and `big` for a large plan, such as `me@example.com big`. A large plan has a longer part, because 50% of a large plan is more than 80% of a small one.

If the hub refuses the key, the script does not ask again until you restart it.

Two things can go wrong:

- The limits come from an address that Anthropic does not document, so it can change.
- macOS can block a script under launchd from an address on your local network (`No route to host`). A Tailscale address works, and it encrypts the key on the way.

## How the picture is made

The scene is pixel art on a grid of 160x70 dots. Each dot is 2x2 pixels on the screen, and there are 16 colors at a time. Five of them follow the height of the sun, and change about every two minutes at dawn and dusk. The robot stretches in whole dots, so the grid holds while it moves.

The text is a pixel font with finer dots, so it is easy to read. macOS draws the text, because it sets the marks of a Thai title correctly. A Thai title uses a macOS font.

Every mood in `firmware/src/scene.h` sets a target pose, and the drawn pose follows it. The height is a spring. That is why the robot squashes, stretches, and folds its laptop before it celebrates.

`tools/shots.py` checks every mood on the real board. Stop the Mac side first with `launchctl remove wanderbit`.

## Save the old content of the board

`tools/backup.py` copies all 16 MB of the board to a file and checks it:

```sh
uvx --from esptool python tools/backup.py /dev/cu.usbserial-XXXX <folder>
```

The file can hold old Wi-Fi passwords, so keep it private.
