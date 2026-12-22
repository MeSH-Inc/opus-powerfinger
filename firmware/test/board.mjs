// SPDX-License-Identifier: MIT
// Runs the real firmware file in an emulated Pico, wired to a pretend sensor,
// switches, dials and computer. The sensor and computer follow their documents,
// not measurements, so passing here does not prove the hardware.
import { readFileSync } from 'node:fs';
import {
  RP2040,
  GPIOPinState,
} from '../../build/emulator/rp2040js/dist/esm/index.js';
import { SimulationClock } from '../../build/emulator/rp2040js/dist/esm/clock/simulation-clock.js';

const FIRMWARE = new URL('../../build/firmware/zephyr/zephyr.bin', import.meta.url);
const FLASH = 0x10000000;
const VECTORS = FLASH + 0x100; // after the boot stage that sets up flash
const CPU_HZ = 125e6;
const MS = 1e6; // the emulator's clock counts nanoseconds

export const PIN = {
  puck: 2, switch1: 3, switch2: 4, dragLock: 5, puckClick: 6,
  data: 16, select: 17, clock: 18, light: 25,
  speed: 26, steady: 27, holdStill: 28,
};

const isHigh = (pin) =>
  pin.value === GPIOPinState.High || pin.value === GPIOPinState.InputPullUp;
const isDriven = (pin) =>
  pin.value === GPIOPinState.High || pin.value === GPIOPinState.Low;

/**
 * ARM's SysTick timer. The emulator's own copy treats clearing the count as the
 * timer running out, which a real chip does not, and Zephyr then never gets on.
 */
class SysTick {
  static CYCLE = 1e9 / CPU_HZ;

  on = false;
  interrupts = false;
  ranOut = false;
  reload = 0;
  stoppedAt = 0;

  constructor({ ppb, core }, clock) {
    this.clock = clock;
    ppb.systickAlarm.enable = false;
    this.alarm = clock.createAlarm(() => {
      this.ranOut = true;
      if (this.interrupts) {
        core.pendingSystick = true;
        core.interruptsUpdated = true;
      }
      this.begin(this.reload);
    });
    const read = ppb.readUint32.bind(ppb);
    const write = ppb.writeUint32.bind(ppb);
    ppb.readUint32 = (offset) =>
      offset === 0x10 ? this.control() : offset === 0x14 ? this.reload
        : offset === 0x18 ? this.count() : read(offset);
    ppb.writeUint32 = (offset, value) => {
      if (offset === 0x10) this.setControl(value);
      else if (offset === 0x14) this.reload = value & 0xffffff;
      else if (offset === 0x18) this.clear();
      else write(offset, value);
    };
  }

  // The count is zero for one cycle, then runs from `load` down to zero.
  begin(load, cyclesGone = 0) {
    this.load = load;
    this.began = this.clock.nanos - cyclesGone * SysTick.CYCLE;
    this.alarm.schedule((load + 1 - cyclesGone) * SysTick.CYCLE);
  }

  count() {
    if (!this.on) return this.stoppedAt;
    const cycles = Math.floor((this.clock.nanos - this.began) / SysTick.CYCLE + 1e-3);
    return cycles <= 0 ? 0 : Math.max(0, this.load + 1 - cycles);
  }

  control() {
    const value = (this.ranOut << 16) | 4 | (this.interrupts << 1) | this.on;
    this.ranOut = false;
    return value;
  }

  setControl(value) {
    const on = Boolean(value & 1);
    this.interrupts = Boolean(value & 2);
    if (on && !this.on) {
      if (this.stoppedAt) this.begin(this.stoppedAt, 1);
      else this.begin(this.reload);
    } else if (!on && this.on) {
      this.stoppedAt = this.count();
      this.alarm.cancel();
    }
    this.on = on;
  }

  clear() {
    this.ranOut = false;
    this.stoppedAt = 0;
    if (this.on) this.begin(this.reload);
  }
}

