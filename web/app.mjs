import { PRESETS, noteFrequency, nearestNote, matchString, guidance, detectPitch, StablePitch } from "./pitch.mjs";

const $ = (id) => document.getElementById(id);
let preset = "standard", manualString = null;
let context = null, stream = null, source = null, analyser = null, frame = null;
let running = false, lastAnalysis = 0;
const stable = new StablePitch();
const meter = document.querySelector(".meter");

function bellPath(center) {
  const points = Array.from({ length: 105 }, (_, i) => {
    const x = 40 + i * 5;
    const y = 130 - 106 * Math.exp(-0.5 * ((x - center) / 65) ** 2);
    return `${x},${y.toFixed(2)}`;
  });
  return `M${points.join(" L")}`;
}
$("bell-curve").setAttribute("d", bellPath(300));
$("bell-area").setAttribute("d", `${bellPath(300)} L560,130 L40,130 Z`);

for (const [key, tuning] of Object.entries(PRESETS)) {
  $("preset").add(new Option(tuning.name, key));
}

function highlight(index) {
  [...$("strings").children].forEach((button, i) => {
    button.classList.toggle("active", i === index);
    button.setAttribute("aria-pressed", String(i === index));
  });
}

function clearReading(title, detail) {
  $("note").textContent = "--";
  $("heard-label").textContent = running ? "LISTENING FOR AN OPEN STRING" : "WAITING FOR YOUR FIRST NOTE";
  $("frequency").textContent = running ? "Play one string and let it ring" : "Microphone audio stays in your browser";
  $("direction-icon").textContent = "♪";
  $("direction").textContent = title;
  $("detail").textContent = detail;
  $("cents").innerHTML = '-- <small>cents</small>';
  $("needle").style.opacity = "0";
  $("frequency-plot").classList.remove("has-pitch");
  $("plot-reading").textContent = "Waiting for a note";
  $("plot-target").textContent = "Ideal note / target";
  for (const id of ["plot-low", "plot-center", "plot-high"]) $(id).textContent = "-- Hz";
  $("frequency-chart").setAttribute("aria-label", "Frequency view: no stable pitch detected");
  meter.setAttribute("aria-valuenow", "0");
  meter.setAttribute("aria-valuetext", "No stable pitch detected");
  highlight(manualString);
}

function resetReading() {
  stable.reset();
  clearReading(running ? "Pluck a string" : "Let's hear your guitar",
    running ? "Mute the other strings for the clearest reading." : "Start the microphone, then pluck one string.");
}

function renderStrings() {
  $("strings").replaceChildren(...PRESETS[preset].notes.map((note, i) => {
    const button = document.createElement("button");
    button.className = "string";
    button.type = "button";
    button.setAttribute("aria-label", `String ${6 - i}, ${note}, lock target`);
    button.innerHTML = `<span class="number">STRING ${6 - i}</span><strong>${note}</strong><span class="hz">${noteFrequency(note).toFixed(2)} Hz</span>`;
    button.addEventListener("click", () => { manualString = i; updateSelection(); });
    return button;
  }));
  updateSelection();
}

function updateSelection() {
  $("auto").setAttribute("aria-pressed", String(manualString === null));
  $("auto").querySelector("span").textContent = manualString === null ? "ON" : "OFF";
  $("selection-help").textContent = manualString === null
    ? "Auto mode matches the closest target. Click a string to lock it when tuning far from its target."
    : `Locked to string ${6 - manualString}. Click Auto-detect string to follow the closest target again.`;
  resetReading();
}
$("preset").addEventListener("change", () => {
  preset = $("preset").value;
  manualString = null;
  renderStrings();
});
$("auto").addEventListener("click", () => { manualString = null; updateSelection(); });

