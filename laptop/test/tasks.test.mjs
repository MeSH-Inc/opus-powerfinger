// SPDX-License-Identifier: MIT
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { Device, loadCore } from "../device.js";
import { ROWS, Round, TASKS, summarise } from "../tasks.js";

const ROOM = { width: 1100, height: 700 };
const core = await loadCore(readFileSync(new URL("../../build/laptop/core.wasm", import.meta.url)));

// Where to point for the task in hand.
function aim(task) {
  if (!task.list) return { x: task.x, y: task.y };
  return { x: task.list.x + 50, y: task.list.y + (task.list.row + 0.5) * task.size - task.list.offset };
}

class Hand {
  constructor(round) {
    this.round = round;
    this.ms = 0;
  }
  do(type, at, extra = {}, wait = 100) {
    this.ms += wait;
    this.round.handle({ type, ms: this.ms, ...at, ...extra });
  }
  click(at, button = "left", slip = 0) {
    this.do("down", at, { button });
    this.do("up", { x: at.x + slip, y: at.y }, { button });
  }
  // Does the task in hand without a mistake.
  finish() {
    const { task } = this.round;

    if (task.kind === "drag") {
      this.do("down", task, { button: "left" });
      this.do("move", task.goal);
      this.do("up", task.goal, { button: "left" });
    } else {
      if (task.list) this.do("scroll", aim(task), { pixels: (task.list.row - 3) * task.size - task.list.offset });
      this.click(aim(task), task.kind === "right" ? "right" : "left");
      if (task.kind === "double") this.click(aim(task));
    }
  }
  reach(kind) {
    while (this.round.task.kind !== kind) this.finish();
  }
}

test("a perfect round has 23 tasks and no mistakes", () => {
  const round = new Round({ ...ROOM, seed: 4 });
  const hand = new Hand(round);

  assert.equal(TASKS, 23);
  for (let i = 0; i < 23; i++) hand.finish();
  assert.ok(round.done);
  const { times, ...rest } = summarise(round.results);
  assert.deepEqual(rest, { misses: 0, repeats: 0, drops: 0, slip: 0, skipped: 0, done: 23 });
  assert.deepEqual(times, { click: 200, double: 400, right: 200, drag: 300, scroll: 300 });
});

test("everything fits and starts out of reach, in any window", () => {
  for (const [width, height] of [[1100, 700], [700, 500], [2400, 1300]]) {
    for (let seed = 1; seed <= 40; seed++) {
      const round = new Round({ width, height, seed });
      const hand = new Hand(round);

      while (!round.done) {
        const { task } = round;

        for (const at of [task, task.goal].filter((one) => one?.x)) {
          assert.ok(at.x >= 48 && at.x <= width - 48 && at.y >= 48 && at.y <= height - 48);
        }
        if (task.goal) assert.ok(Math.hypot(task.goal.x - task.x, task.goal.y - task.y) > 100);
        else if (!task.list) assert.ok(task.score.distance > 100);
        if (task.list) {
          const { y } = aim(task);
          assert.ok(y < task.list.y || y > task.list.y + task.list.height);
          assert.match(round.say, y < task.list.y ? /^Scroll up / : /^Scroll down /);
          assert.ok(task.list.row >= 0 && task.list.row < ROWS);
        }
        hand.finish();
      }
    }
  }
});

test("both ways can get the same places, and other seeds get others", () => {
  const places = (seed) => {
    const round = new Round({ ...ROOM, seed });
    const hand = new Hand(round);
    const seen = [];

    while (!round.done) {
      seen.push([round.task.x, round.task.y]);
      hand.finish();
    }
    return seen;
  };
  assert.deepEqual(places(5), places(5));
  assert.notDeepEqual(places(5), places(6));
});

