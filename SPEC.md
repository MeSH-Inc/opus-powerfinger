# PowerFinger spec

A box that sits between any USB mouse and the computer.
It steadies the pointer, lets a person click with separate switches, and keeps the pointer still while they click.
It is for people who can move some kind of mouse, trackball or touchpad, but can't use it comfortably or accurately.
The computer sees an ordinary USB mouse. There is no app, driver, pairing or battery.

This is the only document to build from. If something is missing or contradictory, change this file first.

## Controls

"Mouse" means whatever pointing device is plugged into the base. Anything that works as an ordinary USB mouse will do, including one with a USB receiver. Bluetooth-only devices won't, and nor will pen tablets and touch panels that send a position instead of a movement.
A keyboard that shares the mouse's receiver does nothing, because the computer sees only a mouse. Plug keyboards straight into the computer.

| Control | Where | What it does |
| --- | --- | --- |
| Mouse | USB socket on the base | Moves the pointer. Its left and right buttons and wheel work if Mouse buttons is on. Its other buttons do nothing yet |
| Switch 1 | 3.5 mm jack | Left click, the same as the mouse's left button |
| Switch 2 | 3.5 mm jack | Right-click, or hold and slide to scroll. The same as the mouse's right button |
| Switch 3 | 3.5 mm jack | Hold to move the hand without moving the pointer |
| Speed, Steady, Hold still | Three dials | See below |
| Mouse buttons | Slide switch | Off ignores the mouse's own buttons and wheel, for a hand that rests heavily on them |
| Drag lock | Slide switch | Lets a person drag without holding a switch |
| Light | On the base | On while a drag is locked. Blinks when no mouse is found |

All switches are normally open and unpowered.

**Never use the switch a person relies on to call for help, to speak, or to control a chair, door or bed.** Before anyone tries PowerFinger, they show that they can call for help without it or the computer, and show it again with it in place.

## Behaviour

Distances are pointer distances: counts sent to the computer, after Speed and Steady. One count is about one pixel if the computer's own pointer acceleration is off, so tell people to turn that off.
"Off" on the Steady and Hold still dials means the lowest 5% of travel. The rest of the travel runs evenly from nothing to full.
"Left" means the mouse's left button or switch 1. "Right" means the mouse's right button or switch 2. Times start when a press or release counts (rule 3).

**Still distance (S)** is 20 counts. When judging whether the pointer has moved more than S, and when scrolling, movement gets extra steadying first. This adds nothing with Steady off, rising evenly to 200 ms of lag at full. It stops a shake from looking like a movement, and doesn't delay the pointer.

1. **Move.** Pointer counts are mouse counts × gain. Gain runs from 0.25 to 4 as `0.25 × 16^dial`, so the middle leaves the mouse's own speed alone. Fractions carry over, so slow movement is never lost. PowerFinger adds no acceleration.
2. **Steady.** Off passes movement through unchanged. At full, a 6 Hz shake is cut by at least 75%, a 0.5 Hz movement keeps at least 90% of its size, and lag is at most 120 ms. In between, lag rises evenly with the dial. Unless something is pressed, the pointer still ends up where it would have without steadying.
3. **Click.** The left button is down while left is pressed. A press counts after 8 ms closed. A release counts after 20 ms open with Steady off, rising evenly to 150 ms at full, so a shaking hand doesn't click several times. With Mouse buttons off, the mouse's buttons are treated as open. After it is turned on, each must open once before it can click.
4. **Freeze.** Any press or release freezes the pointer, so clicking or letting go can't knock it any further. It unfreezes once the pointer would have moved more than S. After a release it also unfreezes by itself after 300 ms. Movement during the freeze is thrown away. Steadying keeps running, and movement it was already holding when the freeze began doesn't count towards S. Movement is held back from the moment a contact starts to close, or starts to open during a drag. If that turns out not to be a press or release, the movement is delivered.
5. **Drag.** Hold left and slide. Holding for 1 s with Drag lock on keeps the button down after release. The next left or right press lets go and does nothing else, except freeze the pointer. Turning Drag lock off also lets go, or waits for the release if left is still pressed.
6. **Hold still to click.** Off disables it. Above that, the wait runs from 2.0 s down to 0.5 s. It clicks once when the pointer has moved and has then stayed within S of one spot for the wait time. The spot is where the wait began. Moving more than S from it starts a new wait there. After a click, the pointer counts as moved once it gets more than S away. Drifting slower than S per wait time never counts. It never clicks at start-up, while the pointer is frozen, while anything is pressed, or during a locked drag. After any of these, or after the dial was off, the pointer must move again first. If left is pressed within 300 ms of such a click, the two make one click.
7. **Right-click.** Pressing and releasing right sends a right-click on release, unless it scrolled.
8. **Scroll.** While right is held, sliding scrolls instead of moving the pointer. The first S of movement is thrown away, as in rule 4. After that it is one step per 40 counts. Sliding towards you scrolls down, and sideways movement does nothing. The mouse's own wheel passes straight through.
9. **Overlap.** If left and right overlap, the first one wins, or left if they tie. The other is ignored until both are released. The winner can be pressed again meanwhile.
10. **Reposition.** While switch 3 is held, movement neither moves the pointer nor scrolls. Buttons carry on, so it works in the middle of a drag or scroll. It doesn't let go of a locked drag. Pressing and releasing it freeze the pointer as in rule 4, and it is not part of rule 9.

