// SPDX-License-Identifier: MIT
// The page: reads the mouse and keys, draws the tasks, and saves the results.
import { Device, loadCore } from "./device.js";
import { ROUND, ROWS, Round, TASKS, summarise } from "./tasks.js";

const byId = (id) => document.getElementById(id);
const arena = byId("arena");
const scene = byId("scene");
const pointer = byId("pointer");

const core = await loadCore(CORE);
const DIALS = ["speed", "steady", "holdStill", "shake"];
// The arrow keys are left alone, because people press them to scroll.
const TURNS = {
  q: ["speed", 5], a: ["speed", -5],
  w: ["steady", 5], s: ["steady", -5],
  e: ["holdStill", 5], d: ["holdStill", -5],
  r: ["shake", 5], f: ["shake", -5],
};
const keys = { switch1: "Digit1", switch2: "Digit2", switch3: "Digit3" };
const WAYS = { powerfinger: "PowerFinger", normal: "Normal pointer" };

const runs = []; // finished rounds
let run = null; // the one going on
let starting = false; // waiting for the browser to hand over the mouse
let choosing = null; // the switch waiting for its key
let saved = true;

/* ---- Settings ---- */

const dialInput = (name) => document.querySelector(`[data-dial="${name}"] input`);
const dialValue = (name) => dialInput(name).value / 100;

function settings() {
  return {
    ...Object.fromEntries(DIALS.map((name) => [name, dialValue(name)])),
    mouseButtons: byId("mouseButtons").checked,
    dragLock: byId("dragLock").checked,
  };
}

// What the dial does, worked out as SPEC.md says.
function dialMeaning(name) {
  const value = dialValue(name);
  const above = (value - 0.05) / 0.95;

  if (name === "shake") return value ? `${Math.round(value * 100)}%` : "Off";
  if (name === "speed") return `× ${(0.25 * 16 ** value).toFixed(2)}`;
  if (above <= 0) return "Off";
  if (name === "steady") return `${Math.round(above * 100)}%`;
  return `${(2 - 1.5 * above).toFixed(1)} s`;
}

const keyName = (name) => keys[name].replace(/^(Key|Digit)/, "");

function showSettings() {
  for (const name of DIALS) {
    document.querySelector(`[data-dial="${name}"] output`).value = dialMeaning(name);
  }
  for (const button of document.querySelectorAll("[data-switch]")) {
    const name = button.dataset.switch;

    button.textContent = choosing === name ? "Press it now" : `Key: ${keyName(name)}`;
  }
  for (const place of document.querySelectorAll("[data-key]")) place.textContent = keyName(place.dataset.key);
}

for (const name of DIALS) {
  dialInput(name).addEventListener("input", () => {
    if (run?.device) {
      run.device.input(clock(), name, dialValue(name));
      run.shake = Math.max(run.shake, dialValue("shake"));
    }
    showSettings();
  });
}
for (const button of document.querySelectorAll("[data-switch]")) {
  button.addEventListener("click", () => {
    choosing = button.dataset.switch;
    showSettings();
  });
}

/* ---- Starting and stopping ---- */

const clock = (now = performance.now()) => Math.max(0, now - run.began);

function setLight(on) {
  const light = byId("light");

  light.classList.toggle("on", on);
  light.setAttribute("aria-label", on ? "Drag lock on" : "Drag lock off");
}

// Asks for the mouse with the computer's acceleration off. Not every browser
// can do that, and some don't say.
async function takeMouse() {
  try {
    const answer = arena.requestPointerLock({ unadjustedMovement: true });

    if (answer === undefined) return "unknown";
    await answer;
    return "off";
  } catch (error) {
    if (error.name !== "NotSupportedError") throw error;
    await arena.requestPointerLock();
    return "on";
  }
}

async function start(way, practice) {
  if (run || starting) return;
  const { width, height } = arena.getBoundingClientRect();
  const seed = runs.length + 1;
  let acceleration = "as set on the computer";

  starting = true;
  choosing = null;
  byId("warning").textContent = "";
  document.activeElement?.blur();
  setBusy(true);
  try {
    if (way === "powerfinger") {
      try {
        acceleration = await takeMouse();
      } catch {
        byId("warning").textContent = "The browser didn't hand over the mouse. Wait two seconds and try again.";
        setBusy(false);
        return;
      }
      if (acceleration !== "off") {
        byId("warning").textContent = "This browser may add its own acceleration. Use Chrome or Edge.";
      }
    }

    run = {
      way,
      practice,
      acceleration,
      began: performance.now(),
      date: new Date().toISOString(),
      seed,
      width: Math.round(width),
      height: Math.round(height),
      x: width / 2,
      y: height / 2,
      round: new Round({ width, height, seed, practice }),
      path: [], // the normal pointer: [ms, name, x, y]
      held: new Set(),
    };
    if (way === "powerfinger") {
      run.device = new Device(core, settings());
      run.shake = dialValue("shake");
    }
    byId("results").hidden = true;
    pointer.toggleAttribute("hidden", way !== "powerfinger");
    setLight(false);
    draw();
    requestAnimationFrame(frame);
  } finally {
    starting = false;
  }
}

