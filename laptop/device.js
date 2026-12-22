// SPDX-License-Identifier: MIT
// A pretend base: feeds timed input to the real core/ and returns what the
// computer would see. It knows nothing about the page.

const BITS = {
  mouseLeft: 1,
  mouseRight: 2,
  switch1: 4,
  switch2: 8,
  switch3: 16,
  mouseButtons: 32,
  dragLock: 64,
  computer: 128,
};
const DIAL_MAX = 65535;
const STEP_PIXELS = 100; // how far a computer usually scrolls for one step
const SHAKE_MAX = 40; // the biggest pretend shake, in counts each way

// JavaScript's Math.max and Math.min pass on "not a number". C's don't.
const MATH = {
  expf: Math.exp,
  expm1f: Math.expm1,
  powf: Math.pow,
  fmodf: (x, y) => x % y,
  fmaxf: (x, y) => (Number.isNaN(x) ? y : Number.isNaN(y) ? x : Math.max(x, y)),
  fminf: (x, y) => (Number.isNaN(x) ? y : Number.isNaN(y) ? x : Math.min(x, y)),
};

export async function loadCore(bytes) {
  const { instance } = await WebAssembly.instantiate(bytes, { env: MATH });
  const { memory, reset, step } = instance.exports;
  return {
    reset,
    step(...input) {
      return new Int32Array(memory.buffer, step(...input), 6);
    },
  };
}

// A made-up shake, mostly near 6 Hz. It isn't taken from anyone's hand.
function shakeAt(ms, size) {
  const wave = (hertz, start) => Math.sin(2 * Math.PI * (hertz * ms / 1000 + start));

  return {
    dx: size * (0.8 * wave(5.7, 0) + 0.2 * wave(3.1, 0.3)),
    dy: size * 0.6 * (0.8 * wave(6.3, 0.2) + 0.2 * wave(2.7, 0.6)),
  };
}

function limit(value, most) {
  return Math.max(-most, Math.min(most, value));
}

export class Device {
  // Settings are speed, steady and holdStill from 0 to 1, and mouseButtons and
  // dragLock as true or false. A shake from 0 to 1 is added to the hand's own
  // movement.
  constructor(core, settings) {
    this.core = core;
    this.now = 0; // whole milliseconds since it started
    this.waiting = []; // input that is due later
    this.log = []; // input as it was used: [ms, name, value, value]
    this.moved = { dx: 0, dy: 0 }; // not yet given to the core
    this.wheel = 0; // pixels
    this.shake = 0; // the size asked for, and the size now
    this.shaking = 0;
    this.shaken = { dx: 0, dy: 0 };
    this.on = { computer: true };
    this.dials = {};
    this.was = { left: 0, right: 0, light: 0 };
    core.reset();
    for (const [name, value] of Object.entries(settings)) {
      this.use([0, name, value]);
    }
  }

  // Names are "move" (across, down), "wheel" (pixels down), "away" (true or false),
  // or any switch or setting. Times are milliseconds since it started. Browsers
  // may report a press before the movement that led up to it, so time decides.
  input(ms, name, ...values) {
    const place = this.waiting.findLastIndex((one) => one[0] <= ms) + 1;

    this.waiting.splice(place, 0, [ms, name, ...values]);
  }

  use([, name, first, second]) {
    this.log.push(second === undefined ? [this.now, name, first]
                                       : [this.now, name, first, second]);
    if (name === "move") {
      this.moved.dx += first;
      this.moved.dy += second;
    } else if (name === "wheel") {
      this.wheel += first;
    } else if (name === "away") {
      this.on.computer = !first;
    } else if (name in BITS) {
      this.on[name] = first;
    } else if (name === "shake") {
      this.shake = first * SHAKE_MAX;
    } else {
      this.dials[name] = Math.round(first * DIAL_MAX);
    }
  }

  // The browser has already turned the wheel into pixels, so it skips the core,
  // which only passes it on or ignores it.
  takeWheel() {
    const pixels = this.on.mouseButtons && this.on.computer ? this.wheel : 0;

    this.wheel = 0;
    return pixels;
  }

  // Whole counts only. What is left over stays for the next call.
  take(name, most) {
    const whole = limit(Math.trunc(this.moved[name]), most);
    this.moved[name] -= whole;
    return whole;
  }

  // Runs up to `ms`, one millisecond at a time, and returns what happened:
  // {type: "move", dx, dy}, {type: "scroll", pixels}, {type: "light", on},
  // or {type: "down" or "up", button: "left" or "right"}, each with its `ms`.
  run(ms) {
    const events = [];
    while (this.now + 1 <= ms) {
      this.now += 1;
      while (this.waiting.length && this.waiting[0][0] <= this.now) {
        this.use(this.waiting.shift());
      }
      // It grows and fades over half a second, so it never makes the pointer jump.
      this.shaking += limit(this.shake - this.shaking, SHAKE_MAX / 500);
      const shake = shakeAt(this.now, this.shaking);
      this.moved.dx += shake.dx - this.shaken.dx;
      this.moved.dy += shake.dy - this.shaken.dy;
      this.shaken = shake;
      let pressed = 0;
      for (const [name, bit] of Object.entries(BITS)) {
        pressed |= this.on[name] ? bit : 0;
      }
      const [dx, dy, steps, left, right, light] = this.core.step(
        this.take("dx", 32767), this.take("dy", 32767), 0, pressed,
        this.dials.speed, this.dials.steady, this.dials.holdStill, 1);
      const at = { ms: this.now };
      const pixels = this.takeWheel() - steps * STEP_PIXELS;

      if (dx || dy) events.push({ ...at, type: "move", dx, dy });
      if (pixels) events.push({ ...at, type: "scroll", pixels });
      for (const [button, down] of [["left", left], ["right", right]]) {
        if (down !== this.was[button]) {
          events.push({ ...at, type: down ? "down" : "up", button });
        }
      }
      if (light !== this.was.light) events.push({ ...at, type: "light", on: !!light });
      this.was = { left, right, light };
    }
    return events;
  }
}

// Plays a saved log through the core again and returns what happened.
export function replay(core, log, ms) {
  const settings = {};
  const rest = [];
  for (const entry of log) {
    if (entry[0] === 0) settings[entry[1]] = entry[2];
    else rest.push(entry);
  }
  const device = new Device(core, settings);
  for (const [at, ...input] of rest) device.input(at, ...input);
  return device.run(ms);
}