/** A PMW3610 on one data wire: SPI mode 3, address first, top bit = write. */
class Sensor {
  problems = [];
  bursts = 0;
  resets = 0;
  fastestClockNs = Infinity;
  /** 'ok', 'unplugged', or 'low' for a data wire shorted to ground */
  wiring = 'ok';

  constructor(gpio, clock) {
    this.gpio = gpio;
    this.clock = clock;
    this.powerUp();
    gpio[PIN.select].addListener(() => this.onSelect());
    gpio[PIN.clock].addListener(() => this.onClock());
    gpio[PIN.data].addListener(() => this.release());
  }

  /** Power returns: every register goes back to its default. */
  powerUp() {
    this.pages = [new Map([[0x00, 0x3e], [0x11, 0x01], [0x1b, 0x02], [0x2d, 0x00]]),
      new Map([[0x05, 0x86]])];
    this.page = 0;
    this.clockOn = false;
    this.deaf = this.clock.nanos + 40 * MS;
    this.x = 0;
    this.y = 0;
    this.selected = false;
    this.bits = 0;
    this.drive = null;
  }

  move(dx, dy) {
    this.x += dx;
    this.y += dy;
  }

  get cpi() {
    return (this.pages[1].get(0x05) & 0x1f) * 200;
  }

  register(address) {
    return this.pages[0].get(address);
  }

  read(address) {
    if (this.clock.nanos < this.deaf) return 0x00;
    if (address === 0x12) return this.burst();
    if (address === 0x2d && this.observeFrom !== undefined &&
        this.clock.nanos - this.observeFrom > 5 * MS) return 0x0f;
    return this.pages[this.page].get(address) ?? 0x00;
  }

  burst() {
    this.bursts++;
    const clamp = (v) => Math.max(-2048, Math.min(2047, v));
    const x = clamp(this.x);
    const y = clamp(this.y);
    this.x -= x;
    this.y -= y;
    return [x || y ? 0x80 : 0, x & 0xff, y & 0xff,
      ((x >> 8) & 0xf) << 4 | ((y >> 8) & 0xf)];
  }

  write(address, value) {
    if (this.clock.nanos < this.deaf) {
      this.problems.push('written to while resetting');
    } else if (address === 0x3a && value === 0x5a) {
      this.powerUp();
      this.resets++;
      this.observeFrom = undefined;
      this.deaf = this.clock.nanos + 8 * MS;
    } else if (address === 0x41) {
      this.clockOn = value === 0xba;
      this.clockSince = this.clock.nanos;
    } else if (!this.clockOn || this.clock.nanos - this.clockSince < 0.25 * MS) {
      this.problems.push(`write to 0x${address.toString(16)} without its clock`);
    } else if (address === 0x7f) {
      this.page = value === 0xff ? 1 : 0;
    } else {
      if (address === 0x2d) this.observeFrom = this.clock.nanos;
      this.pages[this.page].set(address, value);
    }
  }

  onSelect() {
    this.selected = !isHigh(this.gpio[PIN.select]);
    if (this.selected) {
      this.bits = 0;
      this.shift = 0;
      this.address = null;
      this.lastEdge = this.clock.nanos;
      if (!isHigh(this.gpio[PIN.clock])) this.problems.push('selected with the clock low');
    } else if (this.bits % 8 !== 0) {
      this.problems.push('deselected in the middle of a byte');
    }
    this.drive = null;
    this.release();
  }

  onClock() {
    if (this.wiring !== 'ok' || !this.selected) return;
    const rising = isHigh(this.gpio[PIN.clock]);
    if (rising) {
      if (this.lastRise) {
        this.fastestClockNs = Math.min(this.fastestClockNs, this.clock.nanos - this.lastRise);
      }
      this.lastRise = this.clock.nanos;
      this.onRise();
    } else if (this.reply) {
      if (isDriven(this.gpio[PIN.data])) this.problems.push('both ends drive the data wire');
      const byte = this.reply[this.replyBit >> 3] ?? 0;
      this.drive = Boolean(byte & (0x80 >> (this.replyBit & 7)));
      this.replyBit++;
      this.release();
    }
  }