function setBusy(busy) {
  for (const button of byId("setup").querySelectorAll("button")) button.disabled = busy;
  for (const box of byId("setup").querySelectorAll("input")) {
    if (box.type !== "range") box.disabled = busy;
  }
  byId("save").disabled = busy || !runs.length;
  byId("keys").hidden = !busy;
  showSettings();
}

function stop() {
  if (!run) return;
  const { round, device, way, practice } = run;
  const finished = run;

  run = null;
  if (document.pointerLockElement) document.exitPointerLock();
  pointer.toggleAttribute("hidden", true);
  setLight(false);
  if (!practice && round.results.length) {
    runs.push({
      way,
      person: byId("person").value,
      using: byId("using").value,
      date: finished.date,
      seed: finished.seed,
      width: finished.width,
      height: finished.height,
      acceleration: finished.acceleration,
      ...(device && { steady: dialMeaning("steady"), pretendShake: finished.shake }),
      finished: round.done,
      results: round.results,
      input: device ? device.log : finished.path,
    });
    saved = false;
  }
  setBusy(false);
  showResults();
}

byId("practice").addEventListener("click", () => start("powerfinger", true));
byId("powerfinger").addEventListener("click", () => start("powerfinger", false));
byId("normal").addEventListener("click", () => start("normal", false));
document.addEventListener("pointerlockchange", () => {
  if (!document.pointerLockElement && run?.device) stop();
});

/* ---- Input ---- */

const BUTTONS = { 0: "left", 2: "right" };

function press(name, down, ms) {
  if (down === run.held.has(name)) return;
  if (down) run.held.add(name);
  else run.held.delete(name);
  run.device.input(ms, name, down);
}

function place(event) {
  const box = arena.getBoundingClientRect();
  return { x: event.clientX - box.left, y: event.clientY - box.top };
}

// Passes on something the normal pointer did.
function tell(event, type, extra = {}) {
  const ms = clock(event.timeStamp);
  const { x, y } = place(event);

  run.path.push([Math.round(ms), type === "scroll" ? type : extra.button ? `${extra.button} ${type}` : type,
                 Math.round(x), Math.round(type === "scroll" ? extra.pixels : y)]);
  handle({ type, ms, x, y, ...extra });
}

// Browsers join up movements between frames. This takes them apart again.
document.addEventListener("pointermove", (event) => {
  if (!run) return;
  const parts = event.getCoalescedEvents?.() ?? [];

  for (const part of parts.length ? parts : [event]) {
    if (run?.device) run.device.input(clock(part.timeStamp), "move", part.movementX, part.movementY);
    else if (run) tell(part, "move");
  }
});
for (const [name, type] of [["mousedown", "down"], ["mouseup", "up"]]) {
  document.addEventListener(name, (event) => {
    const button = BUTTONS[event.button];
    const outside = !run?.device && !arena.contains(event.target);

    if (!run || !button || (outside && (type === "down" || run.round.task?.pressed?.button !== button))) return;
    event.preventDefault();
    if (run.device) press(button === "left" ? "mouseLeft" : "mouseRight", type === "down", clock(event.timeStamp));
    else tell(event, type, { button });
  });
}
arena.addEventListener("contextmenu", (event) => event.preventDefault());
document.addEventListener("wheel", (event) => {
  if (!run || (!run.device && !arena.contains(event.target))) return;
  const pixels = event.deltaMode === 0 ? event.deltaY : event.deltaY * (event.deltaMode === 1 ? 33 : 480);

  event.preventDefault();
  if (run.device) run.device.input(clock(event.timeStamp), "wheel", pixels);
  else tell(event, "scroll", { pixels });
}, { passive: false });

function turnDial([name, amount]) {
  const input = dialInput(name);
  const before = input.value;

  input.value = Number(input.value) + amount;
  if (input.value !== before) input.dispatchEvent(new Event("input"));
  input.parentElement.scrollIntoView({ block: "nearest" });
}

