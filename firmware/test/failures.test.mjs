// SPDX-License-Identifier: MIT
// What happens when something breaks, sleeps or restarts.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import {
  LEFT, near, start, travel,
} from './helpers.mjs';

/** Counts how often the light changes in a time. */
function blinks(b, ms) {
  let changes = 0;
  let was = b.light;
  for (let i = 0; i < ms; i += 5) {
    b.run(5);
    if (b.light !== was) changes++;
    was = b.light;
  }
  return changes;
}

for (const [what, wreck, mend] of [
  ['unplugged', (s) => { s.wiring = 'unplugged'; }, (s) => { s.powerUp(); s.wiring = 'ok'; }],
  ['shorted', (s) => { s.wiring = 'low'; }, (s) => { s.powerUp(); s.wiring = 'ok'; }],
  ['restarted by a power dip', (s) => { s.powerUp(); }, () => {}],
]) {
  test(`a sensor that is ${what} is noticed and started again`, () => {
    const b = start();
    b.close('switch1');
    b.run(30);
    wreck(b.sensor);
    b.run(120);
    assert.deepEqual([b.computer.x, b.computer.y], [0, 0], 'no false movement');
    assert.equal(b.computer.buttons, LEFT, 'the switch still holds');
    b.open('switch1');
    b.run(40);
    assert.equal(b.computer.buttons, 0, 'and still lets go');

    if (b.sensor.wiring !== 'ok') {
      assert.ok(blinks(b, 3000) >= 5, 'the light blinks once a second');
    }
    mend(b.sensor);
    b.run(1100);
    assert.equal(b.sensor.cpi, 3200, 'set up again');
    b.run(300);
    near(travel(b, 500, 0, 50).x, 500, 2, 'moves again');
    assert.equal(b.light, false);
  });
}

test('the switches work with no sensor at all, and it can be added later', () => {
  const b = start({ sensor: 'unplugged' });
  b.close('switch1');
  b.run(30);
  assert.equal(b.computer.buttons, LEFT);
  b.open('switch1');
  b.run(1500);
  b.sensor.powerUp();
  b.sensor.wiring = 'ok';
  b.run(1100);
  near(travel(b, 500, 0, 50).x, 500, 2, 'moves');
});

test('switches do not pause while the sensor restarts', () => {
  const b = start({ sensor: 'unplugged' });
  for (let i = 0; i < 25; i++) {
    b.close('switch1');
    const wait = b.until(() => b.computer.buttons === LEFT, 50, 'press');
    assert.ok(wait <= 12, `press took ${wait} ms`);
    b.open('switch1');
    b.run(43);
  }
});

test('sleep lets go of everything, and waking starts afresh', () => {
  const b = start({ dragLock: true });
  b.close('switch1');
  b.run(1100);
  assert.equal(b.computer.buttons, LEFT);
  b.computer.sleep();
  b.slide(500, 0, 300);
  b.computer.wake();
  b.run(100);
  assert.equal(b.computer.buttons, 0, 'released, though the switch is still closed');
  assert.equal(b.computer.x, 0, 'movement while asleep is gone');
  b.open('switch1');
  b.run(50);
  b.close('switch1');
  b.run(30);
  assert.equal(b.computer.buttons, LEFT, 'and it works again');
});

test('the computer restarting starts the mouse afresh', () => {
  const b = start();
  b.close('switch1');
  b.run(30);
  b.computer.connect();
  b.until(() => b.computer.configured, 1000, 'second set-up');
  b.run(50);
  assert.equal(b.computer.buttons, 0);
  b.open('switch1');
  b.run(50);
  near(travel(b, 500, 0, 50).x, 500, 2, 'moves');
});

test('a program that stops is restarted within half a second', () => {
  const b = start();
  const { chip } = b;
  b.mayRestart = true;
  // An endless loop with interrupts off, in memory nothing uses.
  const trap = 0x20041000;
  chip.writeUint16(trap, 0xe7fe);
  chip.core.PM = true;
  chip.core.PC = trap;
  const wait = b.until(() => b.restarts.length, 1000, 'restart');
  assert.ok(wait <= 501, `${wait} ms`);
});
