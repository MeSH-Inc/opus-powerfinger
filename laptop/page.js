// SPDX-License-Identifier: MIT
// The page: reads the mouse and keys, draws the tasks, and saves the results.
import { Device, loadCore } from "./device.js";
import { ROUND, ROWS, Round, summarise } from "./tasks.js";

const byId = (id) => document.getElementById(id);
const arena = byId("arena");
const scene = byId("scene");
const pointer = byId("pointer");

const core = await loadCore(CORE);
const DIALS = ["speed", "steady", "holdStill"];
const SCROLL_PIXELS = 100; // how far one wheel step moves the list
const keys = { switch1: "Digit1", switch2: "Digit2", switch3: "Digit3" };
const WAYS = { powerfinger: "PowerFinger", normal: "Normal pointer" };

const runs = []; // finished rounds
let run = null; // the one going on
let choosing = null; // the switch waiting for its key
let chosenDial = 0;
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

  if (name === "speed") return `× ${(0.25 * 16 ** value).toFixed(2)}`;
  if (above <= 0) return "Off";
  if (name === "steady") return `${Math.round(above * 100)}%`;
  return `${(2 - 1.5 * above).toFixed(1)} s`;
}

function showSettings() {
  DIALS.forEach((name, index) => {
    const label = document.querySelector(`[data-dial="${name}"]`);

    label.querySelector("output").value = dialMeaning(name);
    label.classList.toggle("chosen", run?.device !== undefined && index === chosenDial);
  });
  for (const button of document.querySelectorAll("[data-switch]")) {
    const name = button.dataset.switch;

    button.textContent = choosing === name ? "Press it now" :
      `Key: ${keys[name].replace(/^(Key|Digit)/, "")}`;
  }
}