Clicks made by the device itself (6 and 7) hold the button for 50 ms, and freeze the pointer as a release does. The pointer stays frozen for at least the 50 ms. A left or right press ends such a click early.

**When things go wrong:**

- A switch or mouse button that is closed at power-up is treated as open until it opens. The slide switches work from the start.
- If the computer disconnects or sleeps, release every button, clear any lock, throw movement away and turn the light off. When it comes back, start as at power-up.
- Pressing a switch or an enabled mouse button asks a sleeping computer to wake, and does nothing else. The computer decides. Linux lets only keyboards wake it, until someone turns that on for the base.
- If the mouse is unplugged or stops answering, let go of its buttons at once. The switches keep working, but hold still to click does not until the pointer has moved again. The light blinks once a second, even during a locked drag. When a mouse comes back, a button already held on it must open once first.
- If a wireless mouse dies with a button down, its receiver stays plugged in and the base can't tell. The button stays down, and the click switches do nothing. Turning Mouse buttons off lets go. If Drag lock was on for a second of that, the drag is locked instead, and the next press lets go.
- If the program stops for half a second, it restarts, so a button can't stay down.
- If a dial's signal wire comes loose, it reads as the lowest setting. A switch with a loose wire reads as open.

**Known limits.** These come from simulated hands, so they are estimates. Sizes in millimetres are for a mouse with 1000 counts per inch and Speed in the middle.

- After a click, a shaking hand can leave the pointer off by up to about twice the wobble the person can already see. Steady cuts a slow shake much less than a fast one: at full, 20% of a 6 Hz shake gets through, but about half of a 3 Hz shake.
- The freeze catches a small slip better with Steady up. With Steady off it catches a slip of 0.5 mm, but not 1 mm. At half it catches 2 mm. So someone who slips but doesn't shake gets little help, unless they accept the lag that Steady adds.
- A joystick that acts as a mouse keeps sending movement while it is pushed over, so the freeze ends by itself. At 289 counts a second, a 300 ms press drags the pointer 63 counts. Let the stick spring back before pressing.
- A slow double-click can land in two places. The pointer is held for 300 ms after a release, which suits a computer's usual double-click speed. At half Steady with a slight shake, two clicks with a 350 ms gap landed together every time, and with a 500 ms gap almost never.
- At full Steady, two clicks with a gap under 150 ms count as one.
- Hold still to click can't really double-click, because the pointer has to move away between clicks. Use a switch or a mouse button.
- Letting go of a drag drops the item where the pointer is, not where steadying would have taken it.
- A hold-still wait near 0.5 s often clicks too early for someone who pauses between corrections. Start near 2 s.

## Software

