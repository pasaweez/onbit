# Companion modes

Status: saved for later (owner, 2026-12-28). Nothing here is built.

## What the owner asked for

> นอกจากแจ้งเตือน agent แล้ว ผมอยากให้มี feature อื่นเช่นจับเวลาทำงานนั่งสมาธิ ดู load คอม บลาๆอื่นๆอาจจะมี mini game ด้วยทำเพื่อไว้ว่าจะมีแบต ใช้แบบไร้สายเดินถือไปที่อื่นห้องอื่นๆ

The reference is the Divoom FlowToo.

## The main change

Today the Mac decides everything and the board is a screen. To work in another room, the timers and the game must run on the board. Agent status stays an extra that comes when the Mac is in reach.

## Round 1: on the USB cable, nothing to buy

- A menu with buttons A, B, and C.
- Work timer. The robot works beside you, and a sound plays at the end. Proposed: 25 minutes.
- Meditation. The robot breathes at a slow pace, with a bell at the start and the end. Agent sounds are off. Proposed: 10 minutes.
- Computer load: CPU, memory, and disk of the Mac. CPU and memory are done, on the top line.

Use round 1 for about a week before you buy a battery, to see which modes get used.

## Round 2: wireless

- The original battery was swollen and is out. Its size is 110 or 150 mAh, by production date.
- Estimate at 60 to 100 mA, without Wi-Fi: 1 to 2.5 hours on the small battery, 5 to 8 hours on 500 mAh. Not measured on this board. Wi-Fi makes it shorter.
- Candidate: M5GO/FIRE Battery Bottom, first version (A014), 500 mAh. The shop says it fits the Core range but does not name the Gray. Ask the shop first.
- Thread names go over the network, so the link needs encryption and pairing.

## Round 3: one mini game

One button: the robot jumps over bugs.

## Not planned

Sleep sounds and music. The FlowToo has a 10 W speaker, and the board has a very small one.

## Open questions

- Are 25 and 10 minutes right?
- Which modes does the owner use each day?

## Sources, 2026-12-28

Read from search results. The pages were not opened.

- FlowToo: https://divoom.com/blogs/product-compare/divoom-flowtoo-review-bedside-sleep-clock (60+ clock faces, 90+ sleep sounds, alarm, Pomodoro, 10 W speaker; no game was mentioned)
- Current use, a forum measurement with no model named: https://community.m5stack.com/topic/163/power-consumption
- Battery size: https://docs.m5stack.com/en/core/Basic
- Battery bottom: https://shop.m5stack.com/products/m5go-fire-battery-bottom
