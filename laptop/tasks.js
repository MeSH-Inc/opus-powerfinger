// SPDX-License-Identifier: MIT
// The tasks a person does, and how they are scored. It knows nothing about the
// page, or about which kind of pointer is in use.

export const ROUND = ["click", "double", "right", "drag", "scroll"];
const TARGETS = {
  click: [64, 32, 64, 32, 64, 32, 64, 32, 64, 32],
  double: [64, 64, 64],
  right: [48, 48, 48],
  drag: [64, 64, 64, 64],
  scroll: [48, 48, 48],
};
export const TASKS = Object.values(TARGETS).flat().length;

// How far each target is from the last, as a share of the shorter side.
const DISTANCES = [0.3, 0.6, 0.45, 0.75];
const EDGE = 60; // keeps targets away from the edges
const DROP_LIMIT = 16; // how far off a dropped box may be, each way
const REPEAT_MS = 500; // a second click this soon was probably not meant
// How close two presses must be to make a double-click. Computers usually allow
// 400 or 500 ms, but people who need longer can change that.
const DOUBLE_MS = 900;
const DOUBLE_PIXELS = 5; // each way
export const ROWS = 40;

// The same seed always gives the same places.
function randomFrom(seed) {
  let state = (seed * 2654435761 + 1) >>> 0 || 1;
  return () => {
    state ^= state << 13;
    state ^= state >>> 17;
    state ^= state << 5;
    state >>>= 0;
    return state / 2 ** 32;
  };
}

const distance = (a, b) => Math.hypot(a.x - b.x, a.y - b.y);

export class Round {
  // A practice round goes round the tasks for ever.
  constructor({ width, height, seed = 1, practice = false }) {
    this.width = width;
    this.height = height;
    this.random = randomFrom(seed);
    this.practice = practice;
    this.todo = practice
      ? ROUND.map((kind) => [kind, TARGETS[kind][0]])
      : ROUND.flatMap((kind) => TARGETS[kind].map((size) => [kind, size]));
    this.total = this.todo.length;
    this.results = [];
    this.last = { x: width / 2, y: height / 2 };
    this.hit = null; // the last thing clicked: {x, y, reach, ms, result}
    this.begun = false;
    this.next(0);
  }

  get done() {
    return !this.task;
  }

  get number() {
    return this.results.length + 1;
  }

  next(ms) {
    const index = this.results.length;
    const [kind, size] = this.practice ? this.todo[index % this.total]
                                       : (this.todo[index] ?? []);

    if (!kind) {
      this.task = null;
      return;
    }
    this.task = {
      kind,
      size,
      started: ms,
      pressed: null, // where the button went down on the target
      first: null, // the press that the next may make a double-click with
      why: null, // what stopped the last double-click: "moved" or "late"
      score: { kind, size, misses: 0, repeats: 0, drops: 0, slip: 0 },
    };
    if (kind === "double") this.task.score.apart = 0;
    if (kind === "scroll") {
      this.placeList();
      return;
    }
    const at = this.place(this.last, DISTANCES[index % DISTANCES.length]);
    this.task.score.distance = Math.round(distance(at, this.last));
    Object.assign(this.task, at);
    this.last = at;
    if (kind === "drag") {
      this.task.goal = this.place(at, DISTANCES[(index + 1) % DISTANCES.length]);
      this.last = this.task.goal;
    }
  }

  // Finds a place the wanted distance away that fits. Failing that, the best.
  place(from, share) {
    const wanted = share * Math.min(this.width, this.height);
    let best = null;

    for (let i = 0; i < 60; i++) {
      const angle = this.random() * 2 * Math.PI;
      const fit = (value, size) => Math.round(Math.max(EDGE, Math.min(size - EDGE, value)));
      const at = {
        x: fit(from.x + wanted * Math.cos(angle), this.width),
        y: fit(from.y + wanted * Math.sin(angle), this.height),
      };
      const off = Math.abs(distance(at, from) - wanted);
      if (!best || off < best.off - 1) best = { off, at };
    }
    return best.at;
  }

  placeList() {
    const height = Math.min(this.height - 40, 480);
    const width = Math.min(this.width - 40, 420);
    const down = this.random() < 0.5;
    const rows = Math.floor(height / this.task.size);
    const row = 14 + Math.floor(this.random() * 6);
    this.task.list = {
      x: (this.width - width) / 2,
      y: (this.height - height) / 2,
      width,
      height,
      // Starts at one end, with the target out of sight.
      row: down ? row : ROWS - 1 - row,
      offset: down ? 0 : (ROWS - rows) * this.task.size,
    };
    this.last = { x: this.width / 2, y: this.height / 2 };
  }

  // Where the orange row is: "above" or "below" the part on show, or "here".
  get row() {
    const { list, size } = this.task;
    const middle = (list.row + 0.5) * size - list.offset;

    return middle < 0 ? "above" : middle > list.height ? "below" : "here";
  }

  // What to do now.
  get say() {
    switch (this.task.kind) {
      case "click": return "Click the circle";
      case "double": return "Double-click the folder";
      case "right": return "Right-click the square";
      case "drag": return "Drag the box into the outline";
    }
    return { above: "Scroll up until you see an orange row", below: "Scroll down until you see an orange row",
             here: "Click the orange row" }[this.row];
  }

