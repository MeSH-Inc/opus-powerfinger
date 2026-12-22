// SPDX-License-Identifier: MIT
// Shared by the test files. Each test starts the real firmware on its own board.
import assert from 'node:assert/strict';
import { afterEach } from 'node:test';
import { Board } from './board.mjs';

export const LEFT = 1;
export const RIGHT = 2;
export const COUNTS_PER_MM = 3200 / 25.4;

let boards = [];
export function start(options) {
  const board = new Board(options);
  boards.push(board);
  return board.start();
}

// True of every run, whatever it was testing.
afterEach(() => {
  for (const b of boards) {
    assert.deepEqual(b.sensor.problems, [], 'sensor wiring rules');
    assert.ok(b.sensor.fastestClockNs >= 500, 'sensor clock is 2 MHz at most');
    assert.deepEqual([...b.ignored].filter((s) => s.startsWith('RP2040:')), [],
      'stray memory accesses');
    if (!b.mayRestart) assert.deepEqual(b.restarts, [], 'watchdog');
  }
  boards = [];
});

export function near(actual, expected, slack, what) {
  assert.ok(Math.abs(actual - expected) <= slack,
    `${what}: ${actual}, expected ${expected} ± ${slack}`);
}

/** Slides and returns how far the pointer went. */
export function travel(b, dx, dy, ms) {
  const { x, y } = b.computer;
  b.slide(dx, dy, ms).run(30);
  return { x: b.computer.x - x, y: b.computer.y - y };
}

/** The buttons in order, without repeats. */
export const presses = (b) =>
  b.computer.reports.filter((r) => r.changed).map((r) => r.buttons);