test("missed, wrong and slipped clicks count as misses", () => {
  const round = new Round(ROOM);
  const hand = new Hand(round);
  const at = aim(round.task);

  hand.click({ x: at.x + 33, y: at.y });
  hand.click(at, "right");
  hand.click(at, "left", 40);
  assert.equal(round.results.length, 0);
  hand.click(at, "left", 5);
  assert.deepEqual(round.results[0], {
    kind: "click", size: 64, distance: round.results[0].distance,
    misses: 3, repeats: 0, drops: 0, slip: 40, time: 700,
  });
});

test("a second click straight after is a repeat, and a later one is a miss", () => {
  const round = new Round(ROOM);
  const hand = new Hand(round);
  const first = aim(round.task);

  hand.click(first);
  hand.click(first);
  assert.equal(round.results[0].repeats, 1);
  assert.equal(round.task.score.misses, 0);
  hand.do("move", first, {}, 500);
  hand.click(first);
  assert.equal(round.results[0].repeats, 1);
  assert.equal(round.task.score.misses, 1);
});

// Does two clicks, this long from press to press and this far apart.
function twice(hand, gap, apart, at = aim(hand.round.task)) {
  hand.do("down", at, { button: "left" });
  hand.do("up", at, { button: "left" }, 50);
  hand.do("down", { x: at.x + apart, y: at.y }, { button: "left" }, gap - 50);
  hand.do("up", { x: at.x + apart, y: at.y }, { button: "left" }, 50);
}

test("a double-click counts up to 900 ms and 5 pixels apart", () => {
  for (const [gap, apart, counts] of [[100, 0, true], [900, 5, true], [901, 0, false], [100, 6, false]]) {
    const round = new Round(ROOM);
    const hand = new Hand(round);

    hand.reach("double");
    const { task } = round;
    twice(hand, gap, apart);
    assert.equal(round.results.at(-1) === task.score, counts, `${gap} ms, ${apart} px`);
    assert.equal(task.score.misses, counts ? 0 : 1);
    assert.equal(task.score.gap, counts ? gap : undefined);
    assert.equal(task.score.apart, gap > 900 ? 0 : apart);
    assert.equal(task.why, counts ? null : gap > 900 ? "late" : "moved");
  }
});

test("two clicks that fail are one miss, and a third can still make a double-click", () => {
  const round = new Round(ROOM);
  const hand = new Hand(round);

  hand.reach("double");
  let { task } = round;
  twice(hand, 200, 20);
  hand.do("move", task, {}, 2000);
  twice(hand, 200, 20); // a new try, not a late end to the last
  assert.equal(task.score.misses, 2);
  hand.click({ x: task.x + 20, y: task.y });
  assert.deepEqual([round.results.at(-1), task.score.misses, task.score.apart], [task.score, 2, 20]);

  /* Missing the folder, or sliding off it, starts again. */
  ({ task } = round);
  const at = aim(task);
  hand.click(at);
  hand.click({ x: at.x + 40, y: at.y });
  hand.click(at);
  hand.do("down", at, { button: "left" });
  hand.do("up", { x: at.x + 40, y: at.y }, { button: "left" });
  assert.deepEqual([task.score.misses, task.score.slip], [2, 40]);
  hand.click(at);
  assert.notEqual(round.results.at(-1), task.score);
  hand.click(at);
  assert.equal(round.results.at(-1), task.score);

  /* A click too many belongs to the double-click before it. */
  hand.click(at);
  assert.deepEqual([task.score.repeats, round.task.score.misses], [1, 0]);
});

test("slipping on the second double-click press does not record a gap, and a fresh try clears why", () => {
  const round = new Round(ROOM);
  const hand = new Hand(round);

  hand.reach("double");
  const { task } = round;
  const at = aim(task);
  // Fail by moving between clicks, then start a fresh try and verify the old reason clears.
  twice(hand, 200, 15, at);
  assert.equal(task.why, "moved");
  hand.do("move", at, {}, 1000);
  hand.click(at);
  assert.equal(task.why, null);
  // Second press lands in time and within 5 px, then slips off target before release.
  hand.do("down", at, { button: "left" });
  hand.do("up", { x: at.x + 40, y: at.y }, { button: "left" });
  assert.equal(round.task, task);
  assert.equal(task.first, null);
  assert.equal(task.score.gap, undefined);
  assert.equal(task.score.misses, 2);
  round.skip(hand.ms + 50);
  assert.equal(round.results.at(-1).gap, undefined);
});

