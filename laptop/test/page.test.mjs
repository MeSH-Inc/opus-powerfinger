// SPDX-License-Identifier: MIT
// Uses the finished page in a real browser, with its own empty profile. It is
// skipped if there is no browser to use. Set CHROME to use another copy.
//
// On a Mac that is Playwright's Chrome for Testing, never the Google Chrome in
// Applications: macOS sends the person's link and Dock clicks to a hidden copy of
// it, so their own Chrome looks frozen. To get one: npx playwright install chromium
//
// When a page takes the mouse, Chrome moves, freezes and hides the computer's
// real cursor, even if its own window is hidden. So these tests use a stand-in
// for that step. The one test that takes the real cursor runs only when asked
// for, with `make real-mouse`.
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, readdirSync, rmSync } from "node:fs";
import { homedir, tmpdir } from "node:os";
import { join } from "node:path";
import { after, before, test } from "node:test";
import { setTimeout as wait } from "node:timers/promises";
import { loadCore, replay } from "../device.js";

const PLAYWRIGHT = join(homedir(), "Library/Caches/ms-playwright");
const forTesting = (existsSync(PLAYWRIGHT) ? readdirSync(PLAYWRIGHT) : [])
  .filter((name) => /^chromium-\d+$/.test(name))
  .sort((a, b) => b.slice(9) - a.slice(9))
  .map((name) => join(PLAYWRIGHT, name, "chrome-mac-arm64/Google Chrome for Testing.app/Contents/MacOS/Google Chrome for Testing"));
const CHROME = process.env.CHROME ?? [...forTesting, "/usr/bin/google-chrome"].find(existsSync);
// Set PAGE to test the copy that is online.
const PAGE = process.env.PAGE ?? new URL("../../build/laptop-test.html", import.meta.url).href;
const skip = CHROME ? false : "Chrome for Testing isn't installed";
const REAL = process.env.REAL_MOUSE === "1";
const limits = { skip: skip || (REAL && "only the real mouse was asked for"), timeout: 45000 };
const realLimits = { skip: skip || (!REAL && "takes the real cursor, so ask for it with make real-mouse"), timeout: 10000 };

// Does what a page can see when it takes the mouse, and nothing else.
const STAND_IN = `(() => {
  let holder = null;
  const change = (next) => {
    holder = next;
    setTimeout(() => document.dispatchEvent(new Event("pointerlockchange")));
  };
  Object.defineProperty(Document.prototype, "pointerLockElement", { get: () => holder });
  Document.prototype.exitPointerLock = () => change(null);
  Element.prototype.requestPointerLock = async function standIn(options) {
    window.asked = options;
    change(this);
  };
})()`;

let chrome, folder, socket, calls = 0;
const answers = new Map();
const problems = [];

async function send(method, params = {}) {
  const id = ++calls;
  socket.send(JSON.stringify({ id, method, params }));
  const { error, result } = await new Promise((resolve) => answers.set(id, resolve));
  if (error) throw new Error(`${method}: ${error.message}`);
  return result;
}

async function ask(expression) {
  const { result, exceptionDetails } = await send("Runtime.evaluate", {
    expression, awaitPromise: true, returnByValue: true,
  });
  if (exceptionDetails) throw new Error(exceptionDetails.exception?.description ?? expression);
  return result.value;
}

async function until(expression) {
  for (let i = 0; i < 200; i++) {
    const value = await ask(expression);
    if (value) return value;
    await wait(10);
  }
  throw new Error(`Never happened: ${expression}`);
}

// The hand: where the real mouse is.
const mouse = { x: 0, y: 0, buttons: 0 };
const moveTo = (x, y) => send("Input.dispatchMouseEvent",
  { type: "mouseMoved", x: mouse.x = x, y: mouse.y = y, buttons: mouse.buttons });
async function button(type, name = "left") {
  mouse.buttons = type === "mousePressed" ? (name === "left" ? 1 : 2) : 0;
  await send("Input.dispatchMouseEvent",
    { type, x: mouse.x, y: mouse.y, button: name, buttons: mouse.buttons, clickCount: 1 });
}
const key = (type, code, letter = "") => send("Input.dispatchKeyEvent",
  { type, code, key: letter || code, text: type === "keyDown" ? letter : undefined });