  onRise() {
    this.bits++;
    if (this.reply && this.address !== null) return;
    this.shift = ((this.shift << 1) | isHigh(this.gpio[PIN.data])) & 0xff;
    if (this.bits % 8 !== 0) return;
    if (this.address === null) {
      this.address = this.shift;
      if (!(this.address & 0x80)) {
        this.reply = [this.read(this.address)].flat();
        this.replyBit = 0;
      }
    } else {
      this.write(this.address & 0x7f, this.shift);
    }
  }

  /** Puts the right level on the wire, given who is driving it. */
  release() {
    const pin = this.gpio[PIN.data];
    if (!this.selected) this.reply = null;
    const level = this.wiring === 'low' ? false
      : isDriven(pin) ? isHigh(pin)
        : this.wiring === 'ok' && this.drive !== null ? this.drive
          : pin.pullupEnabled;
    if (pin.rawInputValue !== level) pin.setInputValue(level);
  }
}

/** A computer that sets up the mouse, then asks for a report every millisecond. */
class Computer {
  static POWERED = 1 << 0;
  static SUSPENDED = 1 << 4;
  static AVAILABLE = 1 << 10;
  static STALL = 1 << 11;

  buttons = 0;
  x = 0;
  y = 0;
  wheel = 0;
  reports = [];
  strings = [];
  refusals = [];
  configured = false;
  asleep = false;
  /** False makes a busy computer that stops asking but does not sleep. */
  asking = true;

  constructor(usb, dpram, clock) {
    this.usb = usb;
    this.dpram = dpram;
    this.clock = clock;
    this.steps = [];

    // The emulator finishes a transfer as soon as the device offers one. Wait
    // for the next poll instead, as USB does.
    this.finish = usb.DPRAMUpdated.bind(usb);
    this.refused = clock.createAlarm(() => this.endStep(true));
    usb.DPRAMUpdated = (offset, value) => {
      if (this.endpoint && offset === this.reportControl) return;
      if (offset === 0x80 && value & Computer.STALL && this.steps.length) {
        this.refused.schedule(10_000);
        return;
      }
      this.finish(offset, value);
    };
    // Zephyr clears the power and sleep signals by writing to them. The emulator
    // does not allow for that.
    const write = usb.writeUint32.bind(usb);
    usb.writeUint32 = (offset, value) => {
      if (offset === 0x50) {
        usb.sieStatus &= ~(usb.rawWriteValue & (Computer.POWERED | Computer.SUSPENDED));
      }
      write(offset, value);
    };
    usb.onUSBEnabled = () => this.connect();
    usb.onResetReceived = () => this.setUp();
    usb.onEndpointWrite = (endpoint, bytes) =>
      endpoint === 0 ? this.onControlIn(bytes) : this.onReport(bytes);
    usb.onEndpointRead = (endpoint) => {
      if (endpoint !== 0) return;
      this.statusReady = true;
      this.finishRead();
    };
    this.poll = clock.createAlarm(() => this.onFrame());
    this.poll.schedule(MS);
  }

  connect() {
    this.configured = false;
    this.endpoint = 0;
    this.usb.resetDevice();
  }

  get reportControl() {
    return 0x80 + this.endpoint * 8;
  }

  control(type, request, value, index, length, then) {
    this.steps.push({ type, request, value, index, length, then });
    if (this.steps.length === 1) this.startStep();
  }

  startStep() {
    const s = this.steps[0];
    this.received = [];
    this.statusReady = false;
    this.wanted = undefined;
    this.usb.sendSetupPacket(new Uint8Array([s.type, s.request,
      s.value & 0xff, s.value >> 8, s.index & 0xff, s.index >> 8,
      s.length & 0xff, s.length >> 8]));
  }

  onControlIn(bytes) {
    const s = this.steps[0];
    if (!s) return;
    this.received.push(...bytes);
    if (!(s.type & 0x80)) {
      this.endStep();
    } else if (bytes.length < 64 || this.received.length >= s.length) {
      this.wanted = true;
      this.finishRead();
    }
  }