  onTarget({ x, y }) {
    const { kind, size, list } = this.task;

    if (kind === "click") return distance({ x, y }, this.task) <= size / 2;
    if (kind === "scroll") {
      const row = Math.floor((y - list.y + list.offset) / size);
      return x >= list.x && x <= list.x + list.width && y >= list.y &&
             y <= list.y + list.height && row === list.row;
    }
    return Math.max(Math.abs(x - this.task.x), Math.abs(y - this.task.y)) <= size / 2;
  }

  // Takes {type, ms, x, y}, with a button for "down" and "up" and pixels for
  // "scroll". Positive pixels move down the list.
  handle(event) {
    const task = this.task;

    if (!task) return;
    if (!this.begun) {
      this.begun = true;
      task.started = event.ms;
    }
    if (event.type === "scroll" && task.list) {
      const most = ROWS * task.size - task.list.height;
      task.list.offset = Math.max(0, Math.min(most, task.list.offset + event.pixels));
    } else if (event.type === "move" && task.kind === "drag" && task.pressed) {
      task.x = event.x - task.pressed.x;
      task.y = event.y - task.pressed.y;
    } else if (event.type === "down") {
      this.press(event);
    } else if (event.type === "up" && task.pressed?.button === event.button) {
      this.release(event);
    }
  }

  press(event) {
    const task = this.task;
    const wanted = task.kind === "right" ? "right" : "left";

    if (event.button === wanted && this.onTarget(event)) {
      task.pressed = { button: event.button, x: event.x, y: event.y };
      if (task.kind === "drag") {
        task.pressed.x -= task.x;
        task.pressed.y -= task.y;
      }
      if (task.kind === "double") Object.assign(task.pressed, this.completesDouble(event));
    } else if (this.hit && event.button === this.hit.button &&
               event.ms - this.hit.ms < REPEAT_MS &&
               distance(event, this.hit) <= this.hit.reach) {
      this.hit.result.repeats += 1;
    } else {
      task.score.misses += 1;
      task.first = null;
      task.why = null;
    }
  }

  // Decides as a computer would. If it doesn't count, this press may still make a
  // double-click with the next one. Two presses that fail are one miss.
  completesDouble(event) {
    const { first, score } = this.task;
    const gap = first ? event.ms - first.ms : Infinity;
    const apart = first ? Math.max(Math.abs(event.x - first.x), Math.abs(event.y - first.y)) : 0;
    const inTime = gap <= DOUBLE_MS;

    if (inTime) score.apart = Math.max(score.apart, Math.round(apart));
    if (inTime && apart <= DOUBLE_PIXELS) {
      return { second: true, gap: Math.round(gap) };
    }
    const failed = !!first && !first.failed;
    if (failed) {
      score.misses += 1;
      this.task.why = inTime ? "moved" : "late";
    } else {
      this.task.why = null;
    }
    this.task.first = { x: event.x, y: event.y, ms: event.ms, failed };
    return { second: false };
  }

  release(event) {
    const task = this.task;
    const pressed = task.pressed;

    task.pressed = null;
    if (task.kind === "drag") {
      const across = Math.abs(task.x - task.goal.x);
      const down = Math.abs(task.y - task.goal.y);

      if (Math.max(across, down) <= DROP_LIMIT) this.finish(event, 0);
      else task.score.drops += 1;
      return;
    }

    const slip = distance(event, pressed);
    if (!this.onTarget(event)) {
      task.score.misses += 1;
      task.first = null;
      task.why = null;
    } else if (task.kind !== "double" || pressed.second) {
      if (pressed.second) task.score.gap = pressed.gap;
      this.finish(event, slip);
      return;
    }
    task.score.slip = Math.max(task.score.slip, Math.round(slip));
  }

  finish(event, slip) {
    const { score, started, size } = this.task;

    score.time = Math.round(event.ms - started);
    score.slip = Math.max(score.slip, Math.round(slip));
    this.results.push(score);
    this.hit = { x: event.x, y: event.y, reach: size, ms: event.ms, button: event.button, result: score };
    this.next(event.ms);
  }

  skip(ms) {
    if (!this.task) return;
    this.results.push({ ...this.task.score, skipped: true });
    this.hit = null;
    this.next(ms);
  }
}

function median(values) {
  const sorted = [...values].sort((a, b) => a - b);
  const middle = sorted.length / 2;

  if (!sorted.length) return null;
  return sorted.length % 2 ? sorted[Math.floor(middle)]
                           : (sorted[middle - 1] + sorted[middle]) / 2;
}

// One line of the results table.
export function summarise(results) {
  const sum = (name) => results.reduce((total, one) => total + (one[name] ?? 0), 0);
  const times = {};

  for (const kind of ROUND) {
    times[kind] = median(results.filter((one) => one.kind === kind && !one.skipped)
                                .map((one) => one.time));
  }
  return {
    times,
    misses: sum("misses"),
    repeats: sum("repeats"),
    drops: sum("drops"),
    slip: results.reduce((most, one) => Math.max(most, one.slip), 0),
    skipped: results.filter((one) => one.skipped).length,
    done: results.filter((one) => !one.skipped).length,
  };
}