async function click(name) {
  await button("mousePressed", name);
  await button("mouseReleased", name);
}
async function choose(id) {
  const at = await ask(`(() => { const one = document.getElementById("${id}"); one.scrollIntoView({block: "nearest"});
    const box = one.getBoundingClientRect(); return { x: box.x + box.width / 2, y: box.y + box.height / 2 }; })()`);
  await moveTo(at.x, at.y);
  await click();
}

// What is on the screen: the task, and where to point, from the window's corner.
const look = () => ask(`(() => {
  const middle = (one) => { const box = one?.getBoundingClientRect(); return box && { x: box.x + box.width / 2, y: box.y + box.height / 2 }; };
  const all = (name) => [...document.querySelectorAll("#scene " + name)];
  const say = document.getElementById("say").textContent;
  // The outline, as the list itself is measured with its hidden rows.
  const list = document.querySelector("#scene svg") && all("rect").at(-1).getBoundingClientRect();
  const row = all("text").find((one) => one.textContent === "Click this row");
  const tip = document.getElementById("pointer").getBoundingClientRect();
  return {
    say, count: document.getElementById("count").textContent,
    goal: say.startsWith("Drag") ? middle(all("rect")[0]) : null,
    at: say.startsWith("Drag") ? middle(all("rect")[1]) : list ? middle(row) : middle(all("circle")[0] ?? all("path")[0] ?? all("rect")[0]),
    list: list && { top: list.top, bottom: list.bottom, first: Number(all("text")[0].textContent.slice(4)) || 1 },
    tip: { x: tip.x, y: tip.y },
  };
})()`);

// Waits for what was just done to show: the next task, or the next picture. A
// right-click comes only after switch 2 is let go.
const finished = (count) => until(`document.getElementById("count").textContent !== "${count}"`);
const redrawn = () => ask("new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(() => done(true))))");

const table = () => ask(`[...document.querySelectorAll("#table tr")].slice(1).map((row) => [...row.children].map((one) => one.textContent))`);

before(async () => {
  if (skip) return;
  folder = mkdtempSync(join(tmpdir(), "powerfinger-"));
  chrome = spawn(CHROME, ["--headless=new", "--remote-debugging-port=0", `--user-data-dir=${folder}`,
    "--no-first-run", "--no-default-browser-check", "--disable-background-networking", "--disable-sync",
    "--window-size=1200,800", "about:blank"], { stdio: "ignore" });
  const file = join(folder, "DevToolsActivePort");
  for (let i = 0; i < 500 && !existsSync(file); i++) await wait(20);
  await wait(50);
  const [port] = readFileSync(file, "utf8").split("\n");
  const [tab] = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).filter((one) => one.type === "page");
  socket = new WebSocket(tab.webSocketDebuggerUrl);
  await new Promise((resolve) => { socket.onopen = resolve; });
  socket.onmessage = ({ data }) => {
    const message = JSON.parse(data);
    if (message.id) {
      answers.get(message.id)(message);
      answers.delete(message.id);
    } else if (message.method === "Runtime.exceptionThrown") {
      problems.push(message.params.exceptionDetails.exception?.description);
    } else if (message.method === "Page.javascriptDialogOpening") {
      send("Page.handleJavaScriptDialog", { accept: true });
    }
  };
  await send("Runtime.enable");
  await send("Page.enable");
  await send("Browser.setDownloadBehavior", { behavior: "allow", downloadPath: folder });
  if (!REAL) await send("Page.addScriptToEvaluateOnNewDocument", { source: STAND_IN });
  await send("Page.navigate", { url: PAGE });
  await until(`document.querySelector("[data-switch]")?.textContent`);
  if (REAL) {
    await send("Page.bringToFront"); // only the front window may take the mouse
  } else {
    await send("Emulation.setFocusEmulationEnabled", { enabled: true });
    const inPlace = await ask("Element.prototype.requestPointerLock.name === 'standIn'");
    if (!inPlace) {
      chrome.kill("SIGKILL");
      throw new Error("Stopped, because these tests would have taken the real cursor");
    }
  }
  await until("document.hasFocus()");
});

after(async () => {
  if (!chrome) return;
  socket?.close();
  chrome.kill("SIGKILL");
  await new Promise((resolve) => chrome.on("exit", resolve));
  rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
});