test("a wrong-button click on a finished spot counts as a miss, not a repeat", () => {
  const round = new Round(ROOM);
  const hand = new Hand(round);
  const first = aim(round.task);

  hand.click(first, "left");
  hand.click(first, "right");
  assert.equal(round.results[0].repeats, 0);
  assert.equal(round.task.score.misses, 1);
});

test("a dropped box stays where it fell and can be picked up again", () => {
  const round = new Round(ROOM);
  const hand = new Hand(round);

  hand.reach("drag");
  const { task } = round;
  const middle = { x: 550, y: 350 };
  hand.do("down", { x: task.x + 10, y: task.y - 12 }, { button: "left" });
  hand.do("move", { x: middle.x + 10, y: middle.y - 12 });
  hand.do("up", { x: 0, y: 0 }, { button: "right" }); // still held by the left
  assert.equal(task.score.drops, 0);
  hand.do("up", { x: middle.x + 10, y: middle.y - 12 }, { button: "left" });
  assert.deepEqual([task.x, task.y, task.score.drops], [550, 350, 1]);
  hand.do("move", { x: 20, y: 20 });
  assert.equal(task.x, 550);

  /* 16 pixels off is near enough, and 17 is not. */
  hand.do("down", task, { button: "left" });
  hand.do("move", { x: task.goal.x + 17, y: task.goal.y });
  hand.do("up", task, { button: "left" });
  assert.equal(task.score.drops, 2);
  hand.do("down", task, { button: "left" });
  hand.do("move", { x: task.goal.x - 16, y: task.goal.y + 16 });
  hand.do("up", task, { button: "left" });
  assert.equal(round.results.at(-1), task.score);
});

test("the list stops at its ends, and only the orange row counts", () => {
  const round = new Round(ROOM);
  const hand = new Hand(round);

  hand.reach("scroll");
  const { list, size, score } = round.task;
  hand.do("scroll", {}, { pixels: -99999 });
  assert.equal(list.offset, 0);
  hand.do("scroll", {}, { pixels: 99999 });
  assert.equal(list.offset, ROWS * size - list.height);
  // The words follow the list, even after going too far.
  hand.do("scroll", {}, { pixels: (list.row + 2) * size - list.offset });
  assert.match(round.say, /^Scroll up /);
  hand.do("scroll", {}, { pixels: -99999 });
  assert.match(round.say, /^Scroll down /);
  hand.do("scroll", {}, { pixels: (list.row - 3) * size - list.offset });
  assert.equal(round.say, "Click the orange row");
  const at = aim(round.task);
  hand.click({ x: at.x, y: at.y + size }, "left");
  hand.click({ x: at.x, y: at.y - size }, "left");
  assert.equal(score.misses, 2);
  hand.click(at);
  assert.equal(round.results.at(-1), score);
});

test("skipping moves on and is kept apart from the times", () => {
  const round = new Round(ROOM);
  const hand = new Hand(round);

  round.skip(5000);
  hand.ms = 5000;
  while (!round.done) hand.finish();
  const sum = summarise(round.results);
  assert.deepEqual([sum.skipped, sum.done, sum.times.click], [1, 22, 200]);

  const none = new Round(ROOM);
  for (let i = 1; i <= 23; i++) none.skip(i);
  assert.ok(none.done);
  assert.equal(summarise(none.results).times.right, null);
});