for (const name of DIALS) {
  dialInput(name).addEventListener("input", () => {
    run?.device?.input(clock(), name, dialValue(name));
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

const clock = (now = performance.now()) => now - run.began;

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
  const { width, height } = arena.getBoundingClientRect();
  const seed = runs.length + 1;
  let acceleration = "as set on the computer";

  byId("warning").textContent = "";
  document.activeElement?.blur();
  if (way === "powerfinger") {
    try {
      acceleration = await takeMouse();
    } catch {
      byId("warning").textContent = "The browser didn't hand over the mouse. Wait two seconds and try again.";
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
  if (way === "powerfinger") run.device = new Device(core, settings());
  byId("results").hidden = true;
  pointer.toggleAttribute("hidden", way !== "powerfinger");
  setBusy(true);
  draw();
  requestAnimationFrame(frame);
}

function setBusy(busy) {
  for (const button of byId("setup").querySelectorAll("button")) button.disabled = busy;
  for (const box of byId("setup").querySelectorAll("input")) {
    if (box.type !== "range") box.disabled = busy;
  }
  byId("save").disabled = busy || !runs.length;
  showSettings();
}

function stop() {
  const { round, device, way, practice } = run;
  const finished = run;

  run = null;
  if (document.pointerLockElement) document.exitPointerLock();
  pointer.toggleAttribute("hidden", true);
  byId("light").classList.remove("on");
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

    if (!run || !button || (!run.device && type === "down" && !arena.contains(event.target))) return;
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
  if (run.device) run.device.input(clock(event.timeStamp), "wheel", -pixels / SCROLL_PIXELS);
  else tell(event, "scroll", { pixels });
}, { passive: false });

function turnDial(code) {
  if (code === "ArrowLeft" || code === "ArrowRight") {
    chosenDial = (chosenDial + (code === "ArrowRight" ? 1 : DIALS.length - 1)) % DIALS.length;
  } else {
    const input = dialInput(DIALS[chosenDial]);

    input.value = Number(input.value) + (code === "ArrowUp" ? 5 : -5);
    input.dispatchEvent(new Event("input"));
  }
  showSettings();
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
  if (!run || event.target === byId("notes")) return;
  const name = Object.keys(keys).find((one) => keys[one] === event.code);

  if (event.code === "Escape") {
    stop();
  } else if (run.device && name) {
    event.preventDefault();
    if (!event.repeat) press(name, true, clock(event.timeStamp));
  } else if (event.code === "KeyN" && !event.repeat) {
    run.round.skip(clock());
    if (run.round.done) stop();
  } else if (run.device && event.code.startsWith("Arrow")) {
    event.preventDefault();
    turnDial(event.code);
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
        byId("light").classList.toggle("on", event.on);
      }
      handle({ ...event, x: run.x, y: run.y, pixels: -(event.steps ?? 0) * SCROLL_PIXELS });
      if (!run) return;
    }
  }
  draw();
  requestAnimationFrame(frame);
}

/* ---- Drawing ---- */

const ORANGE = "#d9641f";
const BLUE = "#2f6f9f";

function shape(task) {
  const half = task.size / 2;
  const look = `fill="${task.pressed ? ORANGE : BLUE}"`;

  if (task.kind === "click") return `<circle cx="${task.x}" cy="${task.y}" r="${half}" ${look}/>`;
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
          <rect x="${x}" y="${y}" width="${width}" height="${height}" fill="none" stroke="#52606d" stroke-width="2"/>`;
}

function draw() {
  const { round, device, practice } = run;

  if (!round.task) return;
  scene.innerHTML = shape(round.task);
  byId("say").textContent = round.task.say;
  byId("count").textContent = practice ? "Practice" : `${round.number} of ${round.total}`;
  if (device) pointer.style.transform = `translate(${run.x}px, ${run.y}px)`;
}

function showResults() {
  const box = byId("results");
  const seconds = (ms) => (ms === null ? "–" : `${(ms / 1000).toFixed(1)} s`);
  const names = { click: "Click", right: "Right-click", drag: "Drag", scroll: "Scroll" };
  const clean = (text) => text.replace(/[&<>"]/g, (mark) => `&#${mark.charCodeAt(0)};`);

  box.hidden = false;
  scene.innerHTML = "";
  byId("count").textContent = "";
  byId("say").textContent = runs.length ? "Results so far" : "Set it up on the left, then start";
  if (!runs.length) {
    box.innerHTML = `<p>A round has 20 short tasks: clicking, right-clicking, dragging and scrolling.</p>
      <p>Do one round with the normal pointer and one with PowerFinger, then compare. Swap which goes first each time.</p>
      <p>To try SteadyMouse or an AMAneo box, turn it on and do a round with the normal pointer.</p>
      <p><b>Esc</b> stops. <b>N</b> skips a task. While PowerFinger is running, the left and right arrow keys
        choose a dial, and up and down turn it.</p>
      <p>To use a switch adapter, click a switch's key on the left and then press that switch.
        An adapter that sends a mouse click already works as the mouse's left button.</p>`;
    return;
  }
  box.innerHTML = `<table><tr><th>Person</th><th>Way</th>
      ${ROUND.map((kind) => `<th>${names[kind]}</th>`).join("")}
      <th>Missed</th><th>Repeated</th><th>Dropped</th><th>Slip</th><th>Done</th></tr>
    ${runs.map((one) => {
      const sum = summarise(one.results);

      return `<tr><td>${clean(one.person)}</td><td>${WAYS[one.way]}, ${clean(one.using)}</td>
        ${ROUND.map((kind) => `<td>${seconds(sum.times[kind])}</td>`).join("")}
        <td>${sum.misses}</td><td>${sum.repeats}</td><td>${sum.drops}</td><td>${sum.slip} px</td><td>${sum.done} of 20</td></tr>`;
    }).join("")}</table>
    <p class="soft">Times are the middle one of each kind. Slip is the furthest the pointer moved between pressing and letting go of a click.</p>
    <p class="soft">One round is not enough to judge by. Look for differences that come back.</p>`;
}

/* ---- Saving ---- */

byId("save").addEventListener("click", () => {
  const file = { version: 1, notes: byId("notes").value, runs };
  const link = document.createElement("a");

  link.href = URL.createObjectURL(new Blob([JSON.stringify(file)], { type: "application/json" }));
  link.download = `powerfinger-${new Date().toISOString().slice(0, 16).replace(":", "")}.json`;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 1000);
  saved = true;
});

showSettings();
showResults();