document.addEventListener("keydown", (event) => {
  if (choosing) {
    event.preventDefault();
    if (event.code !== "Escape") {
      const other = Object.keys(keys).find((one) => keys[one] === event.code);

      if (other) keys[other] = keys[choosing]; // swap them
      keys[choosing] = event.code;
    }
    choosing = null;
    showSettings();
    return;
  }
  if (!run) return;
  if (event.code === "Escape") {
    stop();
    return;
  }
  if (event.target === byId("notes")) return;
  const name = Object.keys(keys).find((one) => keys[one] === event.code);
  const modified = event.ctrlKey || event.metaKey || event.altKey;

  if (run.device && name) {
    event.preventDefault();
    if (!event.repeat) press(name, true, clock(event.timeStamp));
  } else if (!modified && event.code === "KeyN" && !event.repeat) {
    run.round.skip(clock());
    if (run.round.done) stop();
  } else if (!modified && run.device && event.key.toLowerCase() in TURNS) {
    turnDial(TURNS[event.key.toLowerCase()]);
  }
});
document.addEventListener("keyup", (event) => {
  const name = Object.keys(keys).find((one) => keys[one] === event.code);

  if (run?.device && name) press(name, false, clock(event.timeStamp));
});

// Another window in front is the same as the computer going away.
window.addEventListener("blur", () => {
  if (!run?.device) return;
  for (const name of [...run.held]) press(name, false, clock());
  run.device.input(clock(), "away", true);
});
window.addEventListener("focus", () => run?.device?.input(clock(), "away", false));
window.addEventListener("beforeunload", (event) => {
  if (!saved) event.preventDefault();
});

/* ---- Every frame ---- */

function handle(event) {
  run.round.handle(event);
  if (run.round.done) stop();
}

function frame() {
  if (!run) return;
  if (run.device) {
    for (const event of run.device.run(clock())) {
      if (event.type === "move") {
        run.x = Math.max(0, Math.min(run.width - 1, run.x + event.dx));
        run.y = Math.max(0, Math.min(run.height - 1, run.y + event.dy));
      } else if (event.type === "light") {
        setLight(event.on);
      }
      handle({ ...event, x: run.x, y: run.y });
      if (!run) return;
    }
  }
  draw();
  requestAnimationFrame(frame);
}

/* ---- Drawing ---- */

const ORANGE = "#d9641f";
const BLUE = "#2f6f9f";

function shape(task, where) {
  const half = task.size / 2;
  const look = `fill="${task.pressed ? ORANGE : BLUE}"`;

  if (task.kind === "click") return `<circle cx="${task.x}" cy="${task.y}" r="${half}" ${look}/>`;
  if (task.kind === "double") {
    const [left, top, right, bottom] = [task.x - half, task.y - half, task.x + half, task.y + half];
    // Marked once it has been clicked, as a computer does.
    const mark = `<rect x="${left - 10}" y="${top - 10}" width="${task.size + 20}" height="${task.size + 20}" rx="8" fill="#d9e8f3"/>`;

    return `${task.first ? mark : ""}<path d="M${left} ${top + 6} q0 -6 6 -6 h18 l8 10 H${right - 6} q6 0 6 6 V${bottom - 6}
              q0 6 -6 6 H${left + 6} q-6 0 -6 -6 Z" ${look}/>`;
  }
  if (task.kind === "right") {
    return `<rect x="${task.x - half}" y="${task.y - half}" width="${task.size}" height="${task.size}" rx="4" ${look}/>`;
  }
  if (task.kind === "drag") {
    const room = half + 16;

    return `<rect x="${task.goal.x - room}" y="${task.goal.y - room}" width="${2 * room}" height="${2 * room}" rx="10"
              fill="none" stroke="${ORANGE}" stroke-width="4" stroke-dasharray="12 8"/>
            <rect x="${task.x - half}" y="${task.y - half}" width="${task.size}" height="${task.size}" rx="4" ${look}/>`;
  }

  const { x, y, width, height, row, offset } = task.list;
  const rows = [];
  for (let i = 0; i < ROWS; i++) {
    const top = i * task.size - offset;

    if (top > height || top < -task.size) continue;
    rows.push(`<rect x="0" y="${top}" width="${width}" height="${task.size - 2}" fill="${i === row ? ORANGE : "#e4e7eb"}"/>
               <text x="16" y="${top + 31}" fill="${i === row ? "#fff" : "#1f2933"}">${i === row ? "Click this row" : `Row ${i + 1}`}</text>`);
  }
  return `<svg x="${x}" y="${y}" width="${width}" height="${height}">${rows.join("")}</svg>
          <rect x="${x}" y="${y}" width="${width}" height="${height}" fill="none" stroke="#52606d" stroke-width="2"/>
          ${where === "here" ? "" : arrow(x + width - 44, where === "above" ? y + 40 : y + height - 40, where === "above" ? -1 : 1)}`;
}