function showPitch(frequency) {
  const notes = PRESETS[preset].notes;
  const nearest = matchString(frequency, notes);
  const index = manualString ?? nearest;
  const { cents, direction } = guidance(frequency, noteFrequency(notes[index]));
  const targetFrequency = noteFrequency(notes[index]);
  // Keep the heard pitch centered on a log-frequency axis, including distant locked targets.
  const halfSpan = Math.max(50, Math.abs(cents) * 1.25);
  const targetX = 300 - cents / halfSpan * 260;
  $("ideal-curve").setAttribute("d", bellPath(targetX));
  $("target-line").setAttribute("x1", String(targetX));
  $("target-line").setAttribute("x2", String(targetX));
  $("plot-low").textContent = `${(frequency * 2 ** (-halfSpan / 1200)).toFixed(2)} Hz`;
  $("plot-center").textContent = `${frequency.toFixed(2)} Hz`;
  $("plot-high").textContent = `${(frequency * 2 ** (halfSpan / 1200)).toFixed(2)} Hz`;
  $("plot-reading").textContent = `${nearestNote(frequency)} / ${frequency.toFixed(2)} Hz`;
  $("plot-target").textContent = `Ideal ${notes[index]} / ${targetFrequency.toFixed(2)} Hz`;
  $("frequency-chart").setAttribute("aria-label",
    `Illustrative bell curve centered on heard ${nearestNote(frequency)} at ${frequency.toFixed(2)} Hz. Target ${notes[index]} at ${targetFrequency.toFixed(2)} Hz. Frequencies increase left to right.`);
  $("frequency-plot").classList.add("has-pitch");
  const target = `string ${6 - index} · ${notes[index]}`;
  $("heard-label").textContent = `HEARD ${nearestNote(frequency)} · ${manualString === null ? "CLOSEST" : "LOCKED"} STRING ${6 - index}`;
  $("note").textContent = nearestNote(frequency);
  $("frequency").textContent = `${frequency.toFixed(2)} Hz  /  target ${noteFrequency(notes[index]).toFixed(2)} Hz`;
  $("direction-icon").textContent = direction === "tuned" ? "✓" : direction === "tighten" ? "↑" : "↓";
  $("direction").textContent = direction === "tuned" ? "You're in tune" : direction === "tighten" ? "Tighten · raise the pitch" : "Loosen · lower the pitch";
  $("detail").textContent = direction === "tuned" ? `${target} · right where it should be.`
    : `Target ${target}. Turn the peg a little, then pluck again.`;
  $("cents").innerHTML = `${cents >= 0 ? "+" : "−"}${Math.abs(cents).toFixed(0)} <small>cents</small>`;
  const bounded = Math.max(-50, Math.min(50, cents));
  $("needle").style.left = `${50 + bounded}%`;
  $("needle").style.opacity = "1";
  meter.setAttribute("aria-valuenow", String(bounded));
  meter.setAttribute("aria-valuetext", `${cents.toFixed(0)} cents; ${direction}; ${target}`);
  highlight(index);
}

function showError(error) {
  $("error").hidden = false;
  $("error").textContent = error;
}

function analyse(time) {
  if (!running) return;
  if (time - lastAnalysis >= 90) {
    lastAnalysis = time;
    const samples = new Float32Array(analyser.fftSize);
    analyser.getFloatTimeDomainData(samples);
    const result = detectPitch(samples, context.sampleRate);
    const frequency = stable.accept(result);
    if (frequency) showPitch(frequency);
    else {
      const title = result.state === "clipped" ? "Input is too loud"
        : result.state === "quiet" ? "Pluck a string" : "Let the note settle";
      const detail = result.state === "clipped" ? "Reduce microphone gain or move a little farther away."
        : "Play one open string. Mute the others and avoid background music.";
      clearReading(title, detail);
    }
  }
  frame = requestAnimationFrame(analyse);
}

async function stop() {
  running = false;
  if (frame !== null) cancelAnimationFrame(frame);
  frame = null;
  stream?.getTracks().forEach((track) => track.stop());
  source?.disconnect();
  const oldContext = context;
  context = stream = source = analyser = null;
  $("listen").textContent = "Start microphone ↗";
  $("input-state").innerHTML = '<span class="status-dot"></span> MICROPHONE OFF';
  document.body.classList.remove("listening");
  resetReading();
  if (oldContext && oldContext.state !== "closed") await oldContext.close();
}

$("listen").addEventListener("click", async () => {
  $("listen").disabled = true;
  $("error").hidden = true;
  try {
    if (running) { await stop(); return; }
    if (!window.isSecureContext || !navigator.mediaDevices?.getUserMedia) {
      throw new Error("Microphone access requires localhost or HTTPS. Open http://localhost:8000 in a browser with microphone support.");
    }
    const AudioContext = window.AudioContext || window.webkitAudioContext;
    if (!AudioContext) throw new Error("Web Audio is unavailable. Try a current Chrome, Edge, Firefox, or Safari browser.");
    context = new AudioContext();
    await context.resume();
    stream = await navigator.mediaDevices.getUserMedia({
      audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false },
      video: false,
    });
    source = context.createMediaStreamSource(stream);
    analyser = context.createAnalyser();
    analyser.fftSize = 8192;
    source.connect(analyser); // Deliberately never connect microphone audio to speakers.
    stream.getAudioTracks().forEach((track) => track.addEventListener("ended", () => {
      stop().catch((error) => showError(`Audio cleanup failed: ${error.message}`));
      showError("Microphone disconnected. Reconnect it and start the microphone again.");
    }));
    running = true;
    lastAnalysis = 0;
    document.body.classList.add("listening");
    $("listen").textContent = "Stop microphone";
    $("input-state").innerHTML = '<span class="status-dot"></span> LISTENING LIVE';
    resetReading();
    frame = requestAnimationFrame(analyse);
  } catch (error) {
    await stop();
    showError(error.name === "NotAllowedError"
      ? "Microphone permission was denied. Allow microphone access in your browser's site settings, then try again."
      : error.name === "NotFoundError" ? "No microphone found. Connect a microphone and try again."
      : `Could not start audio: ${error.message}`);
  } finally {
    $("listen").disabled = false;
  }
});

window.addEventListener("pagehide", () => {
  stop().catch((error) => showError(`Audio cleanup failed: ${error.message}`));
});
renderStrings();