test("a whole round with the normal pointer", limits, async () => {
  await choose("normal");
  await choose("notes");
  await key("keyDown", "KeyN", "n"); // a note, not a skipped task
  await key("keyUp", "KeyN");
  let tried = 0;
  for (let seen = await look(); seen.say !== "Results so far"; seen = await look()) {
    assert.ok(tried++ < 200, `stuck at ${JSON.stringify(seen)}`);
    if (seen.list && !(seen.at && seen.at.y > seen.list.top + 24 && seen.at.y < seen.list.bottom - 24)) {
      await moveTo(600, 400);
      await send("Input.dispatchMouseEvent", { type: "mouseWheel", x: 600, y: 400, deltaX: 0,
        deltaY: seen.at ? Math.sign(seen.at.y - seen.list.top - 100) * 50 : seen.list.first < 10 ? 100 : -100 });
      await redrawn();
      continue;
    }
    await moveTo(seen.at.x, seen.at.y);
    if (seen.goal) {
      await button("mousePressed");
      await moveTo(seen.goal.x, seen.goal.y);
      await button("mouseReleased");
    } else {
      await click(seen.say.startsWith("Right") ? "right" : "left");
      if (seen.say.startsWith("Double")) await click();
    }
    await finished(seen.count);
  }
  const [row] = await table();
  assert.deepEqual(row.slice(7), ["0", "0", "0", "0 px", "23 of 23"]);
  assert.equal(row[1], "Normal pointer, own mouse");
  assert.deepEqual(problems, []);
});

// The window's edge is the edge of the desk. This holds switch 3 to move the
// hand without the pointer, as a person would. Unless told where, the hand goes
// to match the pointer, so it can reach everything the pointer can.
async function reposition(to) {
  const { x, y } = to ?? (await look()).tip;

  await key("keyDown", "Digit3", "3");
  await wait(40);
  await moveTo(x, y);
  await wait(40);
  await key("keyUp", "Digit3");
  await wait(340);
}
const onDesk = (x, y) => x > 5 && x < 1195 && y > 5 && y < 700;

// Moves the hand until PowerFinger's own pointer is where it should be.
async function guide(target) {
  for (let i = 0; i < 100; i++) {
    const { tip } = await look();
    const across = target.x - tip.x, down = target.y - tip.y;

    if (Math.hypot(across, down) < 4) return;
    if (!onDesk(mouse.x + across, mouse.y + down)) {
      await reposition();
      continue;
    }
    await moveTo(mouse.x + Math.round(across), mouse.y + Math.round(down));
    await wait(40);
  }
  throw new Error("The pointer never got there");
}

test("PowerFinger does every task with switches", limits, async () => {
  await choose("powerfinger");
  await until(`document.pointerLockElement?.id === "arena"`);
  assert.equal(await ask(`document.getElementById("warning").textContent`), "");
  assert.deepEqual(await ask("window.asked"), { unadjustedMovement: true });
  await reposition();

  const press = async (code) => {
    await key("keyDown", code, code.slice(-1));
    await wait(40);
    await key("keyUp", code);
  };
  let tried = 0;
  for (let seen = await look(); seen.say !== "Results so far"; seen = await look()) {
    assert.ok(tried++ < 28, `stuck at ${JSON.stringify(seen)}`);
    if (seen.list) {
      // Hold switch 2 and slide until the row is there.
      await reposition({ x: 600, y: seen.say.startsWith("Scroll up") ? 690 : 20 });
      await key("keyDown", "Digit2", "2");
      await wait(40);
      for (let i = 0; i < 100; i++) {
        seen = await look();
        if (seen.at && seen.at.y > seen.list.top + 24 && seen.at.y < seen.list.bottom - 24) break;
        await moveTo(mouse.x, mouse.y + (seen.at ? Math.sign(seen.at.y - seen.list.top - 100) * 25 : seen.list.first < 10 ? 45 : -45));
        await wait(30);
      }
      await key("keyUp", "Digit2");
      await wait(60);
      seen = await look();
    }
    await guide(seen.at);
    if (seen.goal) {
      await key("keyDown", "Digit1", "1");
      await wait(40);
      await moveTo(mouse.x + 30, mouse.y); // the first bit only unfreezes it
      await wait(40);
      const held = await look();
      await guide({ x: held.tip.x + seen.goal.x - held.at.x, y: held.tip.y + seen.goal.y - held.at.y });
      await key("keyUp", "Digit1");
    } else {
      await press(seen.say.startsWith("Right") ? "Digit2" : "Digit1");
      if (seen.say.startsWith("Double")) {
        await wait(60);
        await press("Digit1");
      }
    }
    await finished(seen.count);
  }
  const rows = await table();
  assert.equal(rows.length, 2);
  // The table fits beside the settings.
  assert.ok(await ask(`(() => { const box = document.getElementById("results"); return box.scrollWidth <= box.clientWidth; })()`));
  assert.equal(rows[1][1], "PowerFinger, Steady Off, own mouse");
  assert.deepEqual(rows[1].slice(7), ["0", "0", "0", "0 px", "23 of 23"]);
  assert.equal(await ask("document.pointerLockElement"), null);
  assert.deepEqual(problems, []);
});

