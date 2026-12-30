# Rebuild proposal

Build from [SPEC.md](SPEC.md). This file records why.

The owner accepted a puck-first design on 2026-12-22, and changed it to base first the same day, after an audit.

## Recommendation

Build one product: a box that sits between any USB mouse and the computer.
It steadies the pointer, takes standard 3.5 mm accessibility switches for clicking, and keeps the pointer still while the person clicks.
A small puck may follow, as one more mouse that plugs into it.

![Layout](layout.svg)

## Why the base comes first

- **It helps more people sooner.** Many people can already move some mouse, trackball or touchpad, but can't click or aim well with it.
- **It can be tested without hardware.** Its behaviour can run on a laptop, with the person's own mouse.
- **The puck had to succeed at everything at once.** The audit found that a resting finger could click it, a press near the edge would tip it, and its cable could drag it.
- **It doesn't depend on one sensor.** The puck needed a part with thin supply.

The audit also found click rules that were wrong for the people they were meant for. The main ones:

| Old rule | What went wrong | New rule |
| --- | --- | --- |
| Distances were millimetres on the desk | 1 mm could be 126 pixels, so hold still clicked while the hand was moving | Distances are pointer distances |
| A click restarted the steadying | Shake moved the pointer, or turned clicks into drags | Steadying keeps running |
| Only pressing froze the pointer | Letting go of a drag could knock the item | Letting go freezes it too |
| A small slip cancelled a right-click | The press did nothing | It right-clicks unless it scrolled |
| Lifting the puck was the only way to reposition | People who can't grip can't lift | Switch 3 holds the pointer while the hand moves |

## Why the first version stalled

The old repo has ten circuit board projects and about 225,000 words of documentation.
Its physical test records are all marked `not-run`, and its current boards are on hold. I found no record of a working device.

Three choices caused most of the trouble:

- It put the battery, radio and sensor on a fingertip, which left about 10 mm of height for everything.
- It capped the ring's parts at $15, which led to no charger, a sensor with no accepted quote, and contacts that failed at ±0.10 mm.
- It designed a ring, pen, puck, hub and test fixture together, so five things had to be finished before learning anything.

The old research also argues against a ring as the first product.
It rates people with C5 spinal injuries as unlikely to be able to use it, C6 as marginal, and warns against rigid rings on inflamed joints.

## Who it is for

Someone who can move a mouse, trackball or touchpad somehow, but whose hand shakes, or who can't press its buttons without moving it.
It is not for people with no reliable hand or arm movement.

## What people can buy now

| Product | Price | What it does | What it leaves out |
| --- | ---: | --- | --- |
| AMAneo MX | £249 before VAT | Box for any mouse: tremor filter, two mouse sockets, eight switch jacks, Bluetooth. Its head mouse profile has a switch that stops movement | Works by choosing a profile. The page doesn't say whether filtering and switches work together |
| AMAneo USB | $265 | Box for any mouse: tremor filter, two switch jacks, hold still to click, pointer stops while clicking, adjustable button delay | Discontinued by its maker, but still listed by one shop |
| HID Remapper | Open source, $17.50 board | Box that remaps any mouse. One version has switch jacks | Set up from a web page. I found no ready-made tremor or click-freeze setting, though its custom programs might manage it |
| SteadyMouse 2 | $43 | Windows program: tremor filter, ignores accidental clicks | Windows only. No switch jacks |
| Pretorian n-ABLER Pro | Not checked | Joystick with tremor filter, hold still to click and drag lock, no driver | You use its joystick, not your own mouse |
| Pretorian Orbitrack | £187 before VAT | Touch ring with two switch jacks and drag lock | You use its ring, not your own mouse |
| AbleNet BIGtrack 2 | $85–100 | Large trackball with switch access | No steadying listed |

**The AMAneo boxes already do most of what the base does.** An earlier version of this file missed that.
What could still set the base apart:

- **Price.** About $50 to build, against about £250.
- **Click rules.** Protecting both the press and the release, and joining up shaky presses. I found no maker describing these, but haven't tried their products. Repositioning by switch isn't new, because the AMAneo MX has a movement stop in its head mouse profile.
- **Dials instead of a menu or an app.**
- **Open source,** so a therapist or volunteer can change or repair it.

None of these is proven to matter. Compare against SteadyMouse in step 2, and borrow an AMAneo if possible. If one of them already suits people, recommend it and stop.

**Does holding the pointer still help?** A 2008 trial of a similar method, Steady Clicks, had 11 people with motor impairments. Five needed clearly fewer attempts, and nine preferred it. Two slipped further than before. It also ignored clicks made while the mouse was moving fast, which PowerFinger doesn't do. So it supports trying this, but doesn't predict the result.

## Order of work

SPEC.md has the steps. Two rules stop a repeat of last time:

- No circuit board or CAD for anything beyond the current step.
- A number counts as proven only when it has been measured on a real part.

"Three of five would keep it" is no longer the test. If half of all users would keep it, five people give that answer half the time.
Several sessions, a two-week loan and judging each person separately say more.

## Other versions considered

