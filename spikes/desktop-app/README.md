# Can the robot live on the Mac screen?

**Yes.** A small Swift app draws the robot with the same `scene.h` as the board.

![Walking, working, asking, happy, and standing](poses.png)

## Try it

```sh
spikes/desktop-app/build.sh
open scratch/desktop-app/Bit.app
```

You need the Xcode command line tools. The robot walks along the bottom of the screen. Click it, and it dances. The icon in the menu bar shows your Claude Code sessions, sends the robot past the right edge, and quits.

## What we saw

One Mac with macOS 27, 2026-12-29.

| Question | Result |
|---|---|
| Does it use the drawing code of the board? | Yes, `scene.h` has no change |
| Does it need a permission? | No |
| How large is the app? | 124 KB |
| How much CPU? | About 3% of one core at 20 frames a second |
| Does it leave the screen and come back? | Yes |

## Not done

- The board does not take the robot when it leaves the screen.
- With a second screen on the right, it still stops at the edge of the main one.
- It reads only `claude agents --json`, not T3 Code. T3 Code sessions that run Claude are in that list too.
