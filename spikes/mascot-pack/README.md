# Can a text model make a mascot from one sentence?

**Yes, on the simulator.** Not tested on the board.

![Three mascots in five scenes](mascots.png)

## What we did

1. We gave one Claude Sonnet run the format below and three wishes. It could not see the repo or any picture.
2. It wrote each file once, with no fixes.
3. `render.py` put each file into the real `scene.h` and drew five scenes: idle, coding, asking, sleeping, and a Santa hat.

| Wish | Result |
|---|---|
| an orange cat with pointy ears and a cream belly face | Clear |
| a shy white ghost with pink cheeks | Works. The shape looks like a cloud |
| a small cactus in a clay pot with a flower on its head | Clear |

All three files had 16 rows of 16 letters and no unknown letters.

## The format

A file has a name, seven colors, and 16 rows of 16 letters. See [packs/cat.json](packs/cat.json).

The program moves the eyes, mouth, arms, and feet, so they have fixed places. The mascot can change its shape above the face, its colors, and small marks. It cannot be tall, thin, or without arms and feet.

## What we learned

- **Colors need their own slots.** The scene has 16 colors, and the robot shares amber with the sun. `Dots.at` already keeps one byte for each dot, so it has room for more colors. The 4-bit canvas `stage` does not. The spike changes only the simulator. The board needs another way to push the picture, and we did not measure its speed.
- **Hats sit at one height.** Ears and flowers stick out behind a hat. The cat with a hat looks fine. The hat covers part of the cactus flower.
- **The sleep cap covers one ear.**
