// SPDX-License-Identifier: MIT
// Draws shaky-line.svg. Both halves of the line are what the real core/ sends
// to the computer for the same made-up hand with the same made-up shake. Steady
// is off before the box and full after it, and both are drawn at one scale.
//
// It plays once, at real speed. Without its animation it is the finished
// picture, which is what people who ask for less motion get.
import { readFileSync, writeFileSync } from "node:fs";
import { Device, loadCore } from "../laptop/device.js";

const core = await loadCore(readFileSync(new URL("../build/laptop/core.wasm", import.meta.url)));
const WIDTH = 1600, HEIGHT = 620;
const START = { x: 262, y: 404 }; // where the mouse's cable begins
const END = { x: 1402, y: 186 }; // the target
const BOX = { x: 610, y: 166, width: 440, height: 276 };
const MIDDLE = BOX.x + BOX.width / 2;
const SECONDS = 4, SETTLE = 0.6;
const SHAKE = 26; // pixels each way, before ZOOM
const ZOOM = 1.7; // how big one pixel of the pointer's movement is drawn

// Where the hand means to be, from 0 to 1 along the way.
function meant(along) {
  const ease = along < 0.8 ? along * 1.05 : 0.84 + 0.16 * (1 - (1 - (along - 0.8) / 0.2) ** 1.3125);

  return {
    x: START.x + (END.x - START.x) * ease,
    y: START.y + (END.y - START.y) * ease + 48 * Math.sin(2 * Math.PI * ease),
  };
}

// A made-up shake near 6 Hz, mostly up and down, because a line can't show a
// shake along its own direction. It grows over the first half second.
function shake(ms) {
  const size = SHAKE * Math.min(1, ms / 500);
  const wave = (hertz, start) => Math.sin(2 * Math.PI * (hertz * ms / 1000 + start));

  return {
    x: size * 0.25 * wave(5.1, 0.3),
    y: size * (0.75 * wave(6, 0) + 0.25 * wave(8.3, 0.4)),
  };
}

function trace(steady) {
  const device = new Device(core, {
    speed: 0.5, steady, holdStill: 0, mouseButtons: true, dragLock: false,
  });
  const hand = (ms) => {
    const { x, y } = meant(Math.min(1, ms / (SECONDS * 1000)));
    const off = shake(ms);

    return { x: x / ZOOM + off.x, y: y / ZOOM + off.y };
  };
  let before = hand(0);
  for (let ms = 1; ms <= (SECONDS + SETTLE) * 1000; ms++) {
    const now = hand(ms);

    device.input(ms, "move", now.x - before.x, now.y - before.y);
    before = now;
  }
  // Movement comes in whole pixels, so each point is the middle of 20 ms of it.
  const events = device.run((SECONDS + SETTLE) * 1000).filter((one) => one.type === "move");
  const at = { ...START };
  const points = [{ ...START, ms: 0 }];
  for (let ms = 1, i = 0; ms <= (SECONDS + SETTLE) * 1000; ms += 20) {
    const sum = { x: 0, y: 0, ms: ms + 9 };

    for (let k = 0; k < 20; k++) {
      for (; i < events.length && events[i].ms <= ms + k; i++) {
        at.x += events[i].dx * ZOOM;
        at.y += events[i].dy * ZOOM;
      }
      sum.x += at.x / 20;
      sum.y += at.y / 20;
    }
    points.push(sum);
  }
  return points;
}

// The furthest the line gets from where the hand meant to go.
function stray(points) {
  const line = Array.from({ length: 2001 }, (_, i) => meant(i / 2000));

  return Math.max(...points.map((one) => Math.min(...line.map((two) => Math.hypot(one.x - two.x, one.y - two.y))))) / ZOOM;
}

// A smooth curve through the points.
function curve(points) {
  const show = ({ x, y }) => `${x.toFixed(1)} ${y.toFixed(1)}`;
  const at = (i) => points[Math.max(0, Math.min(points.length - 1, i))];
  let path = `M${show(points[0])}`;

  for (let i = 0; i < points.length - 1; i++) {
    const [a, b, c, d] = [at(i - 1), at(i), at(i + 1), at(i + 2)];
    path += `C${show({ x: b.x + (c.x - a.x) / 6, y: b.y + (c.y - a.y) / 6 })} ` +
            `${show({ x: c.x - (d.x - b.x) / 6, y: c.y - (d.y - b.y) / 6 })} ${show(c)}`;
  }
  return path;
}

const off = trace(0), full = trace(1);
const shaky = off.slice(0, off.findIndex((one) => one.x > MIDDLE) + 1);
// It stops once the pointer has arrived.
const there = full.findIndex((one) => Math.hypot(one.x - END.x, one.y - END.y) < 12);
const steady = full.slice(full.findIndex((one) => one.x > MIDDLE), there + 1);
const tip = steady.at(-1);

/* ---- Movement ---- */

