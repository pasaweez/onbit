# Vision

This is where OnBit goes in the long run, written on 2026-12-29. It is a direction, not a promise, and it has no dates. Version 1 has only step 1. What works today is in the [README](../README.md#where-it-goes).

**OnBit leaves the desk.** It is a small thing that hangs on you. It shakes when an agent needs you, and you answer with a tap or your voice. You can leave the phone on the table.

## The problem today

The owner carries the laptop from room to room, only to keep the agents going. He wants to read a book in another room and still answer. So a warning is not enough. **OnBit must send the answer.**

## Why not the phone?

A phone does everything, so each look at it can turn into ten minutes. OnBit does one thing: you and your agents. The owner expects more devices like this. Meta showed one in September 2026, the [Muse Charm](https://techcrunch.com/2026/09/23/meta-made-a-tamagotchi-like-wearable-for-its-muse-ai-agent/). That is a sign, not proof that people want one.

## A moment with it

1. You walk away from the desk. An agent asks: "Merge it now?"
2. OnBit shakes. Your mascot holds up the question.
3. You hold a button and say the answer. For a plain yes, you tap.
4. OnBit shows what it understood. You confirm, and the agent goes on.

## Steps to get there

Each step is useful alone. Stop where people stop using it.

| Step | What is new | What must be true first |
|---|---|---|
| 1. Desk | Shows the agents, over USB | This is version 1 |
| 2. Answer | Hold, speak, check, send. Tap for yes | Speech to text on the Mac that works in the user's language, also Thai |
| 3. Around the house | Battery, Wi-Fi, and shaking | Encryption and pairing |
| 4. Anywhere | Works through a phone hotspot | A safe way back to the Mac, and a Mac that is awake |

### Why voice comes before buttons

We counted how the owner answered when a reply in T3 Code ended with a question: 806 answers on 9 days in December 2026.

| Answers | Share |
|---|---|
| 60 characters or fewer | 65% |
| A short yes, 30 characters or fewer | 5% |
| With a link, a path, or code | 1% |

Half of the answers came more than 1.3 minutes after the question. In 87 cases the agent waited for more than 10 minutes.

So most answers are one spoken sentence, and yes and no buttons cover few of them. This is one person, and a simple rule finds the questions, so some counts are wrong. Agents almost never sent a list of choices: 5 times in the whole database.

### Can we send an answer?

- **T3 Code: likely.** Its own apps send messages and answers with an access token. We read the source and did not try it.
- **Plain Claude Code: not known.** A hook can answer a permission prompt. We found no tested way to type into a session.

## The board

The M5Stack Gray cannot do this. It has no microphone and no shaking. The **M5Stack Core2** has the parts that all steps need:

| | [Core2 v1.1](https://docs.m5stack.com/en/core/Core2%20v1.1) | [StickS3](https://docs.m5stack.com/en/core/StickS3) |
|---|---|---|
| Screen | 320x240, the same as the Gray | 135x240, needs a new layout |
| Microphone and speaker | Yes | Yes |
| Shaking | Yes | Not in the specs |
| Touch | Yes | No |
| Battery | 500 mAh | 250 mAh |
| Weight | 45 g | 20 g |

So the second board of version 1 should be the Core2, not the Basic. The Basic is a dead end for this vision. Nobody has tried OnBit on a Core2 yet. Battery time is not measured. At 54 x 54 x 16.5 mm, it is more a thing for a bag than for a key ring.

### Our own board, later

The owner can design a circuit board and print a case. That can make OnBit small enough for a key ring. First carry a Core2: it shows which parts people use, before we pay for a board. The design files of the board and the case will be open, like the code.

## Rules for a thing that can give orders

- **It can be lost.** The Mac can remove it at once. It keeps no keys of other services. The T3 Code token stays on the Mac, because a token that can send messages can also run commands there.
- **It shows before it sends.** A voice order is read back as text, and you confirm it.
- **A tap in a pocket must do nothing.** An answer needs the screen to be awake and two actions.
- **Some orders stay on the Mac.** Deleting data, publishing, and paying are not for a small screen.

## What this changes today

Only two choices, and both are free:

1. Keep the messages to the board apart from the USB cable, so Wi-Fi can carry the same messages later.
2. Give each question from an agent an id and its choices, not only a picture of the text.

Do not build voice, Wi-Fi, or answers before version 1 is out.

## Who is near

Seen in search results on 2026-12-29. We did not open these repos.

- [claude-code-stick](https://github.com/palmdaemon/claude-code-stick): yes and no buttons, and voice, on a StickS3.
- [claude-talkie](https://github.com/tyleree/claude-talkie): push to talk to Claude Code, with speech to text on the Mac.
- [agent-pilot-m5sticks3](https://github.com/Autilos/agent-pilot-m5sticks3): a voice remote for coding agents.

They are remotes. OnBit is a companion with a face that you made. That is our bet, and people have not tested it.

## Not known yet

- How good is speech to text for Thai with English technical words?
- Can a person understand the question on a 2 inch screen? Step 2 must show a short form of it.
- Do people carry a second device after the first week? The cheapest test: the owner carries a Core2 for a week after step 3. Before that, use the T3 Code phone app in another room, and see if the answers are good enough without the laptop.
