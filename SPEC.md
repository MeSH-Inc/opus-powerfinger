# PowerFinger spec

A small wired puck that slides under a finger or hand, plugged into a base that stays still.
It is for people who can slide a hand a few centimetres but can't comfortably grip a mouse or press its buttons.
The computer sees an ordinary USB mouse. There is no app, driver, pairing or battery.

This is the only document to build from. If something is missing or contradictory, change this file first.

## Controls

| Control | Where | What it does |
| --- | --- | --- |
| Puck | Moves on the desk | Moves the pointer. Pressing its top is a left click, if Puck click is on |
| Switch 1 | 3.5 mm jack on the base | Left click, the same as pressing the puck |
| Switch 2 | 3.5 mm jack on the base | Right-click, or hold and slide to scroll |
| Speed, Steady, Hold still | Three dials on the base | See below |
| Puck click | Slide switch on the base | Turns clicking with the puck on or off. Off suits a hand that rests heavily on it |
| Drag lock | Slide switch on the base | Lets a person drag without holding a switch |
| Light | On the base | On while a drag is locked. Blinks when the sensor fails |

All switches are normally open.

## Behaviour

Distances are millimetres on the desk, measured after steadying. The sensor gives 3,200 counts per inch.
"Off" on the Steady and Hold still dials means the lowest 5% of travel. The rest of the travel runs evenly from nothing to full.
"Switches" means the puck, switch 1 and switch 2. Times start when a press or release counts (rule 3).

**Still distance (S)** is used throughout. It is 1 mm with Steady off, rising evenly to 3 mm at full.

1. **Move.** Pointer counts are sensor counts × gain. Gain runs from 0.1 to 1.0 as `0.1 × 10^dial`. Fractions carry over, so slow movement is never lost. No acceleration.
2. **Steady.** Off passes movement through unchanged. At full, a 6 Hz shake is cut by at least 75%, a 0.5 Hz movement keeps at least 90% of its size, and lag is at most 120 ms. In between, lag rises evenly with the dial. Unless a switch is pressed, the pointer still ends up where it would have without steadying.
3. **Click.** The left button is down while the puck or switch 1 is down. A press counts after 8 ms closed and a release after 20 ms open. With Puck click off, the puck's switch is treated as open, so the hand can rest on it. After Puck click is turned on, the puck must open once before it can click, so a resting hand never clicks by itself.
4. **Freeze.** Any press freezes the pointer, so clicking can't knock it off target. It unfreezes once the puck is more than S from where it was pressed, or 300 ms after release. Movement during the freeze is thrown away, and so is any that steadying was still holding back when the press counted or the 300 ms ran out. Movement is held back from the moment a contact closes. If the contact opens before it counts as a press, that movement is delivered.
5. **Drag.** Hold and slide. Holding for 1 s with Drag lock on keeps the button down after release. The next press of any switch lets go and does nothing else, except freeze the pointer. Turning Drag lock off also lets go, or waits for the release if a switch is still held.
6. **Hold still to click.** Off disables it. Above that, the wait runs from 2.0 s down to 0.5 s. It clicks once when the puck has moved more than S since the last click and has then stayed within S of one spot for the wait time. The spot is where the wait began. Moving more than S from it starts a new wait there. It never clicks at start-up, while a switch is held, or during a scroll or locked drag. After any of these, or after the dial was off, the puck must move more than S again first.
7. **Right-click.** Pressing and releasing switch 2 without moving more than S sends a right-click on release.
8. **Scroll.** Moving more than S while switch 2 is held scrolls instead, one step per 2 mm from that point. Sliding towards you scrolls down, and sideways movement does nothing. The pointer stays frozen, and no right-click follows. After release, the freeze ends as in rule 4, measured from where switch 2 was released.
9. **Overlap.** If a left press and switch 2 overlap, the first one wins, or left if they tie. The other is ignored until both are released. The winner can be pressed again meanwhile.

Clicks made by the device itself (6 and 7) hold the button for 50 ms. The pointer stays still during that time. A new press ends such a click early.

**When things go wrong:**

