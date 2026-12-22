// SPDX-License-Identifier: MIT
// USB, the sensor and the dials that change movement.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import {
  LEFT, near, start, travel,
} from './helpers.mjs';

test('the computer sees an ordinary mouse', () => {
  const { computer } = start();
  const [d, c] = [computer.device, computer.configuration];

  assert.equal(d[8] | (d[9] << 8), 0x1209);
  assert.equal(d[10] | (d[11] << 8), 0x0001);
  assert.deepEqual(computer.strings, ['PowerFinger', 'PowerFinger']);
  assert.equal(c[8] * 2, 100, 'milliamps');
  assert.equal(computer.interval, 1, 'ms between reports');
  assert.deepEqual(computer.refusals, [10], 'only the optional idle setting');

  // Adds up the fields: 48 bits, or 6 bytes.
  const r = computer.reportDescriptor;
  let [bits, size, count] = [0, 0, 0];
  for (let i = 0; i < r.length; i += 1 + [0, 1, 2, 4][r[i] & 3]) {
    if (r[i] === 0x75) size = r[i + 1];
    if (r[i] === 0x95) count = r[i + 1];
    if (r[i] === 0x81) bits += size * count;
  }
  assert.equal(bits, 48);
});

test('it says nothing while nothing happens', () => {
  const b = start();
  b.run(500);
  assert.equal(b.computer.reports.length, 1, 'just the first, all buttons up');
  assert.deepEqual([b.computer.buttons, b.computer.x, b.computer.y], [0, 0, 0]);
  assert.equal(b.light, false);
});

test('the computer can ask for the state at any time', () => {
  const b = start();
  let state;
  b.close('switch1');
  b.run(30);
  b.computer.askForReport((r) => { state = r; });
  b.run(20);
  assert.deepEqual(state, [LEFT, 0, 0, 0, 0, 0]);
});

test('the sensor is set to 3,200 counts per inch, awake, and read every ms', () => {
  const b = start();
  assert.equal(b.sensor.cpi, 3200);
  assert.equal(b.sensor.register(0x11), 0xfd);
  assert.equal(b.sensor.clockOn, false);
  const before = b.sensor.bursts;
  b.slide(5000, 5000, 1000);
  near(b.sensor.bursts - before, 1000, 5, 'reads in a second');
});

test('the pointer follows the puck', () => {
  const b = start();
  const right = travel(b, 1000, 0, 100);
  near(right.x, 1000, 2, 'right');
  near(right.y, 0, 0, 'right, y');
  const away = travel(b, 0, -600, 100);
  near(away.y, -600, 2, 'away from you is up');
  const back = travel(b, -1000, 600, 100);
  near(back.x, -1000, 2, 'left');
  near(back.y, 600, 2, 'towards you is down');
});

test('the largest movement the sensor can report arrives whole', () => {
  const b = start();
  const { x, y } = travel(b, 2047, -2048, 1);
  near(x, 2047, 2, 'x');
  near(y, -2048, 2, 'y');
});

test('the Speed dial sets the speed', () => {
  near(travel(start({ speed: 0 }), 2000, 0, 100).x, 200, 1, 'slowest');
  near(travel(start({ speed: 0.5 }), 2000, 0, 100).x, 632, 5, 'middle');
});

test('the Steady dial delays movement but loses none', () => {
  const b = start({ steady: 1 });
  b.slide(1000, 0, 50);
  assert.ok(b.computer.x < 600, `already at ${b.computer.x}`);
  b.run(1500);
  near(b.computer.x, 1000, 2, 'in the end');
});

test('turning a dial while running takes effect', () => {
  const b = start({ speed: 1 });
  b.dial('speed', 0);
  b.run(600);
  near(travel(b, 2000, 0, 100).x, 200, 4, 'now slowest');
});

test('movement reaches USB within 20 ms with Steady off', () => {
  const b = start();
  let worst = 0;
  for (let i = 0; i < 40; i++) {
    b.run(5 + i / 7); // every part of a millisecond
    const sent = b.computer.reports.length;
    b.sensor.move(50, 0);
    worst = Math.max(worst,
      b.until(() => b.computer.reports.length > sent, 50, 'report'));
  }
  assert.ok(worst <= 20, `${worst} ms`);
  console.log(`  slowest ${worst.toFixed(1)} ms, emulated and without the sensor's own delay`);
});

test('there is time to spare when everything happens at once', () => {
  const b = start({ speed: 0.7, steady: 0.5, holdStill: 0.5 });
  b.close('switch1');
  b.busyNs = 0;
  const [from, reads] = [b.now, b.sensor.bursts];
  b.slide(9000, 7000, 500);
  const busy = b.busyNs / 1e6 / (b.now - from);
  near(b.sensor.bursts - reads, 500, 3, 'reads');
  assert.ok(busy < 0.8, `${busy}`);
  console.log(`  processor busy ${Math.round(busy * 100)}% of the time, emulated`);
});

// The emulator does not count time spent waiting for flash memory.
test('it still works on a chip that takes twice as long', () => {
  const b = start({ slowness: 2 });
  near(travel(b, 3000, -2000, 300).x, 3000, 2, 'x');
  b.close('switch1');
  const wait = b.until(() => b.computer.buttons, 50, 'press');
  assert.ok(wait <= 20, `${wait} ms`);
});
