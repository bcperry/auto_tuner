export const PRESETS = {
  standard: { name: "Standard", notes: ["E2", "A2", "D3", "G3", "B3", "E4"] },
  dropD: { name: "Drop D", notes: ["D2", "A2", "D3", "G3", "B3", "E4"] },
  dropC: { name: "Drop C", notes: ["C2", "G2", "C3", "F3", "A3", "D4"] },
  halfDown: { name: "Half step down", notes: ["D#2", "G#2", "C#3", "F#3", "A#3", "D#4"] },
  wholeDown: { name: "Whole step down", notes: ["D2", "G2", "C3", "F3", "A3", "D4"] },
  openG: { name: "Open G", notes: ["D2", "G2", "D3", "G3", "B3", "D4"] },
  dadgad: { name: "DADGAD", notes: ["D2", "A2", "D3", "G3", "A3", "D4"] },
};

const NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
export function noteFrequency(note) {
  const match = /^([A-G]#?)(\d)$/.exec(note);
  if (!match || !NOTES.includes(match[1])) throw new Error(`Unknown note: ${note}`);
  return 440 * 2 ** (((Number(match[2]) + 1) * 12 + NOTES.indexOf(match[1]) - 69) / 12);
}
export const centsBetween = (frequency, target) => 1200 * Math.log2(frequency / target);

export function nearestNote(frequency) {
  const midi = Math.round(69 + 12 * Math.log2(frequency / 440));
  return `${NOTES[((midi % 12) + 12) % 12]}${Math.floor(midi / 12) - 1}`;
}

export function matchString(frequency, notes) {
  let index = 0;
  for (let i = 1; i < notes.length; i++) {
    if (Math.abs(centsBetween(frequency, noteFrequency(notes[i]))) <
        Math.abs(centsBetween(frequency, noteFrequency(notes[index])))) index = i;
  }
  return index;
}

export function guidance(frequency, target) {
  const cents = centsBetween(frequency, target);
  return { cents, direction: Math.abs(cents) <= 4 ? "tuned" : cents < 0 ? "tighten" : "loosen" };
}

// Downsample before YIN so microphone sample rates don't multiply the lag search cost.
export function detectPitch(input, sampleRate) {
  if (!Number.isFinite(sampleRate) || sampleRate < 8000 || input.length < 2048) {
    throw new Error("Pitch detection requires at least 2048 samples and a valid sample rate.");
  }
  let energy = 0, mean = 0, clipped = 0;
  for (const value of input) {
    mean += value;
    if (Math.abs(value) >= 0.98) clipped++;
  }
  mean /= input.length;
  for (const value of input) energy += (value - mean) ** 2;
  if (clipped > input.length * 0.01) return { state: "clipped" };
  if (Math.sqrt(energy / input.length) < 0.008) return { state: "quiet" };
  const stride = Math.max(1, Math.floor(sampleRate / 12000));
  const rate = sampleRate / stride;
  const samples = new Float32Array(Math.floor(input.length / stride));
  for (let i = 0; i < samples.length; i++) {
    let sum = 0;
    for (let j = 0; j < stride; j++) sum += input[i * stride + j];
    samples[i] = sum / stride;
  }
  const maxLag = Math.ceil(rate / 50);
  const minLag = Math.floor(rate / 450);
  const windowSize = samples.length - maxLag;
  if (windowSize < maxLag) return { state: "unclear" };
  const difference = new Float32Array(maxLag + 1);
  let total = 0;
  difference[0] = 1;
  for (let lag = 1; lag <= maxLag; lag++) {
    let sum = 0;
    for (let i = 0; i < windowSize; i++) sum += (samples[i] - samples[i + lag]) ** 2;
    total += sum;
    difference[lag] = total > 0 ? sum * lag / total : 1;
  }
  for (let lag = minLag; lag < maxLag - 1; lag++) {
    if (difference[lag] >= 0.15) continue;
    while (lag < maxLag - 1 && difference[lag + 1] < difference[lag]) lag++;
    if (lag >= maxLag - 1) break;
    const left = difference[lag - 1], mid = difference[lag], right = difference[lag + 1];
    const curvature = left - 2 * mid + right;
    const offset = Math.abs(curvature) > 1e-10 ? (left - right) / (2 * curvature) : 0;
    const frequency = rate / (lag + offset);
    if (frequency >= 50 && frequency <= 450) return { state: "good", frequency };
  }
  return { state: "unclear" };
}

export class StablePitch {
  #readings = [];
  reset() { this.#readings = []; }
  accept(result) {
    if (result.state !== "good") { this.reset(); return null; }
    this.#readings.push(result.frequency);
    this.#readings = this.#readings.slice(-3);
    if (this.#readings.length < 3) return null;
    const sorted = [...this.#readings].sort((a, b) => a - b);
    return centsBetween(sorted[2], sorted[0]) <= 12 ? sorted[1] : null;
  }
}
