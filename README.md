# PowerFinger

![A shaky orange line leaves a mouse, goes through the PowerFinger box, and comes out as a much calmer blue line that reaches its target.](art/shaky-line.svg)

*Concept animation, at real speed. The shake is simulated, but the line is what PowerFinger's code really does to it. The orange dot is the hand, and the pointer follows about a tenth of a second behind. It plays once, so reload the page to see it again.*

PowerFinger is meant to be a small box that plugs in between any USB mouse and a computer. It steadies the pointer, holds it still during a click, and lets a person click with separate switches. The computer sees an ordinary mouse.

It is for people who can move a mouse, trackball or touchpad, but can't use it comfortably or accurately.

## Where it stands

- There is no hardware yet. The box's behaviour is written, and tested with simulated hands.
- A test page lets anyone try that behaviour with their own mouse.
- Nobody it is meant for has tried it yet, so we don't know whether it helps, or whether something you can already buy does the job. The test page is there to find out.

## Try it

**[Open the test page](https://mesh-inc.github.io/opus-powerfinger/)** in Chrome or Edge, on a computer with a mouse or touchpad. There is nothing to install, and nothing you do there leaves your computer. It has been tried on a Mac, but not yet on Windows or Linux.

**Practise** and **Round with PowerFinger** take over your cursor. Press Esc to get it back.

To build it yourself, you need Clang, Node, and either LLVM's `wasm-ld` or Rust. This makes `build/laptop-test.html`:

```sh
make -C laptop
```

## What's here

| | |
| --- | --- |
| [SPEC.md](SPEC.md) | What to build, and the steps to get there |
| [PROPOSAL.md](PROPOSAL.md) | Why it is designed this way, and what else you can buy |
| [core/](core) | The box's behaviour, in C |
| [laptop/](laptop) | The test page |
| [docs/](docs) | The built copy of it that is online |

[MIT licence](LICENSE)