const ARRIVES = tip.ms;
const LENGTH = ARRIVES + 450; // time for the hand to fade and the target to answer
const WAIT = 300;
const percent = (ms) => `${(100 * ms / LENGTH).toFixed(2)}%`;
const move = ({ x, y }) => `transform:translate(${x.toFixed(1)}px,${y.toFixed(1)}px)`;

// How much of a line is drawn at each of its points, out of 1000. This follows
// the curve itself, which is a little longer than straight lines between them.
function drawn(points) {
  const lengths = [0];

  for (let i = 0; i < points.length - 1; i++) {
    const [a, b, c, d] = [points[Math.max(0, i - 1)], points[i], points[i + 1], points[Math.min(points.length - 1, i + 2)]];
    const on = (t, axis) => {
      const [p, q] = [b[axis] + (c[axis] - a[axis]) / 6, c[axis] - (d[axis] - b[axis]) / 6];
      return (1 - t) ** 3 * b[axis] + 3 * (1 - t) ** 2 * t * p + 3 * (1 - t) * t * t * q + t ** 3 * c[axis];
    };
    let sum = 0;
    for (let k = 0; k < 8; k++) sum += Math.hypot(on((k + 1) / 8, "x") - on(k / 8, "x"), on((k + 1) / 8, "y") - on(k / 8, "y"));
    lengths.push(lengths[i] + sum);
  }
  return lengths.map((one) => 1000 * one / lengths.at(-1));
}

function lineFrames(points) {
  const parts = drawn(points);
  const first = percent(points[0].ms);

  return `0%,${first}{stroke-dashoffset:1000;opacity:0}` +
    points.slice(1).map((one, i) => `${percent(one.ms)}{stroke-dashoffset:${(1000 - parts[i + 1]).toFixed(1)};opacity:1}`).join("") +
    "100%{stroke-dashoffset:0;opacity:1}";
}

// The hand is where the pointer would be without steadying. It shows once it is
// past the box, and fades when the pointer arrives.
const hand = off.filter((one) => one.x > MIDDLE && one.ms <= LENGTH);
const handFrames = `0%,${percent(hand[0].ms - 1)}{${move(hand[0])};opacity:0}` +
  hand.map((one) => `${percent(one.ms)}{${move(one)};opacity:${Math.max(0, Math.min(1, 1 - (one.ms - ARRIVES) / 300)).toFixed(2)}}`).join("") +
  `100%{${move(hand.at(-1))};opacity:0}`;

// The pointer fades as it goes into the box, so that none of it shows below.
const within = (value) => Math.max(0, Math.min(1, value));
const outside = ({ x }) => within(x < MIDDLE ? (BOX.x + 6 - x) / 24 : (x - BOX.x - BOX.width + 18) / 24);
const pointerFrames = [...shaky, ...steady].map((one) =>
  `${percent(one.ms)}{${move(one)};opacity:${outside(one).toFixed(2)}}`).join("") + `100%{${move(tip)};opacity:1}`;

// While the line is inside the box, Steady turns from off to full, because that
// is the difference between the two halves.
const enters = shaky.find((one) => one.x > BOX.x).ms + 100;
const leaves = steady.find((one) => one.x > BOX.x + BOX.width).ms - 100;
const TICKS = 11;
const tickFrames = Array.from({ length: TICKS }, (_, i) => {
  const lit = enters + (leaves - enters) * i / (TICKS - 1);

  return `@keyframes tick${i} { 0%,${percent(lit - 40)}{stroke-opacity:.3} ${percent(lit)},100%{stroke-opacity:1} }`;
}).slice(1).join("\n  ");

const style = `
  .line { stroke-dasharray: 1000; }
  .hand { opacity: 0; }
  @media (prefers-reduced-motion: no-preference) {
    .line, .hand, .pointer, .target { animation: ${LENGTH}ms linear ${WAIT}ms backwards; }
    .shaky { animation-name: shaky; }
    .steady { animation-name: steady; }
    .hand { animation-name: hand; }
    .pointer { animation-name: pointer; }
    .target { animation-name: target; }
    .turning .mark, .turning .tick { animation: turn ${LENGTH}ms linear ${WAIT}ms backwards; }
${Array.from({ length: TICKS - 1 }, (_, i) => `    .turning .tick:nth-child(${i + 2}) { animation-name: tick${i + 1}; }`).join("\n")}
    .turning .tick:first-child { animation: none; }
  }
  @keyframes turn { 0%,${percent(enters)}{transform:rotate(-135deg)} ${percent(leaves)},100%{transform:rotate(135deg)} }
  ${tickFrames}
  @keyframes shaky { ${lineFrames(shaky)} }
  @keyframes steady { ${lineFrames(steady)} }
  @keyframes hand { ${handFrames} }
  @keyframes pointer { ${pointerFrames} }
  @keyframes target { 0%,${percent(ARRIVES)}{transform:scale(1)} ${percent(ARRIVES + 170)}{transform:scale(1.12)} 100%{transform:scale(1)} }
`;

const INK = "#1d2a36", CREAM = "#fff8ec", ORANGE = "#e0601a", BLUE = "#23689b";
const PEACH = "#fbdcc2", SKY = "#cfe3ee";