- A switch that is closed at power-up is treated as open until it opens. Puck click and Drag lock work from the start.
- If USB disconnects or sleeps, release every button, clear any lock and throw movement away. When it comes back, start as at power-up.
- If the program stops for half a second, it restarts, so a button can't stay down.
- If a dial's signal wire comes loose, it reads as the lowest setting. A switch with a loose wire reads as open.
- If the sensor fails, switches keep working, but hold still to click does not until the puck has moved again. Retry the sensor every second. The light blinks once a second, even during a locked drag.

## Software

- `core/` holds all the behaviour above, in C11. It uses no heap, no hardware or Zephyr headers, and no clock of its own. Each call takes sensor counts, switch states, dial positions, elapsed time, and whether the sensor and USB are working. It returns pointer movement, scroll steps, buttons, the light state and when to retry the sensor.
- It may be called every 1 to 10 ms. Calling it less often can make each timed rule run up to one interval later, and a switch change can be noticed one interval later still. Movement can differ by what the puck travels in that time. A press never counts on a single reading.
- `firmware/` connects `core/` to the hardware, using Zephyr. Nothing about behaviour lives here. It has its own small PMW3610 driver, because Zephyr's can't tell when the sensor has failed and can't restart it.
- `make -C firmware test` runs the real firmware file in an emulated Pico, with a pretend sensor and computer. Passing doesn't prove the hardware.
- USB: standard mouse with two buttons, a wheel, 16-bit X and Y, and a 1 ms report interval. With Steady off, movement reaches USB within 20 ms. A click and movement never share a report. If the computer is slow to ask, clicks wait in order and movement adds up.
- The USB number (1209:0001) is one that pid.codes shares for private testing. Get our own before anyone outside the project has a unit.

## Hardware

| Item | Requirement |
| --- | --- |
| Puck | 38 mm wide, 13 mm high and 20 g at most. The first test unit may be 46 mm wide |
| Puck press | 0.5 N or less, anywhere on the top |
| Cable pull | 0.1 N or less on the puck |
| Sensor height | 2.4 mm from desk to lens, ± 0.2 mm |
| Feet | Four, on a 16 mm radius |
| Tops | Dish and soft open loop first. Both print and swap without tools |
| Cost | About $66 to buy everything for the first unit. $45 at most in parts for a repeat. Both exclude shipping, tax and tools |

**First test unit:** Raspberry Pi Pico, ready-made PMW3610 board with LM18 lens, three 10 kΩ dials.

| Signal | Pico pin |
| --- | --- |
| Sensor clock, chip select, data | GP18, GP17, GP16 |
| Puck, switch 1, switch 2 | GP2, GP3, GP4, each to ground |
| Drag lock, Puck click | GP5, GP6, each to ground when on |
| Speed, Steady, Hold still | GP26, GP27, GP28 |
| Light | GP25, on the board |

The puck's cable has six wires: power, ground, sensor clock, chip select, data and the puck's switch.

The sensor sends and receives on one data wire, so the firmware works its three pins directly, in SPI mode 3 at about 170 kHz.
It asks for movement every millisecond, so the sensor's motion pin stays unconnected.
This works in the emulator but has not been tried on hardware, so test it before anything else.
Then check which way the sensor faces, and set the signs at the top of `firmware/src/sensor.c` to match.

## Steps

Finish each step before starting the next. Make no circuit board or CAD for a later step.

1. **Core.** Done. `core/` and its tests run on a computer. Every numbered behaviour and failure rule has a test, including the limits. Tests pass with address and undefined-behaviour checks on.
2. **Test unit.** The firmware is written and tested in the emulator. There is no hardware yet. This step is done when one real unit moves, clicks, drags and scrolls on a computer. Record its measured height, weight, press force, cable pull and delay here.
3. **Five people.** Each compares it with what they use now, and with an ordinary mouse plus a separate switch. Stop if fewer than three would keep it.
4. **Our own boards.** Get a sensor quote and a patent check first.

## Licences

Software is MIT. Hardware will be CERN-OHL-S 2.0. Documents are CC BY-SA 4.0.