  // A read ends with an empty packet from the computer.
  finishRead() {
    if (!this.wanted || !this.statusReady) return;
    this.wanted = false;
    this.usb.endpointReadDone(0, new Uint8Array(0));
    this.endStep();
  }

  endStep(refused = false) {
    const s = this.steps.shift();
    if (refused) this.refusals.push(s.request);
    s.then?.(refused ? null : this.received);
    if (this.steps.length) this.startStep();
  }

  setUp() {
    this.steps = [];
    this.configured = false;
    this.strings = [];
    this.control(0x00, 5, 1, 0, 0);
    this.control(0x80, 6, 0x0100, 0, 18, (d) => {
      this.device = d;
      for (const i of [d[14], d[15]]) {
        this.control(0x80, 6, 0x0300 | i, 0x0409, 255, (s) =>
          this.strings.push(Buffer.from(s.slice(2)).toString('utf16le')));
      }
    });
    this.control(0x80, 6, 0x0200, 0, 255, (c) => {
      this.configuration = c;
      this.control(0x00, 9, c[5], 0, 0);
      this.control(0x21, 10, 0, 0, 0); // SET_IDLE, as every computer sends
      const hid = c.indexOf(0x21, 18);
      const length = c[hid + 6] | (c[hid + 7] << 8);
      this.control(0x81, 6, 0x2200, 0, length, (r) => {
        this.reportDescriptor = r;
        const e = c.findIndex((v, i) => v === 7 && c[i + 1] === 5 && i > hid);
        this.endpoint = c[e + 2] & 0x0f;
        this.interval = c[e + 6];
        this.configured = true;
      });
    });
  }

  askForReport(then) {
    this.control(0xa1, 1, 0x0100, 0, 6, then);
  }

  onFrame() {
    this.poll.schedule(MS);
    if (!this.configured || this.asleep || !this.asking) return;
    const waiting = this.dpram.getUint32(this.reportControl, true);
    if (waiting & Computer.AVAILABLE) this.finish(this.reportControl, waiting);
  }

  onReport(bytes) {
    const b = Buffer.from(bytes);
    const r = { at: this.clock.nanos / MS, buttons: b[0], wheel: b.readInt8(1),
      dx: b.readInt16LE(2), dy: b.readInt16LE(4), bytes: b.length };
    r.changed = r.buttons !== this.buttons;
    this.buttons = r.buttons;
    this.x += r.dx;
    this.y += r.dy;
    this.wheel += r.wheel;
    this.reports.push(r);
  }

  sleep() {
    this.asleep = true;
    this.usb.sieStatus |= Computer.SUSPENDED;
    this.usb.sieStatusUpdated();
  }

  wake() {
    this.asleep = false;
    this.usb.sieStatus |= 1 << 11;
    this.usb.sieStatusUpdated();
  }
}

export class Board {
  log = '';
  restarts = [];
  busyNs = 0;

