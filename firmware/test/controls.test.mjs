// SPDX-License-Identifier: MIT
// Switches, clicks and the order in which the computer gets them.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { PIN } from './board.mjs';
import {
  COUNTS_PER_MM, LEFT, RIGHT, presses, start,
} from './helpers.mjs';

test('each switch does its job', () => {
  const b = start();
  for (const [name, button] of [['puck', LEFT], ['switch1', LEFT]]) {
    b.close(name);
    b.run(30);
    assert.equal(b.computer.buttons, button, name);
    b.open(name);
    b.run(40);
    assert.equal(b.computer.buttons, 0, name);
  }
  b.close('switch2');
  b.run(100);
  assert.equal(b.computer.buttons, 0, 'switch 2 waits for the release');
  b.open('switch2');
  b.run(40);
  assert.equal(b.computer.buttons, RIGHT);
  b.run(60);
  assert.equal(b.computer.buttons, 0);
});

test('switch 2 and a slide scroll, down when towards you', () => {
  const b = start();
  b.close('switch2');
  b.run(30);
  b.slide(0, 10 * COUNTS_PER_MM, 100).run(30);
  b.open('switch2');
  b.run(100);
  assert.equal(b.computer.wheel, -4, 'one step per 2 mm after the first');
  assert.deepEqual(presses(b), []);
  assert.equal(b.computer.y, 0);
});

test('the Puck click switch turns off only the puck', () => {
  const b = start({ puckClick: false });
  b.close('puck');
  b.run(50);
  assert.equal(b.computer.buttons, 0);
  b.close('switch1');
  b.run(30);
  assert.equal(b.computer.buttons, LEFT);
});

test('the Drag lock switch keeps the button down and lights the light', () => {
  const b = start({ dragLock: true });
  b.close('switch1');
  b.run(1100);
  b.open('switch1');
  b.run(100);
  assert.equal(b.computer.buttons, LEFT);
  assert.equal(b.light, true);
  b.close('switch1');
  b.run(30);
  assert.equal(b.computer.buttons, 0);
  assert.equal(b.light, false);
});

test('the Hold still dial clicks after a wait', () => {
  const b = start({ holdStill: 1 });
  b.slide(5 * COUNTS_PER_MM, 0, 50);
  b.run(400);
  assert.deepEqual(presses(b), []);
  b.run(300);
  assert.deepEqual(presses(b), [LEFT, 0]);
});

test('a switch closed at power-up does nothing until it opens', () => {
  const b = start({ closed: ['switch1'] });
  b.run(200);
  assert.deepEqual(presses(b), []);
  b.open('switch1');
  b.run(50);
  b.close('switch1');
  b.run(30);
  assert.equal(b.computer.buttons, LEFT);
});

test('loose wires read as off', () => {
  const { chip: { gpio } } = start();
  for (const name of ['puck', 'switch1', 'switch2', 'dragLock', 'puckClick']) {
    assert.ok(gpio[PIN[name]].pullupEnabled, name);
  }
  for (const name of ['speed', 'steady', 'holdStill']) {
    assert.ok(gpio[PIN[name]].pulldownEnabled && !gpio[PIN[name]].pullupEnabled, name);
  }
});

test('a busy computer gets every click, in order and in the right place', () => {
  const b = start();
  b.computer.asking = false;
  for (let i = 0; i < 3; i++) {
    b.slide(400, 0, 40).run(20);
    b.close('switch1');
    b.run(30);
    b.open('switch1');
    b.run(350);
  }
  assert.equal(b.computer.reports.length, 1);
  b.computer.asking = true;
  b.run(50);
  const at = [];
  let x = 0;
  for (const r of b.computer.reports) {
    x += r.dx;
    if (r.changed) {
      at.push([r.buttons, Math.round(x / 10) * 10]);
      assert.deepEqual([r.dx, r.dy, r.wheel], [0, 0, 0], 'a click does not move');
    }
  }
  assert.deepEqual(at,
    [[LEFT, 400], [0, 400], [LEFT, 800], [0, 800], [LEFT, 1200], [0, 1200]]);
});