| Version | Decision |
| --- | --- |
| Push from a sprung centre, so the pointer keeps moving | Worth a trial with a borrowed joystick, for very short reach plus shake. My simulation favours it. Older studies found joysticks slower and less accurate, though mostly not with these users |
| Touchpad or trackball plus switches | Not a rival. Both plug into the base. Try them in step 2 |
| Ordinary mouse beside a padded holder that carries the forearm | Try it before a puck, in step 5. It is for someone who can slide their arm but can't grip |
| Build on HID Remapper | No. Another design for this box did, and needed nine patches, mostly so that buttons always let go. `core/` already has rules for that |
| Small pad that maps to the whole screen | Skip. It needs the same fine precision |
| Wireless | Wait until a cable proves to be a problem |

## What could sink it

| Risk | How we find out |
| --- | --- |
| AMAneo or SteadyMouse already does the job | Step 2. If so, stop |
| The simulated hands were wrong | Step 2, with real ones |
| Some mice don't work through the base | Step 3, with at least three different ones |
| It goes unused after the first week | Step 4, by recording use |

## What a clean rebuild means here

- **Carried over:** the user need, published research, measured facts about parts, and the list of what went wrong.
- **Left behind:** all code, schematics, boards, CAD, identifiers and documentation text.
- **What I have read:** the old documents and one parts list, which describe its circuit and firmware behaviour. I have not opened its source code, schematics or CAD files.
- **One later exception.** On 2026-12-29 the owner asked me to read a branch of the old repo, where a separate session had designed a similar box. I read its documents and not its code. The main findings were checked against `core/` or their sources, and rewritten here. Nothing was copied.
- **HID Remapper:** I have read its manual and hardware page, and not its code. Its software is MIT and its hardware CC BY 4.0, so we could reuse parts with credit.
- **Licences:** keep the same three, which are CERN-OHL-S for hardware, MIT for our software and CC BY-SA for documents.

A clean rebuild does not avoid patents. The old notes list US8648805, "Fingertip mouse and base", as the closest match to the puck.
US8704766 is very close to rule 4. It describes a box between a mouse and a computer that holds the pointer still during a click, until it has moved a set distance.
Google Patents lists both as expired for unpaid fees. That is not legal advice, and other patents may apply.
Have a patent attorney check the base, and the puck if we build it, before selling anything.

## Sources

Checked 2026-12-22, except where a later date is given.

- Old repo: `hardware/compact/README.md`, `SOURCING.md`, `MECHANICAL.md`, `BRINGUP.md`, `docs/ACCESSIBILITY-RESEARCH.md`, `docs/IP-STRATEGY.md`, and both `COUPON-RESULTS.md` files
- AMAneo MX: [maker](https://www.csslabs.de/cms20/en/amaneomx-the-smart-assistive-hub/), [UK shop](https://www.inclusive.com/products/amaneo-mx)
- AMAneo USB: [maker](https://www.csslabs.de/cms20/en/amaneo-mouse-adapter/amaneo-usb/), [US shop](https://specialedtechcenter.com/product/amaneo-usb-anti-tremor-mouse-adapter-with-mouse)
- AMAneo, checked 2026-12-29: the maker's MX page above, for the movement stop, and the [USB manual](https://brussels.autonomia.org/pdf/docs/1005/AMAneo-USB_DE-EN-EU-_V2-0.pdf)
- Checked 2026-12-29: [Steady Clicks trial](https://doi.org/10.1080/17483100701273128) (summary only), [pen study with a 60-pixel limit](https://www.cs.ubc.ca/labs/edapt/papers/moffatt2010.pdf), [US8704766](https://patents.google.com/patent/US8704766B1/en), [US8648805](https://patents.google.com/patent/US8648805B2/en), [HID Remapper's hardware page](https://github.com/jfedor2/hid-remapper/blob/master/HARDWARE.md), [Linux's rule for waking](https://github.com/torvalds/linux/blob/master/drivers/hid/usbhid/hid-core.c)
- [HID Remapper](https://www.remapper.org/manual/), [Adafruit 5723 board](https://www.adafruit.com/product/5723)
- [SteadyMouse](https://www.steadymouse.com/purchase/), [n-ABLER Pro](https://www.pretorianuk.com/n-abler-pro-joystick), [Orbitrack](https://www.fledglings.org.uk/products/orbitrack)
- BIGtrack at [Infogrip](https://www.infogrip.com/bigtrack-trackball.html) and [Adaptive Tech Solutions](https://www.adaptivetechsolutions.com/bigtrack-2-ball-mouse/)
- [Resting finger weight, Rose 1991](https://www.tifaq.org/keyboards/abstracts.html)
- [Mouse and joystick compared, Card, English and Burr](https://bitsavers.trailing-edge.com/pdf/xerox/parc/techReports/SSL-77-1_Evaluation_of_Mouse_Rate-Controlled_Isometric_Joystick_Step_Keys_and_Text_Keys_for_Text_Selection_on_a_CRT.pdf)
- [3.5 mm jack](https://www.adafruit.com/product/4361)