  constructor({ speed = 1, steady = 0, holdStill = 0, puckClick = true,
    dragLock = false, sensor = 'ok', closed = [], slowness = 1 } = {}) {
    this.cycle = (slowness * 1e9) / CPU_HZ;
    this.clock = new SimulationClock();
    const chip = new RP2040(this.clock);
    this.chip = chip;
    this.ignored = new Set(); // whatever the emulator says it does not support
    chip.logger = { debug() {}, info() {},
      warn: (part, text) => this.ignored.add(`${part}: ${text}`),
      error: (part, text) => { throw new Error(`${part}: ${text}`); } };
    chip.flash.set(readFileSync(FIRMWARE));
    this.sysTick = new SysTick(chip, this.clock);
    chip.core.VTOR = VECTORS;
    chip.core.SP = chip.readUint32(VECTORS);
    chip.core.PC = chip.readUint32(VECTORS + 4) & ~1;
    // USB memory has the same exclusive-or, set and clear addresses as the
    // registers. The emulator only has them for registers.
    const store = chip.writeUint32.bind(chip);
    chip.writeUint32 = (address, value) => {
      const offset = (address >>> 0) - 0x50100000;
      if (offset < 0x1000 || offset >= 0x4000) return store(address, value);
      const old = chip.usbDPRAMView.getUint32(offset & 0xfff, true);
      const change = [null, old ^ value, old | value, old & ~value][offset >> 12];
      return store(0x50100000 + (offset & 0xfff), change >>> 0);
    };
    // A sleeping processor wakes for any interrupt, but does not handle it until
    // interrupts are on again. The emulator gets both parts wrong.
    chip.core.setInterrupt = (irq, on) => {
      if (on) chip.core.pendingInterrupts |= 1 << irq;
      else chip.core.pendingInterrupts &= ~(1 << irq);
      chip.core.interruptsUpdated = true;
    };
    chip.uart[0].onByte = (b) => { this.log += String.fromCharCode(b); };

    // Two things a real converter does and the emulator does not: its interrupt
    // ends when the reading is collected, and "start one" clears itself.
    const { adc } = chip;
    const readAdc = adc.readUint32.bind(adc);
    const writeAdc = adc.writeUint32.bind(adc);
    adc.readUint32 = (offset) => {
      const value = readAdc(offset);
      if (offset === 0x0c) adc.checkInterrupts();
      return value;
    };
    adc.writeUint32 = (offset, value) => {
      writeAdc(offset, value);
      if (offset === 0x00) adc.cs &= ~4;
    };

    const watchdog = chip.peripherals[0x40058];
    watchdog.onWatchdogTrigger = () => {
      this.restarts.push(this.now);
      watchdog.timer.enable = false; // a real chip would now start again
    };

    this.sensor = new Sensor(chip.gpio, this.clock);
    this.sensor.wiring = sensor;
    this.computer = new Computer(chip.usbCtrl, chip.usbDPRAMView, this.clock);
    for (const name of ['puck', 'switch1', 'switch2']) this.open(name);
    this.set('puckClick', puckClick);
    this.set('dragLock', dragLock);
    closed.forEach((name) => this.close(name));
    this.dial('speed', speed);
    this.dial('steady', steady);
    this.dial('holdStill', holdStill);
  }

  get now() {
    return this.clock.nanos / MS;
  }

  close(name) { this.chip.gpio[PIN[name]].setInputValue(false); }
  open(name) { this.chip.gpio[PIN[name]].setInputValue(true); }
  set(name, on) { on ? this.close(name) : this.open(name); }
  dial(name, turn) {
    this.chip.adc.channelValues[PIN[name] - 26] = Math.round(turn * 4095);
  }
  get light() { return isHigh(this.chip.gpio[PIN.light]); }

  run(ms) {
    const { chip, clock } = this;
    const end = clock.nanos + ms * MS;
    while (clock.nanos < end) {
      const { core } = chip;
      if (core.waiting && (core.pendingSystick || core.pendingPendSV ||
          core.pendingInterrupts & core.enabledInterrupts)) {
        core.waiting = false;
      }
      if (core.waiting) {
        clock.tick(Math.min(clock.nanosToNextAlarm || 1000, end - clock.nanos));
      } else {
        const ns = core.executeInstruction() * this.cycle;
        this.busyNs += ns;
        clock.tick(ns);
      }
    }
    return this;
  }

  /** Runs until `done()` is true and returns how long that took, in ms. */
  until(done, limit, what) {
    const start = this.now;
    while (!done()) {
      if (this.now - start > limit) throw new Error(`no ${what} in ${limit} ms\n${this.log}`);
      this.run(0.25);
    }
    return this.now - start;
  }

  start() {
    this.until(() => this.computer.configured, 1000, 'USB set-up');
    return this.run(100);
  }

  /** Slides the puck by sensor counts, spread over a time. */
  slide(dx, dy, ms) {
    let x = 0;
    let y = 0;
    for (let i = 1; i <= ms; i++) {
      const nx = Math.round((dx * i) / ms);
      const ny = Math.round((dy * i) / ms);
      this.sensor.move(nx - x, ny - y);
      [x, y] = [nx, ny];
      this.run(1);
    }
    return this;
  }
}