test("any key can be a switch, and two switches never share one", limits, async () => {
  const shown = () => ask(`[...document.querySelectorAll("[data-switch]")].map((one) => one.textContent)`);
  const change = async (index, code, letter) => {
    await ask(`document.querySelectorAll("[data-switch]")[${index}].id = "chosen"`);
    await choose("chosen");
    assert.equal((await shown())[index], "Press it now");
    await key("keyDown", code, letter);
    await key("keyUp", code, letter);
    await ask(`document.getElementById("chosen").removeAttribute("id")`);
  };
  await change(0, "Space", " ");
  assert.deepEqual(await shown(), ["Key: Space", "Key: 2", "Key: 3"]);
  await change(0, "Digit2", "2");
  assert.deepEqual(await shown(), ["Key: 2", "Key: Space", "Key: 3"]);
  await change(1, "Digit1", "1");
  await change(0, "Digit1", "1");
  assert.deepEqual(await shown(), ["Key: 1", "Key: 2", "Key: 3"]);
});

test("switch 3 holds the pointer, letters turn dials, arrows don't, and Esc stops", limits, async () => {
  await choose("practice");
  await until(`document.pointerLockElement?.id === "arena"`);
  const { tip } = await look();
  await key("keyDown", "Digit3", "3");
  await wait(40);
  await moveTo(mouse.x + 200, mouse.y);
  await wait(60);
  assert.deepEqual((await look()).tip, tip);
  await key("keyUp", "Digit3");
  await wait(400);
  await moveTo(mouse.x + 50, mouse.y);
  await wait(60);
  assert.ok(Math.abs((await look()).tip.x - tip.x - 50) <= 1);

  const dial = (name) => ask(`document.querySelector('[data-dial="${name}"] output').value`);
  await key("keyDown", "ArrowUp");
  await key("keyDown", "ArrowDown");
  await key("keyDown", "ArrowUp");
  assert.equal(await dial("speed"), "× 1.00");
  for (let i = 0; i < 10; i++) await key("keyDown", "KeyQ", "q"); // from 50 to 100
  assert.equal(await dial("speed"), "× 4.00");
  await wait(40);
  await moveTo(mouse.x - 50, mouse.y);
  await wait(60);
  assert.ok(Math.abs((await look()).tip.x - tip.x + 150) <= 2);

  await key("keyDown", "Escape");
  await until(`document.getElementById("say").textContent === "Results so far"`);
  assert.equal((await table()).length, 2); // practice isn't kept
  assert.deepEqual(problems, []);
});