// A big dial. Its mark turns from -135 to 135 degrees.
function dial(x, name, value, colour, kind = "") {
  const y = BOX.y + 148;
  const ticks = Array.from({ length: TICKS }, (_, i) => {
    const angle = -135 + 27 * i;
    return `<path class="tick" d="M0 -53V-61" transform="rotate(${angle})" stroke="${CREAM}" stroke-opacity="${angle <= -135 + 270 * value + 1 ? 1 : 0.3}"/>`;
  }).join("");

  return `<g transform="translate(${x} ${y})" class="${kind}">
    <g stroke-width="4" stroke-linecap="round">${ticks}</g>
    <circle cy="5" r="43" fill="#0e1720"/>
    <circle r="43" fill="${CREAM}"/>
    <circle r="32" fill="#f3e6d2"/>
    <path class="mark" d="M0 -13V-34" style="transform:rotate(${-135 + 270 * value}deg)" stroke="${colour}" stroke-width="9" stroke-linecap="round"/>
    <text y="92" text-anchor="middle" fill="${CREAM}" font-size="21" font-weight="600">${name}</text>
  </g>`;
}

const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${WIDTH} ${HEIGHT}" width="${WIDTH}" height="${HEIGHT}" role="img" aria-labelledby="title" font-family="'Avenir Next', 'Segoe UI', Helvetica, Arial, sans-serif">
<title id="title">A shaky orange line leaves a mouse, goes through the PowerFinger box, and comes out as a calm blue line that reaches its target.</title>
<!-- Made by shaky-line.mjs from the output of core/. -->
<style>${style}</style>
<defs><clipPath id="card"><rect width="${WIDTH}" height="${HEIGHT}" rx="36"/></clipPath></defs>
<g clip-path="url(#card)">
  <rect width="${WIDTH}" height="${HEIGHT}" fill="${PEACH}"/>
  <rect x="${MIDDLE}" width="${WIDTH - MIDDLE}" height="${HEIGHT}" fill="${SKY}"/>

  <g fill="none" stroke-width="12" stroke-linecap="round" stroke-linejoin="round">
    <g transform="translate(${END.x} ${END.y})"><g class="target">
      <circle r="84" stroke="#fff" stroke-width="20"/>
      <circle r="44" fill="#fff" stroke="none"/>
    </g></g>
    <path class="line shaky" pathLength="1000" d="${curve(shaky)}" stroke="${ORANGE}"/>
    <path class="line steady" pathLength="1000" d="${curve(steady)}" stroke="${BLUE}"/>
  </g>
  <g class="pointer" style="${move(tip)}">
    <path transform="rotate(-6) scale(2.5)" d="M0 0V24L6 18.5L10 28L14.5 26L10.5 17H18.5Z" fill="${INK}" stroke="#fff" stroke-width="2" stroke-linejoin="round"/>
  </g>
  <g class="hand"><circle r="12" fill="${ORANGE}" stroke="#fff" stroke-width="3"/></g>

  <g transform="translate(162 ${START.y})">
    <rect x="-108" y="-56" width="208" height="124" rx="60" fill="${INK}" fill-opacity=".16"/>
    <rect x="-108" y="-64" width="208" height="124" rx="60" fill="${CREAM}"/>
    <path d="M34 -64V60M34 -2H100" stroke="${INK}" stroke-opacity=".22" stroke-width="4"/>
    <rect x="50" y="-11" width="34" height="18" rx="9" fill="${INK}"/>
  </g>

  <rect x="${BOX.x}" y="${BOX.y + 16}" width="${BOX.width}" height="${BOX.height}" rx="34" fill="${INK}" fill-opacity=".2"/>
  <rect x="${BOX.x}" y="${BOX.y}" width="${BOX.width}" height="${BOX.height}" rx="34" fill="${INK}"/>
  <text x="${BOX.x + 32}" y="${BOX.y + 48}" fill="${CREAM}" font-size="25" font-weight="700">PowerFinger</text>
  <circle cx="${BOX.x + BOX.width - 40}" cy="${BOX.y + 40}" r="8" fill="${ORANGE}" fill-opacity=".35"/>
  ${dial(MIDDLE - 138, "Speed", 0.5, INK)}
  ${dial(MIDDLE, "Steady", 1, BLUE, "turning")}
  ${dial(MIDDLE + 138, "Hold still", 0, INK)}

  <text x="${WIDTH - 40}" y="${HEIGHT - 32}" text-anchor="end" font-size="21" fill="${INK}" fill-opacity=".8">Concept. Simulated shake, real PowerFinger code.</text>
</g>
</svg>
`;
writeFileSync(new URL("shaky-line.svg", import.meta.url), svg);
console.log(`Plays once, for ${((WAIT + LENGTH) / 1000).toFixed(1)} s`);
console.log(`Strays up to ${stray(shaky).toFixed(0)} pixels before the box and ${stray(steady).toFixed(0)} after it`);
