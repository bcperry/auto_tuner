import { test } from "node:test";
import assert from "node:assert/strict";
import { PRESETS, noteFrequency, nearestNote, matchString, guidance, detectPitch, centsBetween, StablePitch } from "../pitch.mjs";

function signal(hz, rate, harmonics = false) {
  return Float32Array.from({ length: 8192 }, (_, i) => {
    const phase = 2 * Math.PI * hz * i / rate;
    return harmonics ? 0.12 * Math.sin(phase) + 0.3 * Math.sin(2 * phase) + 0.07 * Math.sin(3 * phase)
      : 0.4 * Math.sin(phase);
  });
}

test("detects every preset string, detuned either direction, at common microphone rates", () => {
  for (const rate of [44100, 48000, 96000]) {
    for (const { notes } of Object.values(PRESETS)) {
      for (const note of notes) {
        for (const cents of [-35, 0, 35]) {
          const target = noteFrequency(note) * 2 ** (cents / 1200);
          const result = detectPitch(signal(target, rate), rate);
          assert.equal(result.state, "good", `${note} at ${rate}`);
          assert.ok(Math.abs(centsBetween(result.frequency, target)) < 2, `${note}: ${result.frequency}`);
        }
      }
    }
  }
});

test("detects fundamentals under louder second harmonics including low drop C", () => {
  for (const note of ["C2", "E2", "A2", "D3", "G3", "B3", "E4"]) {
    const target = noteFrequency(note);
    const result = detectPitch(signal(target, 48000, true), 48000);
    assert.equal(result.state, "good");
    assert.ok(Math.abs(centsBetween(result.frequency, target)) < 2, note);
  }
});

test("rejects silence, DC offset, clipping and deterministic noise", () => {
  assert.equal(detectPitch(new Float32Array(8192), 48000).state, "quiet");
  assert.equal(detectPitch(new Float32Array(8192).fill(0.2), 48000).state, "quiet");
  assert.equal(detectPitch(new Float32Array(8192).fill(1), 48000).state, "clipped");
  let seed = 7;
  const noise = Float32Array.from({ length: 8192 }, () => {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    return (seed / 2 ** 32 - 0.5) * 0.8;
  });
  assert.equal(detectPitch(noise, 48000).state, "unclear");
});

test("matches strings against selected tuning, and gives correct manual-target direction", () => {
  assert.equal(noteFrequency("A4"), 440);
  assert.equal(nearestNote(noteFrequency("C#3")), "C#3");
  assert.equal(matchString(65.4, PRESETS.dropC.notes), 0);
  assert.equal(matchString(110, PRESETS.standard.notes), 1);
  assert.equal(guidance(80, noteFrequency("E2")).direction, "tighten");
  assert.equal(guidance(85, noteFrequency("E2")).direction, "loosen");
  assert.equal(guidance(noteFrequency("E2"), noteFrequency("E2")).direction, "tuned");
  assert.equal(guidance(noteFrequency("E2"), noteFrequency("D2")).direction, "loosen");
});

test("requires stable consecutive pitch and clears stale readings on silence or reset", () => {
  const stable = new StablePitch();
  assert.equal(stable.accept({ state: "good", frequency: 110 }), null);
  assert.equal(stable.accept({ state: "good", frequency: 110.1 }), null);
  assert.equal(stable.accept({ state: "good", frequency: 110 }), 110);
  assert.equal(stable.accept({ state: "quiet" }), null);
  assert.equal(stable.accept({ state: "good", frequency: 110 }), null);
  stable.reset();
  assert.equal(stable.accept({ state: "good", frequency: 220 }), null);
  assert.equal(stable.accept({ state: "good", frequency: 110 }), null);
  assert.equal(stable.accept({ state: "good", frequency: 220 }), null);
});