test("the scroll task says what to do, and answers the smallest turn of the wheel", limits, async () => {
  await choose("practice");
  await until(`document.pointerLockElement?.id === "arena"`);
  for (let i = 0; i < 4; i++) await key("keyDown", "KeyN", "n");
  await redrawn();
  const state = () => ask(`({ say: document.getElementById("say").textContent, how: document.getElementById("how").textContent,
    top: document.querySelector("#scene svg rect").getAttribute("y"), arrow: !!document.querySelector("#scene > path") })`);
  const first = await state();
  const up = first.say.startsWith("Scroll up");
  assert.match(first.say, /^Scroll (up|down) until you see an orange row$/);
  assert.match(first.how, up ? /hold 2 and slide the mouse away from you/ : /hold 2 and slide the mouse towards you/);
  assert.ok(first.arrow);

  const turn = (pixels) => send("Input.dispatchMouseEvent",
    { type: "mouseWheel", x: mouse.x, y: mouse.y, deltaX: 0, deltaY: up ? -pixels : pixels });
  await turn(4);
  await wait(60);
  await redrawn();
  assert.notEqual((await state()).top, first.top);
  for (let i = 0; i < 40 && (await state()).say.startsWith("Scroll"); i++) {
    await turn(40);
    await redrawn();
  }
  const last = await state();
  assert.deepEqual([last.say, last.how, last.arrow], ["Click the orange row", "Click the mouse, or press 1.", false]);

  for (let i = 0; i < 6; i++) await key("keyDown", "KeyR", "r");
  await wait(60);
  const spots = new Set();
  for (let i = 0; i < 12; i++) {
    spots.add((await look()).tip.x);
    await wait(20);
  }
  assert.ok(spots.size > 5); // it shakes by itself
  for (let i = 0; i < 6; i++) await key("keyDown", "KeyF", "f");
  await key("keyDown", "Escape");
  await until("!document.pointerLockElement");
  assert.deepEqual(problems, []);
});

test("skipping the last task ends the round", limits, async () => {
  await choose("normal");
  for (let i = 0; i < 23; i++) {
    await key("keyDown", "KeyN", "n");
    await key("keyUp", "KeyN");
  }
  await until(`document.getElementById("say").textContent === "Results so far"`);
  assert.equal((await table())[2].at(-1), "0 of 23");
  assert.deepEqual(problems, []);
});

test("the page warns about the cursor, and can't send anything", limits, async () => {
  assert.match(await ask(`document.getElementById("takes").innerText`), /take over your cursor\. Esc gives it back/);
  const blocked = await ask(`new Promise((done) => {
    document.addEventListener("securitypolicyviolation", (event) => done(event.effectiveDirective), { once: true });
    fetch("https://example.com/").then(() => done("sent"), () => {});
  })`);
  assert.equal(blocked, "connect-src");
});

test("a phone or a narrow window is told what it needs", limits, async () => {
  const shows = (parts) => until(`["computer", "setup", "stage"]
    .filter((id) => document.getElementById(id).getClientRects().length).join() === "${parts}"`);
  await shows("setup,stage");
  await send("Emulation.setDeviceMetricsOverride", { width: 390, height: 800, deviceScaleFactor: 2, mobile: false });
  await shows("computer");
  await send("Emulation.clearDeviceMetricsOverride");
  await shows("setup,stage");
});

test("saved results replay to the same clicks", limits, async () => {
  await choose("save");
  let name;
  for (let i = 0; i < 200 && !name; i++) {
    await wait(20);
    name = readdirSync(folder).find((one) => one.startsWith("powerfinger-") && one.endsWith(".json"));
  }
  const { runs, notes } = JSON.parse(readFileSync(join(folder, name), "utf8"));
  assert.deepEqual(runs.map((one) => [one.way, one.person, one.finished]),
    [["normal", "A", true], ["powerfinger", "A", true], ["normal", "A", true]]);
  assert.equal(runs[1].acceleration, "off");
  assert.equal(notes, "n");
  assert.deepEqual([runs[1].steady, runs[1].pretendShake, runs[0].steady], ["Off", 0, undefined]);

  const core = await loadCore(readFileSync(new URL("../../build/laptop/core.wasm", import.meta.url)));
  const events = replay(core, runs[1].input, runs[1].input.at(-1)[0] + 1000);
  const presses = (which) => events.filter((one) => one.type === "down" && one.button === which).length;
  assert.equal(presses("left"), 23); // 10 clicks, 3 double-clicks, 4 drags and 3 rows
  assert.equal(presses("right"), 3);
  // Clicking Notes during the normal round must not inject an unmatched mouseup.
  assert.equal(
    runs[0].input.filter(([, kind]) => kind === "left up").length,
    runs[0].input.filter(([, kind]) => kind === "left down").length,
  );
});

