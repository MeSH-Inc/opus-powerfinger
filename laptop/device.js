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

function limit(value, most) {
  return Math.max(-most, Math.min(most, value));
}

export class Device {
  // Settings are speed, steady and holdStill from 0 to 1, and mouseButtons and
  // dragLock as true or false.
  constructor(core, settings) {
    this.core = core;
    this.now = 0; // whole milliseconds since it started
    this.waiting = []; // input that is due later
    this.log = []; // input as it was used: [ms, name, value, value]
    this.moved = { dx: 0, dy: 0, wheel: 0 }; // not yet given to the core
    this.on = { computer: true };
    this.dials = {};
    this.was = { left: 0, right: 0, light: 0 };
    core.reset();
    for (const [name, value] of Object.entries(settings)) {
      this.use([0, name, value]);
    }
  }

  // Names are "move" (across, down), "wheel" (steps), "away" (true or false),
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
      this.moved.wheel += first;
    } else if (name === "away") {
      this.on.computer = !first;
    } else if (name in BITS) {
      this.on[name] = first;
    } else {
      this.dials[name] = Math.round(first * DIAL_MAX);
    }
  }

  // Whole counts only. What is left over stays for the next call.
  take(name, most) {
    const whole = limit(Math.trunc(this.moved[name]), most);
    this.moved[name] -= whole;
    return whole;
  }

  // Runs up to `ms`, one millisecond at a time, and returns what happened:
  // {type: "move", dx, dy}, {type: "scroll", steps}, {type: "light", on},
  // or {type: "down" or "up", button: "left" or "right"}, each with its `ms`.
  run(ms) {
    const events = [];
    while (this.now + 1 <= ms) {
      this.now += 1;
      while (this.waiting.length && this.waiting[0][0] <= this.now) {
        this.use(this.waiting.shift());
      }
      let pressed = 0;
      for (const [name, bit] of Object.entries(BITS)) {
        pressed |= this.on[name] ? bit : 0;
      }
      const [dx, dy, steps, left, right, light] = this.core.step(
        this.take("dx", 32767), this.take("dy", 32767), this.take("wheel", 127),
        pressed, this.dials.speed, this.dials.steady, this.dials.holdStill, 1);
      const at = { ms: this.now };

      if (dx || dy) events.push({ ...at, type: "move", dx, dy });
      if (steps) events.push({ ...at, type: "scroll", steps });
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