test("practice goes round for ever", () => {
  const round = new Round({ ...ROOM, practice: true });
  const hand = new Hand(round);
  const kinds = [];

  for (let i = 0; i < 15; i++) {
    kinds.push(round.task.kind);
    hand.finish();
  }
  assert.equal(kinds.join(" "), "click double right drag scroll ".repeat(3).trim());
});

// A made-up person who looks where the pointer is and moves towards the task,
// using the switches and a mouse that shakes.
function person(settings, shake, gap = 200) {
  const round = new Round({ ...ROOM, seed: 2 });
  const device = new Device(core, settings);
  let x = 550, y = 350, held = null, calm = 0, wait = 0, down = false, dragging = false, shaken = 0;
  let seen = { x, y };

  for (let ms = 1; ms < 400000 && !round.done; ms++) {
    const { task } = round;
    const goal = dragging ? { x: x + task.goal.x - task.x, y: y + task.goal.y - task.y } : aim(task);
    const hidden = task.list && (goal.y < task.list.y + 10 || goal.y > task.list.y + task.list.height - 10);
    const to = Math.round(4 * shake * Math.sin(ms / 1000 * 2 * Math.PI * 6)) / 4;

    device.input(ms, "move", to - shaken, 0);
    shaken = to;
    if (ms % 150 === 0) seen = { x, y };
    wait -= 1;
    if (hidden) {
      if (ms % 100 === 0) device.input(ms, "wheel", goal.y < task.list.y + 10 ? -50 : 50);
    } else if (wait <= 0) {
      const across = goal.x - seen.x, along = goal.y - seen.y;
      const far = Math.hypot(across, along);

      if (far > 4 && ms % 10 === 0) device.input(ms, "move", across * 0.03, along * 0.03);
      calm = Math.hypot(goal.x - x, goal.y - y) < 12 ? calm + 1 : 0;
      if (calm > 250) {
        const name = task.kind === "right" ? "switch2" : "switch1";

        calm = 0;
        if (held) {
          device.input(ms, held, false);
          held = null;
          wait = 500;
        } else {
          device.input(ms, name, true);
          if (task.kind === "drag") held = name;
          else device.input(ms + 120, name, false);
          if (task.kind === "double") {
            device.input(ms + 120 + gap, name, true);
            device.input(ms + 240 + gap, name, false);
          }
          wait = task.kind === "drag" ? 60 : task.kind === "double" ? 1500 : 500;
        }
      }
    }
    for (const event of device.run(ms)) {
      if (event.type === "move") {
        x = Math.max(0, Math.min(ROOM.width - 1, x + event.dx));
        y = Math.max(0, Math.min(ROOM.height - 1, y + event.dy));
      }
      if (event.button === "left") down = event.type === "down";
      round.handle({ ...event, x, y });
    }
    dragging = down && round.task?.kind === "drag" && !!round.task.pressed;
  }
  return round;
}

test("a made-up person can finish a round through the real core", () => {
  const settings = { speed: 0.5, steady: 0, holdStill: 0, mouseButtons: true, dragLock: false };
  const calm = person(settings, 0);
  assert.ok(calm.done);
  assert.equal(summarise(calm.results).misses, 0);

  const shaky = person({ ...settings, steady: 1 }, 40);
  assert.ok(shaky.done);
  assert.equal(summarise(shaky.results).slip, 0);
});

test("a slow double-click with a shaking hand shows when the freeze ended too soon", () => {
  const settings = { speed: 0.5, steady: 0.5, holdStill: 0, mouseButtons: true, dragLock: false };
  const apart = (gap) => {
    const doubles = person(settings, 15, gap).results.filter((one) => one.kind === "double");

    assert.equal(doubles.length, 3);
    return doubles.map((one) => one.apart);
  };

  // A release counts after about 80 ms here, and the freeze lasts 300 ms more.
  assert.deepEqual(apart(360), [0, 0, 0]);
  assert.ok(apart(400).every((one) => one > 0));
});