test("a double-click that fails says why, and marks the folder", limits, async () => {
  await choose("normal");
  await key("keyDown", "KeyN", "n");
  for (let i = 0; i < 9; i++) await key("keyDown", "KeyN", "n");
  await redrawn();
  const how = () => ask(`document.getElementById("how").textContent`);
  const marked = () => ask(`!!document.querySelector("#scene > rect")`);
  const { say, at } = await look();
  assert.equal(say, "Double-click the folder");
  assert.equal(await marked(), false);
  await moveTo(at.x, at.y);
  await click();
  await redrawn();
  assert.equal(await marked(), true);
  await moveTo(at.x + 15, at.y);
  await click();
  await redrawn();
  assert.equal(await how(), "The pointer moved between the clicks.");
  await wait(950);
  await click();
  await redrawn();
  assert.equal(await how(), "Do it the way you usually would.");
  await wait(950);
  await click();
  await redrawn();
  assert.equal(await how(), "Only one click came through in time. Try a different speed.");
  await key("keyDown", "Escape");
  await until(`document.getElementById("say").textContent === "Results so far"`);
  assert.deepEqual(problems, []);
});

test("starting cancels switch remapping, modified keys are ignored, and Esc works from notes", limits, async () => {
  // Click a switch button to enter remapping mode, then start a round without pressing a key.
  await ask(`document.querySelectorAll("[data-switch]")[0].id = "remap"`);
  await choose("remap");
  assert.equal(await ask(`document.getElementById("remap").textContent`), "Press it now");
  await choose("practice");
  await until(`document.pointerLockElement?.id === "arena"`);
  assert.equal(await ask(`document.getElementById("remap").textContent`), "Key: 1");
  await ask(`document.getElementById("remap").removeAttribute("id")`);

  // Ctrl+A (speed down from max), Ctrl+W (steady up from off), and Ctrl+N must not turn dials or skip tasks.
  const speedBefore = await ask(`document.querySelector('[data-dial="speed"] output').value`);
  const steadyBefore = await ask(`document.querySelector('[data-dial="steady"] output').value`);
  assert.notEqual(speedBefore, "× 0.25");
  assert.equal(steadyBefore, "Off");
  const sayBefore = (await look()).say;
  await send("Input.dispatchKeyEvent", { type: "keyDown", code: "KeyA", key: "a", modifiers: 2 });
  await send("Input.dispatchKeyEvent", { type: "keyUp", code: "KeyA", key: "a", modifiers: 2 });
  await send("Input.dispatchKeyEvent", { type: "keyDown", code: "KeyW", key: "w", modifiers: 2 });
  await send("Input.dispatchKeyEvent", { type: "keyUp", code: "KeyW", key: "w", modifiers: 2 });
  await send("Input.dispatchKeyEvent", { type: "keyDown", code: "KeyN", key: "n", modifiers: 2 });
  await send("Input.dispatchKeyEvent", { type: "keyUp", code: "KeyN", key: "n", modifiers: 2 });
  await redrawn();
  assert.equal(await ask(`document.querySelector('[data-dial="speed"] output').value`), speedBefore);
  assert.equal(await ask(`document.querySelector('[data-dial="steady"] output').value`), steadyBefore);
  assert.equal((await look()).say, sayBefore);

  // Drag lock light exposes an accessible status label when off and when locked on.
  await key("keyDown", "Escape");
  await until(`document.getElementById("say").textContent === "Results so far"`);
  await choose("dragLock");
  await choose("practice");
  await until(`document.pointerLockElement?.id === "arena"`);
  assert.equal(await ask(`document.getElementById("light").getAttribute("aria-label")`), "Drag lock off");
  await key("keyDown", "Digit1", "1");
  await until(`document.getElementById("light").getAttribute("aria-label") === "Drag lock on"`);
  await key("keyUp", "Digit1");
  await key("keyDown", "Escape");
  await until(`document.getElementById("say").textContent === "Results so far"`);
  assert.equal(await ask(`document.getElementById("light").getAttribute("aria-label")`), "Drag lock off");
  await choose("dragLock");

  // In a normal round, focusing notes lets Esc stop cleanly without corrupting the round.
  await choose("normal");
  await choose("notes");
  await key("keyDown", "Escape");
  await until(`document.getElementById("say").textContent === "Results so far"`);
  assert.deepEqual(problems, []);
});

test("Chrome hands over the real mouse with acceleration off, and gives it back", realLimits, async () => {
  await choose("practice");
  await until(`document.pointerLockElement?.id === "arena"`);
  assert.equal(await ask(`document.getElementById("warning").textContent`), "");
  await key("keyDown", "Escape");
  await until("!document.pointerLockElement");
  assert.deepEqual(problems, []);
});