// Points to where the orange row is.
function arrow(x, y, way) {
  return `<path d="M${x - 24} ${y - 14 * way} H${x + 24} L${x} ${y + 18 * way} Z" fill="${ORANGE}" stroke="#fff" stroke-width="3"/>`;
}

// Why a double-click didn't count. With Steady up, two quick clicks can reach
// the computer as one, so "faster" could be the wrong advice.
const WHY = {
  moved: "The pointer moved between the clicks.",
  late: "Only one click came through in time. Try a different speed.",
};

// How to do the task in hand, for the way that is in use.
function how() {
  const { round, device } = run;
  const [one, two] = [keyName("switch1"), keyName("switch2")];
  const why = WHY[round.task.why];
  const kind = round.task.kind === "scroll" && round.row === "here" ? "click" : round.task.kind;

  if (!device) {
    return kind === "scroll" ? "Use the wheel, or two fingers on a touchpad. Keep the pointer over the list." :
      why ?? "Do it the way you usually would.";
  }
  const away = round.task.list && round.row === "above" ? "away from you" : "towards you";
  const mouse = {
    click: "Click the mouse, or press",
    double: "Click the mouse twice, or press",
    right: "Right-click the mouse, or press",
    drag: "Hold the mouse button or",
    scroll: "Use the wheel or two fingers. Or hold",
  };
  const alone = { click: "Press", double: "Press", right: "Press", drag: "Hold", scroll: "Hold" };
  const start = (byId("mouseButtons").checked ? mouse : alone)[kind];

  return {
    click: `${start} ${one}.`,
    double: `${why ? `${why} ` : ""}${start} ${one} twice.`,
    right: `${start} ${two} and let go.`,
    drag: `${start} ${one}, move the mouse, then let go.`,
    scroll: `${start} ${two} and slide the mouse ${away}.`,
  }[kind];
}

function draw() {
  const { round, device, practice } = run;

  if (!round.task) return;
  scene.innerHTML = shape(round.task, round.task.list && round.row);
  byId("say").textContent = round.say;
  byId("how").textContent = how();
  byId("count").textContent = practice ? "Practice" : `${round.number} of ${round.total}`;
  if (device) pointer.style.transform = `translate(${run.x}px, ${run.y}px)`;
}

function showResults() {
  const seconds = (ms) => (ms === null ? "–" : `${(ms / 1000).toFixed(1)} s`);
  const names = { click: "Click", double: "Double-click", right: "Right-click", drag: "Drag", scroll: "Scroll" };
  const clean = (text) => text.replace(/[&<>"]/g, (mark) => `&#${mark.charCodeAt(0)};`);

  byId("results").hidden = false;
  byId("results").scrollTop = 0;
  scene.innerHTML = "";
  byId("count").textContent = "";
  byId("how").textContent = "";
  byId("say").textContent = runs.length ? "Results so far" : "PowerFinger laptop test";
  if (!runs.length) return;
  byId("table").innerHTML = `<table><tr><th scope="col">Person</th><th scope="col">Way</th>
      ${ROUND.map((kind) => `<th scope="col">${names[kind]}</th>`).join("")}
      <th scope="col">Missed</th><th scope="col">Repeated</th><th scope="col">Dropped</th><th scope="col">Slip</th><th scope="col">Done</th></tr>
    ${runs.map((one) => {
      const sum = summarise(one.results);
      const way = [WAYS[one.way], one.steady && `Steady ${one.steady}`, clean(one.using),
                   one.pretendShake && "pretend shake"].filter(Boolean).join(", ");

      return `<tr><td>${clean(one.person)}</td><td>${way}</td>
        ${ROUND.map((kind) => `<td>${seconds(sum.times[kind])}</td>`).join("")}
        <td>${sum.misses}</td><td>${sum.repeats}</td><td>${sum.drops}</td><td>${sum.slip} px</td><td>${sum.done} of ${TASKS}</td></tr>`;
    }).join("")}</table>
    <p class="soft">Lower is better, except for Done. Times are the middle one of each kind. Slip is the furthest the
      pointer moved between pressing and letting go of a click.</p>
    <p class="soft">One round is not enough to judge by. Look for differences that come back.</p>`;
}

/* ---- Saving ---- */

byId("save").addEventListener("click", () => {
  const file = { version: 2, notes: byId("notes").value, runs };
  const link = document.createElement("a");

  link.href = URL.createObjectURL(new Blob([JSON.stringify(file)], { type: "application/json" }));
  link.download = `powerfinger-${new Date().toISOString().slice(0, 16).replace(":", "")}.json`;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 1000);
  saved = true;
});

showSettings();
showResults();
