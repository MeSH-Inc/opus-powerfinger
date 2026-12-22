# PowerFinger spec

A small wired puck that slides under a finger or hand, plugged into a base that stays still.
It is for people who can slide a hand a few centimetres but can't comfortably grip a mouse or press its buttons.
The computer sees an ordinary USB mouse. There is no app, driver, pairing or battery.

This is the only document to build from. If something is missing or contradictory, change this file first.

## Controls

| Control | Where | What it does |
| --- | --- | --- |
| Puck | Moves on the desk | Moves the pointer. Pressing its top is a left click |
| Switch 1 | 3.5 mm jack on the base | Left click, the same as pressing the puck |
| Switch 2 | 3.5 mm jack on the base | Right-click, or hold and slide to scroll |
| Speed, Steady, Hold still | Three dials on the base | See below |
| Drag lock | Slide switch on the base | Lets a person drag without holding a switch |
| Light | On the base | On while a drag is locked. Blinks when the sensor fails |

All switches are normally open.

## Behaviour

Distances are millimetres on the desk, measured after steadying. The sensor gives 3,200 counts per inch.
"Off" on a dial means the lowest 5% of its travel.

**Still distance (S)** is used throughout. It is 1 mm with Steady off, rising evenly to 3 mm at full.

1. **Move.** Pointer counts are sensor counts × gain. Gain runs from 0.1 to 1.0 as `0.1 × 10^dial`. Fractions carry over, so slow movement is never lost. No acceleration.
2. **Steady.** Off passes movement through unchanged. At full, a 6 Hz shake is cut by at least 75%, a 0.5 Hz movement keeps at least 90% of its size, and lag is at most 120 ms. The pointer still ends up where it would have without steadying.
3. **Click.** The left button is down while the puck or switch 1 is down. A press counts after 8 ms closed and a release after 20 ms open.
4. **Freeze.** Any press freezes the pointer, so clicking can't knock it off target. It unfreezes once the puck is more than S from where it was pressed, or 300 ms after release. Movement during the freeze is thrown away.
5. **Drag.** Hold and slide. With Drag lock on, holding for 1 s keeps the button down after release. The next press lets go and does nothing else. Turning Drag lock off also lets go.
6. **Hold still to click.** Off disables it. Above that, the wait runs from 2.0 s down to 0.5 s. It clicks once when the puck has moved more than S since the last click and has then stayed within S of one spot for the wait time. It never clicks at start-up, while a switch is held, or during a scroll or locked drag.
7. **Right-click.** Pressing and releasing switch 2 without moving more than S sends a right-click on release.
8. **Scroll.** Moving more than S while switch 2 is held scrolls instead, one step per 2 mm from that point. Sliding towards you scrolls down. The pointer stays frozen, and no right-click follows.
9. **Overlap.** If a left press and switch 2 overlap, the first one wins. The other is ignored until both are released.

Clicks made by the device itself (6 and 7) hold the button for 50 ms.

**When things go wrong:**

- A switch that is closed at power-up is ignored until it opens.
- If USB disconnects or sleeps, release every button and clear any lock.
- If the sensor fails, switches keep working. Retry the sensor every second.

## Software

- `core/` holds all the behaviour above, in C11. It uses no heap, no hardware or Zephyr headers, and no clock of its own. Each call takes sensor counts, switch states, dial positions, elapsed time, and whether the sensor and USB are working. It returns pointer movement, scroll steps, buttons and the light state.
- It may be called every 1 to 10 ms. Changing the interval may shift results by at most one interval of movement or time.
- `firmware/` connects `core/` to the hardware, using Zephyr and the PMW3610 driver built into it. Nothing about behaviour lives here.
- USB: standard mouse with two buttons, a wheel, 16-bit X and Y, and a 1 ms report interval. With Steady off, movement reaches USB within 20 ms.

## Hardware

| Item | Requirement |
| --- | --- |
| Puck | 38 mm wide, 13 mm high and 20 g at most. The first test unit may be 46 mm wide |
| Puck press | 0.5 N or less, anywhere on the top |
| Cable pull | 0.1 N or less on the puck |
| Sensor height | 2.4 mm from desk to lens, ± 0.2 mm |
| Feet | Four, on a 16 mm radius |
| Tops | Dish and soft open loop first. Both print and swap without tools |
| Cost | $65 to buy everything for the first unit. $45 in parts for a repeat. Both exclude shipping, tax and tools |

**First test unit:** Raspberry Pi Pico, ready-made PMW3610 board with LM18 lens, three 10 kΩ dials.

| Signal | Pico pin |
| --- | --- |
| Sensor clock, chip select, motion | GP18, GP17, GP20 |
| Sensor data | GP16 directly, and GP19 through 4.7 kΩ |
| Puck, switch 1, switch 2, Drag lock | GP2, GP3, GP4, GP5, each to ground |
| Speed, Steady, Hold still | GP26, GP27, GP28 |
| Light | GP25, on the board |

The sensor uses one data wire and Zephyr's driver needs SPI mode 3. The Pico's single-wire driver supports only mode 0.
Use its ordinary SPI hardware in full duplex at 250 kHz, with the resistor joining the two data pins.
This comes from reading the Zephyr 4.4.3 source and has not been tried on hardware, so test it before anything else.
If it fails, use a Seeed XIAO nRF52840.

## Steps

Finish each step before starting the next. Make no circuit board or CAD for a later step.

1. **Core.** `core/` and its tests run on a computer. Every numbered behaviour and failure rule has a test, including the limits. Tests pass with address and undefined-behaviour checks on.
2. **Test unit.** One real unit moves, clicks, drags and scrolls on a computer. Record measured height, weight, press force, cable pull and delay here.
3. **Five people.** Each compares it with what they use now, and with an ordinary mouse plus a separate switch. Stop if fewer than three would keep it.
4. **Our own boards.** Get a sensor quote and a patent check first.

## Licences

Software is MIT. Hardware will be CERN-OHL-S 2.0. Documents are CC BY-SA 4.0.
