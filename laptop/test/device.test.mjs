// SPDX-License-Identifier: MIT
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { Device, loadCore, replay } from "../device.js";

const built = (name) => new URL(`../../build/laptop/${name}`, import.meta.url);
const core = await loadCore(readFileSync(built("core.wasm")));
export const PLAIN = { speed: 0.5, steady: 0, holdStill: 0, mouseButtons: true, dragLock: false };

function random(seed) {
  let state = seed;
  return (below) => {
    state = (Math.imul(state, 1103515245) + 12345) >>> 0;
    return (state >>> 8) % below;
  };
}

const total = (events, name) => events.reduce((sum, one) => sum + (one[name] ?? 0), 0);
const shown = (events) => events.filter((one) => one.type === "down" || one.type === "up")
  .map((one) => `${one.button} ${one.type}`).join(", ");

test("the browser's copy of the core gives exactly the same answers as a normal build", () => {
  const next = random(7);
  const lines = [];
  let pressed = 160, dials = [32768, 0, 0], speed = [0, 0];

  for (let i = 0; i < 150000; i++) {
    if (next(40) === 0) pressed ^= 1 << next(7);
    if (next(4000) === 0) pressed ^= 128;
    if (next(60) === 0) speed = [next(41) - 20, next(41) - 20];
    if (next(3000) === 0) dials = [next(65536), next(65536), next(65536)];
    lines.push([...speed, next(50) ? 0 : next(9) - 4, pressed, ...dials, 1 + next(4)]);
  }
  const native = spawnSync(built("native").pathname, {
    input: lines.map((line) => line.join(" ")).join("\n"),
    encoding: "utf8",
    maxBuffer: 1 << 26,
  }).stdout.trim().split("\n");

  assert.equal(native.length, lines.length);
  core.reset();
  let busy = 0;
  lines.forEach((line, i) => {
    const got = core.step(...line).join(" ");

    busy += got !== "0 0 0 0 0 0";
    if (got !== native[i]) assert.fail(`step ${i}: ${got}, not ${native[i]}`);
  });
  assert.ok(busy > 10000);
});

// A few seconds of moving, clicking, dragging, scrolling and turning a dial.
function busyHands(device) {
  const next = random(3);
  for (let ms = 5; ms < 9000; ms += 1 + next(12)) {
    device.input(ms + next(10) / 10, "move", next(21) - 9 + 0.25, next(21) - 9);
    if (next(30) === 0) device.input(ms, ["switch1", "switch2", "mouseLeft"][next(3)], next(2) === 0);
    if (next(90) === 0) device.input(ms, "wheel", next(100) - 50);
    if (next(300) === 0) device.input(ms, "steady", next(100) / 100);
  }
}

test("the screen's frame rate changes nothing", () => {
  const results = [[16.7], [7], [1], [3, 40, 250, 9]].map((frames) => {
    const device = new Device(core, { ...PLAIN, holdStill: 0.8 });
    const events = [];

    busyHands(device);
    for (let ms = 0, i = 0; ms < 10000; ms += frames[i++ % frames.length]) events.push(...device.run(ms));
    events.push(...device.run(10000));
    return events;
  });

  assert.ok(results[0].length > 1000 && shown(results[0]).includes("right"));
  for (const one of results.slice(1)) assert.deepEqual(one, results[0]);
});

test("a saved recording plays back exactly", () => {
  const device = new Device(core, { ...PLAIN, speed: 0.63, holdStill: 0.8, shake: 0.4 });

  busyHands(device);
  const events = device.run(10000);
  const saved = JSON.parse(JSON.stringify(device.log));
  assert.deepEqual(replay(core, saved, 10000), events);
});

test("input is used in the order it happened, not the order it arrived", () => {
  const play = (late) => {
    const device = new Device(core, PLAIN);

    if (late) device.input(100, "switch1", true);
    for (let ms = 60; ms < 100; ms++) device.input(ms, "move", 2, 0);
    if (!late) device.input(100, "switch1", true);
    device.input(200, "switch1", false);
    return device.run(1000);
  };
  assert.equal(total(play(false), "dx"), 80);
  assert.deepEqual(play(true), play(false));
});

