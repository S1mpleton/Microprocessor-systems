import assert from 'node:assert/strict';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { avrInstruction, AVRIOPort, AVRTimer, CPU, PinState, timer0Config, timer1Config } from 'avr8js';

const [buildDir, teamArg, traceDir] = process.argv.slice(2);
const team = Number(teamArg);
assert(buildDir && Number.isInteger(team) && team >= 1 && team <= 5,
       'Run timer0.mjs BUILD_DIR TEAM [TRACE_DIR]');

const clockHz = 1_000_000;
const tccr0 = 0x53;
const ocr0 = 0x5c;
const portB = { PIN: 0x36, DDR: 0x37, PORT: 0x38, externalInterrupts: [] };
const portD = { PIN: 0x30, DDR: 0x31, PORT: 0x32, externalInterrupts: [] };

const dividerBits = new Map([[1, 1], [8, 2], [64, 3], [256, 4], [1024, 5]]);
const dividers = [
    [1, 8, 64], [8, 64, 256], [64, 256, 1024], [256, 1024, 1], [1024, 1, 8]
][team - 1];

function loadProgram(path) {
    const bytes = new Uint8Array(32 * 1024).fill(0xff);
    let ended = false;
    for (const line of readFileSync(path, 'utf8').trim().split(/\r?\n/)) {
        assert.match(line, /^:(?:[\da-f]{2})+$/i);
        const record = Buffer.from(line.slice(1), 'hex');
        const [length, addrHigh, addrLow, type] = record;
        const address = addrHigh * 256 + addrLow;
        assert.equal(record.length, length + 5);
        assert.equal(record.reduce((sum, byte) => sum + byte, 0) % 256, 0);
        assert(!ended && address + length <= bytes.length);
        if (type === 0) {
            bytes.set(record.subarray(4, 4 + length), address);
        } else {
            assert.equal(type, 1, 'Expected a data or end-of-file record');
            ended = true;
        }
    }
    assert(ended);
    return new Uint16Array(bytes.buffer);
}

function createBoard(path) {
    const cpu = new CPU(loadProgram(path));
    const output = new AVRIOPort(cpu, portB);
    const buttons = new AVRIOPort(cpu, portD);
    buttons.setPin(2, true);
    buttons.setPin(3, true);

    // avr8js uses separate control registers. ATmega32 has one TCCR0.
    // Addresses above its SRAM are internal to this adapter.
    const controlA = 0x900;
    const controlB = 0x901;
    const forceCompare = 0x902;
    new AVRTimer(cpu, {
        ...timer0Config,
        TCNT: 0x52, TIFR: 0x58, TIMSK: 0x59, OCRA: ocr0, OCRB: 0x903,
        TCCRA: controlA, TCCRB: controlB, TCCRC: forceCompare,
        compAInterrupt: 10 * 2, ovfInterrupt: 11 * 2, OCIEB: 0, OCFB: 0,
        compPortA: portB.PORT, compPinA: 3, compPortB: 0,
        externalClockPort: portB.PORT, externalClockPin: 0
    });
    cpu.writeHooks[tccr0] = (value) => {
        cpu.writeData(controlA, ((value & 0x30) << 2) | ((value & 0x40) >> 6) | ((value & 8) >> 2));
        if ((value & 7) !== cpu.data[controlB]) cpu.writeData(controlB, value & 7);
        if (value & 0x80) cpu.writeData(forceCompare, 0x80);
        cpu.data[tccr0] = value & 0x7f;
        return true;
    };
    // Timer1 is a free-running clock for debouncing. Its interrupt mask
    // stays zero, so leave the shared TIMSK and TIFR hooks with Timer0.
    new AVRTimer(cpu, {
        ...timer1Config,
        TCNT: 0x4c, TCCRA: 0x4f, TCCRB: 0x4e,
        OCRA: 0x4a, OCRB: 0x48, ICR: 0x46, TIFR: 0x904, TIMSK: 0x905,
        compPortA: 0, compPortB: 0, externalClockPort: 0
    });
    return { cpu, output, buttons };
}

function run(board, cycles) {
    const { cpu } = board;
    const until = cpu.cycles + cycles;
    while (cpu.cycles < until) {
        avrInstruction(cpu);
        cpu.tick();
    }
}

function press(board, pin, holdCycles) {
    board.buttons.setPin(pin, false);
    run(board, holdCycles);
    board.buttons.setPin(pin, true);
    run(board, holdCycles);
}