- `core/` holds all the behaviour above, in C11. It uses no heap, no hardware or operating system headers, and no clock of its own. Each call takes mouse movement, wheel and buttons, switch states, dial positions, elapsed time, and whether the mouse and computer are there. It returns pointer movement, scroll steps, buttons, the light state and when to wake the computer.
- It may be called every 1 to 10 ms. Calling it less often can make each timed rule run up to one interval later, and a press or release can be noticed one interval later still. Movement can differ by what the mouse travels in that time. A press never counts on a single reading.
- The base's program connects `core/` to the hardware. Nothing about behaviour lives there. It can't use Zephyr, whose 4.4.3 release can't read a USB mouse on this chip. Use the Pico SDK with TinyUSB and Pico-PIO-USB.
- It must read each mouse's own report layout. The simple "boot" layout has no wheel.
- To the computer it is a standard mouse with two buttons, a wheel, 16-bit X and Y, and a 1 ms report interval. With Steady off, it adds at most 10 ms of delay to movement. A click and movement never share a report. If the computer is slow to ask, clicks wait in order and movement adds up.
- Get our own USB number before anyone outside the project has a unit. 1209:0001 is shared by pid.codes for private testing only.

**Laptop test**

- `laptop/` is the test for step 2. `make -C laptop` builds one web page, `build/laptop-test.html`, with the real `core/` inside it. It opens in Chrome or Edge on any computer. Nothing is installed. Nothing is sent anywhere, and the page's own rules make the browser block any attempt.
- It is online at https://mesh-inc.github.io/opus-powerfinger/, served from `docs/`. To update it, run `make -C laptop docs`, then commit and push. Do this after any change to `core/` or `laptop/`, so that people try the current rules.
- It only works inside that page. It shows whether the rules suit someone's hand, not whether they would use it all day.
- The page takes over the mouse, reads its movement with the computer's acceleration off, and draws its own pointer. Other browsers may not turn acceleration off, and the page says so. Three keys stand in for the switches. They can be changed to whatever a switch adapter sends.
- The page says what PowerFinger is for and how to do each task. Steady starts at off, because its lag feels like momentum to a steady hand.
- The mouse's wheel skips `core/` here, because the browser has already turned it into pixels. Waiting for whole steps made small turns look dead.
- A steady hand should do better with its own mouse. A pretend shake lets someone with a steady hand feel what Steady does. It is made up, so results that used it are marked and don't count as evidence.
- A round has 23 tasks: 10 clicks, 3 double-clicks, 3 right-clicks, 4 drags and 3 scrolls. The same tasks can be done with the computer's normal pointer. That is how to compare a plain mouse, SteadyMouse or an AMAneo box.
- A double-click counts if the second press comes within 900 ms of the first, and within 5 pixels of it each way. Many Linux programs allow 5 pixels. Computers usually allow 400 or 500 ms, but people who need longer can change that. If it doesn't count, the page says why.
- It measures the time for each task, missed clicks, repeated clicks, dropped items, and how far the pointer slipped during a click. Saved results also have the time between the two presses of a double-click, and how far apart they landed.
- Saved results include every movement and press, so a real hand can be replayed through changed rules. Replaying shows what a rule does to a shake or a slip. It can't show how the person would have reacted. Use a letter for each person, never a name.

**Picture**

- `art/` draws the picture in [README.md](README.md) from what `core/` really does to a made-up shake, at real speed. It plays once, in under five seconds, and stays still for people who ask their computer for less motion. Run `make -C art` after changing a rule. Keep the words "Concept" and "Simulated shake" on it until real people have tried the real thing.

Commit `e2c2e25` has firmware for the earlier puck, with a sensor driver, report queue and an emulated Pico to test in. Reuse from it what the base or puck needs.

## Hardware

**Base**

| Item | Requirement |
| --- | --- |
| Controller | RP2040 with a USB socket for the mouse. The Adafruit 5723 board has one, at $17.50, but was out of stock at Adafruit on 2026-12-22. A Raspberry Pi Pico with a separate socket is the fallback. Some mice may not work with either: HID Remapper, a similar project, says some devices only work with its two-Pico version |
| Jacks | Three, 3.5 mm. Each needs a series resistor and static protection before anyone takes a unit home |
| Dials and slide switches | Can be worked by the edge of a hand, without pinching or twisting. If a part can't, say that a helper sets it |
| Asleep | Draws no more than USB allows, 2.5 mA, and can still notice a switch |
| Cost | About $50 to buy everything for the first unit, without a mouse or switches. Only the controller and jack prices come from listings. Excludes shipping, tax and tools |