test("part counts add up", () => {
  const device = new Device(core, PLAIN);

  for (let ms = 1; ms <= 1000; ms++) {
    device.input(ms, "move", 0.1, -0.3);
  }
  const events = device.run(1500);
  assert.equal(device.now, 1500);
  assert.ok(Math.abs(total(events, "dx") - 100) <= 1);
  assert.ok(Math.abs(total(events, "dy") + 300) <= 1);
});

test("the smallest turn of the wheel scrolls at once", () => {
  const device = new Device(core, PLAIN);
  device.input(10, "wheel", -4);
  assert.deepEqual(device.run(20), [{ ms: 10, type: "scroll", pixels: -4 }]);

  const off = new Device(core, { ...PLAIN, mouseButtons: false });
  off.input(10, "wheel", -4);
  assert.deepEqual(off.run(500), []);
});

test("holding switch 2 and sliding away scrolls up", () => {
  for (const [slide, wanted] of [[-1, -500], [1, 500]]) {
    const device = new Device(core, PLAIN);

    device.input(10, "switch2", true);
    for (let i = 0; i < 230; i++) device.input(100 + i, "move", 0, slide);
    device.input(600, "switch2", false);
    const events = device.run(2000);
    assert.equal(total(events, "pixels"), wanted);
    assert.equal(total(events, "dy"), 0);
    assert.equal(shown(events), "");
  }
});

test("a pretend shake wobbles around the hand, and Steady cuts it", () => {
  const swing = (settings) => {
    const device = new Device(core, { ...PLAIN, ...settings });
    let x = 0, least = 0, most = 0;

    for (const { dx = 0, ms } of device.run(6000)) {
      x += dx;
      if (ms > 1000) [least, most] = [Math.min(least, x), Math.max(most, x)];
    }
    return { least, most };
  };
  const loose = swing({ shake: 1 });
  assert.ok(loose.most > 30 && loose.most <= 40 && loose.least < -30 && loose.least >= -40);
  const steadied = swing({ shake: 1, steady: 1 });
  assert.ok(steadied.most - steadied.least < 0.4 * (loose.most - loose.least));
  assert.deepEqual(swing({ shake: 0 }), { least: 0, most: 0 });

  const stopped = new Device(core, { ...PLAIN, shake: 1 });
  stopped.input(1000, "shake", 0);
  assert.ok(Math.abs(total(stopped.run(3000), "dx")) <= 1);
});

test("each switch and button reaches the core", () => {
  for (const [name, wanted] of [["mouseLeft", "left down, left up"], ["switch1", "left down, left up"],
                                ["mouseRight", "right down, right up"], ["switch2", "right down, right up"],
                                ["switch3", ""]]) {
    const device = new Device(core, PLAIN);

    device.input(10, name, true);
    device.input(110, "move", 15, 0); // within the still distance
    device.input(210, name, false);
    device.input(900, "move", 15, 0);
    const events = device.run(1000);
    assert.equal(shown(events), wanted, name);
    assert.equal(total(events, "dx"), 15, name);
  }

  const off = new Device(core, { ...PLAIN, mouseButtons: false });
  off.input(10, "mouseLeft", true);
  assert.equal(shown(off.run(500)), "");

  const lock = new Device(core, { ...PLAIN, dragLock: true });
  lock.input(10, "switch1", true);
  lock.input(1200, "switch1", false);
  assert.ok(lock.run(3000).some((one) => one.type === "light" && one.on));
  assert.equal(lock.was.left, 1);
});

test("going away lets go of everything", () => {
  const device = new Device(core, PLAIN);

  device.input(10, "switch1", true);
  device.input(500, "away", true);
  device.input(900, "away", false);
  assert.equal(shown(device.run(2000)), "left down, left up");
  assert.equal(device.was.left, 0);
});