function capture(board, pin, cycles, port = board.output) {
    const start = board.cpu.cycles;
    const edges = [[0, Number(port.pinState(pin) === PinState.High)]];
    const listener = (now, before) => {
        if ((now ^ before) & (1 << pin)) {
            edges.push([board.cpu.cycles - start, (now >> pin) & 1]);
        }
    };
    port.addListener(listener);
    run(board, cycles);
    port.removeListener(listener);
    return edges;
}

function checkWave(edges, period, pulse, pulseTolerance, label) {
    const rising = edges.slice(1).filter(([, level]) => level);
    assert(rising.length >= 3, `${label}: no periodic signal`);
    for (let i = 1; i < rising.length; i++) {
        const measured = rising[i][0] - rising[i - 1][0];
        assert(Math.abs(measured - period) <= 6, `${label}: period ${measured}, expected ${period}`);
        const falling = edges.find(([time, level]) => time > rising[i - 1][0] && level === 0);
        const width = falling[0] - rising[i - 1][0];
        assert(Math.abs(width - pulse) <= pulseTolerance,
               `${label}: pulse width ${width}, expected ${pulse} ± ${pulseTolerance}`);
    }
}

function testMode(name, divider, waveformBits) {
    const normal = name === 'normal';
    const ctc = name === 'ctc';
    const phase = name === 'phase';
    const shortNormal = normal && divider <= 8;
    const pin = normal ? 2 : 3;
    const board = createBoard(join(buildDir, `lab8_${name}.hex`));
    const holdCycles = 20_000;
    const maxPeriod = (ctc ? 512 : phase ? 510 : 256) * divider;
    const traces = {};
    let value = 127;

    run(board, 2_000);
    assert.equal(board.cpu.data[tccr0], waveformBits | dividerBits.get(divider));
    assert(board.cpu.data[portB.DDR] & (1 << pin));
    assert.equal(board.cpu.data[portD.DDR] & 0x8c, ctc ? 0x80 : 0);
    assert.equal(board.cpu.data[portD.PORT] & 0x0c, 0x0c);

    function setValue(next) {
        while (value !== next) {
            press(board, next > value ? 2 : 3, holdCycles);
            value += next > value ? 1 : -1;
        }
        run(board, 2 * maxPeriod);
        if (!shortNormal) assert.equal(board.cpu.data[ocr0], value);
    }

    function measure(next, save = false) {
        setValue(next);
        const period = (ctc ? 2 * (value + 1) : phase ? 510 : 256) * divider;
        const pulse = (ctc ? value + 1 : phase ? 2 * value : value) * divider;
        const duration = save ? 4 * maxPeriod : 4 * period;
        const edges = capture(board, pin, duration);
        if (!ctc && (value === 0 || value === 255)) {
            assert.deepEqual(edges, [[0, Number(value === 255)]]);
        } else {
            const label = `${name}, team ${team}, value ${value}`;
            if (shortNormal) {
                const shortLevel = value <= 128 ? 1 : 0;
                const shortEdges = edges.map(([cycle, level]) => [cycle, Number(level === shortLevel)]);
                checkWave(shortEdges, period, Math.min(pulse, period - pulse), 0, label);
            } else {
                const tolerance = normal ? 32 : phase || ctc ? 6 : divider + 6;
                checkWave(edges, period, pulse, tolerance, label);
            }
            if (ctc) {
                const compatEdges = capture(board, 7, duration, board.buttons);
                checkWave(compatEdges, period, pulse, 6, `${label}, PD7`);
            }
        }
        if (save) traces[value] = { edges, period, duration };
    }

    measure(127);
    board.buttons.setPin(2, false);
    run(board, 5_000);
    board.buttons.setPin(2, true);
    measure(127);
    measure(128);
    measure(32, true);
    if (!ctc) {
        measure(1);
        measure(0);
        press(board, 3, holdCycles);
        measure(0);
        measure(1);
    }
    measure(192, true);
    if (!ctc) {
        measure(254);
        measure(255);
        press(board, 2, holdCycles);
        measure(255);
    }

    if (traceDir) {
        mkdirSync(traceDir, { recursive: true });
        writeFileSync(join(traceDir, `${name}.json`),
                      JSON.stringify({ team, clockHz, mode: name, pin, divider, traces }) + '\n');
    }
    console.log(`PASS lab8_${name} (team ${team}, /${divider}, button adjustment and waveform)`);
}

testMode('fast', dividers[0], 0x68);
testMode('phase', dividers[1], 0x60);
testMode('normal', dividers[2], 0);
testMode('ctc', 256, 0x18);