**Puck, only if step 5 is reached.** A small, light USB mouse that slides under a finger or hand. These points come from calculation and published studies, not from a real puck:

- A resting finger already presses with about 0.5 N on average, and up to about 0.8 N. Any click on the puck must need more than that. A puck with no click avoids the problem.
- Four feet on a 16 mm radius let a 38 mm puck tip at about 0.3 N. A ring-shaped foot near the edge raises that above 2 N.
- Friction may hold an untouched 20 g puck with as little as 0.02 N, so the cable must pull less than that.

## Steps

Finish each step before starting the next. Make no circuit board or CAD for a later step.

1. **Core.** Done. `core/` and its tests run on a computer. Every numbered behaviour and failure rule has a test, including the limits. Tests pass with address and undefined-behaviour checks on.
2. **Laptop test.** The page is built and tested, and the owner has tried it once. That showed the scroll task was unclear, and it was fixed. It hasn't been tried by anyone it is meant for. Two or three people try it with their own mouse, and with a borrowed touchpad and trackball. Compare it with the computer's own free settings, a second mouse used only as the button, SteadyMouse on Windows, and an AMAneo box if one can be borrowed. Stop if one of those already does the job. Otherwise this step is done when we know which rules and numbers to change, and have changed them.
   - **One round can't show that clicks improved.** If someone slips on 1 click in 10, a device that does nothing seems to halve that 43% of the time over 10 clicks. Over 50 clicks on each of two days, that falls to 4%. Compare that way, with rests, and change which one goes first. These chances come from a simple simulation.
   - **Is S right?** It is 20 counts. A published pen study used 60, and an old patent 35. Hold still, scrolling and the start of a drag share S, so the freeze may need its own distance. Replay the saved results to choose.
   - **Is 300 ms of freeze after a release right?** 500 ms would suit slower double-clicks. The saved double-clicks show how long people take, and whether the pointer moved in between.
   - **Do joysticks need their own rule?** Try a borrowed one.
3. **Base.** One real unit works with at least three different mice on a real computer, one of them wireless. Record its measured delay and sleep current here. Nobody uses it until it passes this test on their type of computer:
   - **Can a button get stuck?** Get a button down, check that the computer says it is down, cause the fault, wait 2 seconds and check again. If it wasn't down first, that try doesn't count. Do each 20 times, and the sleep and restart ones 50 times.
   - **With the mouse's button held:** unplug the mouse, and break one of its data wires. It must let go within 100 ms of the unplug and 200 ms of the break. Both are targets, not measurements. Take out a wireless mouse's battery, and carry it out of range. If it doesn't let go, turning Mouse buttons off must clear it every time.
   - **With switch 1 held:** pull out its plug.
   - **With a drag locked:** put the computer to sleep, restart it, stop the base's program, and unplug the base. After unplugging it, use another mouse to check that nothing is still being dragged. A drag is meant to stay locked when only the mouse is unplugged.
   - **With nothing held:** plug and unplug each mouse 20 times. The base must not restart, and the switches must keep working.
   - On Linux, `evtest --query` says whether a button is down. Linux lets go of buttons itself when it sleeps, so move the mouse after waking before checking. If the computer cuts power to the base as it sleeps or restarts, that try proves nothing.
4. **Longer trial.** At least five people each compare the base with their best alternative, over several sessions. Then lend it for two weeks and record how much it is used. Judge each person separately. Check that they notice when a drag is locked, because they look at the screen and not at the base. If they miss the light, add a tone. Go on if some people clearly do better with it and keep using it.
5. **Puck.** Only if step 4 finds people who need the base but have no mouse, trackball or touchpad they can move. Before a puck, try an ordinary small mouse beside an open, padded holder that carries the forearm. That may be enough for someone who can slide their arm but can't grip. Numb skin under load is the main danger, so a clinician agrees first.
6. **Our own boards.** Get a patent check first.

## Licences

Software is MIT. Hardware will be CERN-OHL-S 2.0. Documents are CC BY-SA 4.0.
