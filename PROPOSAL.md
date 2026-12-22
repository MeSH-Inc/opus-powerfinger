# Rebuild proposal

Status: accepted by the owner on 2026-12-22. Build from [SPEC.md](SPEC.md). This file records why.

## Recommendation

Build one product: a small wired puck that slides under a finger or hand, plugged into a base that stays still.
The base takes standard 3.5 mm accessibility switches, so the person can click with whatever part of the body works best.
The old ring and pen become printed tops for the same puck.

![Layout](layout.svg)

## Why the first version stalled

The old repo has ten circuit board projects and about 225,000 words of documentation.
Its physical test records are all marked `not-run`, and its current boards are on hold. I found no record of a working device.

Three choices caused most of the trouble:

| Old choice | What it led to | New choice |
| --- | --- | --- |
| Put the battery, radio and sensor on a fingertip | About 10 mm of height for everything, a tippy shape, and separate battery, radio and fit problems | Only the sensor and one switch move |
| Cap fitted parts at $15 for the ring | No charger, a battery that must be removed to charge, a sensor with no accepted quote, and custom contacts that fail at ±0.10 mm | Budget what one person really pays |
| Ring, pen, puck, hub and test fixture together | Five things to finish before learning anything | One device, tested first |

The old research also argues against a ring as the first product.
It rates people with C5 spinal injuries as unlikely to be able to use it, C6 as marginal, and warns against rigid rings on inflamed joints.

## Who it is for

Someone who can slide a finger or hand a few centimetres, but can't comfortably grip a mouse or press its buttons.
They use it at a desk or a wheelchair tray.

It is not for people with no reliable hand or arm movement, for use in the air, or for clear glass without a mat.

How it is used:

- **Move:** rest a finger, knuckle or hand on the puck and slide. At the top speed setting, 2 cm covers the width of a 1080p screen.
- **Click:** press a switch placed anywhere, press the puck, or hold still. Clicking with the puck can be turned off, for a hand that rests heavily on it.
- **Drag:** hold the switch. With the base's Drag lock switch on, holding for one second keeps the button down until the next press.
- **Scroll:** hold switch 2 and slide.
- **Adjust:** turn a dial or move one of the two slide switches on the base. There is no app, account, driver or pairing.

## Hardware

| Part | Choice | Reason |
| --- | --- | --- |
| Puck | 38 mm wide, 13 mm high, 20 g or less | About a quarter of the volume of Microsoft's 57 × 57 × 21 mm, 44 g mouse |
| Sensor | PixArt PMW3610 with its LM18 lens, on its own small board | Sold in the US today, and Zephyr already has a driver. A separate board lets us change sensor without redoing the rest |
| Puck switch | 0.5 N or less, pressed by the whole top | The old research puts reliable C6 use at about this force |
| Cable | Thin and soft, anchored at the base | No charging, no pairing, and the puck can't be lost off a tray |
| Controller | Raspberry Pi Pico, in the base | $4, widely stocked, and its size doesn't matter there. The sensor needs one extra resistor to share its data wire |
| Base | Two 3.5 mm jacks, three large dials, two slide switches, USB | Switch cables pull on the base and not on the puck |

The height adds up on paper: 2.4 mm from desk to lens, 7.0 mm of lens and sensor, then 2.8 mm for the gap, travel and cap, or 12.2 mm in total.
The 7.0 mm comes from a third-party CAD reference, so measure a real part first.

For the same slightly off-centre press, the wider, lower puck should resist tipping about five times better than the old ring and nearly three times better than the old puck.
That is a geometry estimate.

Leaving out the battery and our own radio also removes the lithium safety work and the radio certification work.
Wireless can come later, once the shape is proven.

## Price

| | Old | Proposed |
| --- | --- | --- |
| Rule | $15 ring, $25 others, fitted parts only | Total cash for one person to build one |
| First test unit | None built | About $66, using a ready-made $25 sensor board |
| Repeatable unit | $14.32 fitted, but $23.35 to buy | About $45 in parts, which is right at the $45 limit |
| Sold assembled | Not set | $99 as a starting guess |

The new figures exclude shipping, tax and tools. Only the controller, sensor and jack prices come from listings. The rest are my estimates.

What people can buy now:

| Product | Price | What it leaves out |
| --- | ---: | --- |
| Microsoft Adaptive Mouse | $69.99 | No switch jacks. Those need the $99.99 Hub, which was out of stock when checked. First-time setup needs Windows |
| AbleNet BIGtrack 2 | $85–100 | A large stationary trackball |
| AMAneo USB | $265 | Tremor filter and adapter only. You supply the mouse |
| Pretorian Orbitrack | £187 before VAT | Touch ring that steers the cursor. Nothing slides |

Each feature here already exists somewhere. I didn't find one product that combines a very small, light puck with switch jacks and built-in steadying.
This was a short search, so treat the gap as likely and not proven.

## What a clean rebuild means here

- **Carried over:** the user need, published research, measured facts about parts, and the list of what went wrong.
- **Left behind:** all code, schematics, boards, CAD, identifiers and documentation text.
- **What I have read:** the old documents and one parts list, which describe its circuit and firmware behaviour. I have not opened its source code, schematics or CAD files.
- **How to keep it clean:** turn this proposal into a one-page spec, then build in a fresh session that sees only the spec.
- **Licences:** keep the same three, which are CERN-OHL-S for hardware, MIT for our software and CC BY-SA for documents. Zephyr itself is Apache 2.0.

A clean rebuild does not avoid patents. The old notes list US8648805, "Fingertip mouse and base", as the closest match.
Have a patent attorney check it before selling anything.

## Order of work

1. **Software on the computer.** Write the motion, steadying, click and drag logic with tests that need no hardware.
2. **One test unit.** Use the ready-made boards and a printed shell of about 46 mm. It must track, click, drag and scroll on a real computer.
3. **Five people.** Each compares it with what they use now, on the same tasks. **Stop if fewer than three would choose to keep it.**
4. **Our own boards.** Draw the 38 mm version only after step 3 passes.

Two rules stop a repeat of last time:

- No circuit board or CAD for anything beyond the current step.
- A number counts as proven only when it has been measured on a real part.

## What could sink it

| Risk | How we find out |
| --- | --- |
| Cable pull annoys people with weak hands | Measure it in step 2. The limit is 0.1 N. If it fails, try a softer cable, then wireless |
| The puck is too small. One reviewer said Microsoft's larger mouse slips while clicking | Step 3, with the dish, the loop and an outside switch |
| Sensor supply is thin. The US seller had 85 loose sensors and LCSC had none | Get a distributor quote before step 4. The PAW3222 is the backup |
| An ordinary mouse with a separate switch works just as well | Include it in step 3. If it wins, ship only the base as a switch and steadying box |

## Sources

Checked 2026-12-22.

- Old repo: `hardware/compact/README.md`, `SOURCING.md`, `MECHANICAL.md`, `BRINGUP.md`, `docs/ACCESSIBILITY-RESEARCH.md`, `docs/IP-STRATEGY.md`, and both `COUPON-RESULTS.md` files
- [Microsoft Adaptive Mouse](https://www.microsoft.com/en-us/d/microsoft-adaptive-mouse/8pjx197lnqd7), [dimensions and setup](https://news.microsoft.com/wp-content/uploads/prod/sites/646/2022/10/Microsoft-Adaptive-Accessories-Fact-Sheet.pdf), [The Verge review](https://www.theverge.com/23567447/microsoft-adaptive-mouse-hub-button)
- BIGtrack at [Infogrip](https://www.infogrip.com/bigtrack-trackball.html) and [Adaptive Tech Solutions](https://www.adaptivetechsolutions.com/bigtrack-2-ball-mouse/)
- [AMAneo USB](https://specialedtechcenter.com/product/amaneo-usb-anti-tremor-mouse-adapter-with-mouse), [Orbitrack](https://www.fledglings.org.uk/products/orbitrack)
- PMW3610: [datasheet](https://www.epsglobal.com/Media-Library/EPSGlobal/Products/files/pixart/PMW3610DM-SUDU.pdf?ext=.pdf), [loose sensor](https://randware.us/products/pixart-pmw3610-optical-mouse-sensor-ic), [ready-made board](https://trentrand.com/store/p/pmw3610), [CAD reference](https://makerworld.com/en/models/3440415-pmw3610-lm18-lsi-cad-reference), [LCSC](https://www.lcsc.com/product-detail/C42442560.html), [Zephyr driver](https://docs.zephyrproject.org/latest/build/dts/api/bindings/input/pixart,pmw3610.html)
- [PAW3222](https://www.pixart.com/products-detail/16/PAW3222LU-TJDU), [Raspberry Pi Pico](https://www.adafruit.com/product/4864), [3.5 mm jack](https://www.adafruit.com/product/4361)
