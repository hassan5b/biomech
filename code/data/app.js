"use strict";

const byId = (id) => document.getElementById(id);
const text = byId("text");
const file = byId("file");
const dwell = byId("dwell");
const mode = byId("mode");
const interval = byId("interval");
const letter = byId("letter");
const dots = [...document.querySelectorAll("[data-dot]")];
const pending = new Map();
let socket;
let device;
let nextId = 0;
let lastMessage = 0;
let retryMs = 500;
let inputLimit = 512;
let draft = { value: "", cells: 0, error: "" };
let validationTimer;
let selectedDots = 0;
let queuedText = null;
let editorBusy = false;
let startIntent = 0;
let draftRevision = 0;
let serverTiming = "";

for (const character of "abcdefghijklmnopqrstuvwxyz") {
  letter.add(new Option(character, character));
}

function setBadge(id, label, tone) {
  const element = byId(id);
  element.textContent = label;
  element.dataset.tone = tone;
}

function feedback(message, error = false) {
  const element = byId("feedback");
  element.textContent = message;
  element.classList.toggle("error", error);
}

function validateLegacy(result) {
  let count = 0;
  for (const character of result.value) {
    count += 1;
    if (!/^[a-zA-Z \n]$/.test(character)) {
      result.error = "This firmware accepts letters, spaces, and line breaks. Position " + count + ".";
      return;
    }
  }
  result.cells = count;
  if (count > inputLimit) result.error = "Text exceeds the " + inputLimit + "-cell queue limit.";
}

function checkDraft() {
  clearTimeout(validationTimer);
  const value = text.value;
  const result = { value, cells: value ? null : 0, error: "" };
  draft = result;
  if (value && device) {
    const limit = device.text_byte_limit;
    if (!limit) {
      validateLegacy(result);
    } else if (value.length > limit || new TextEncoder().encode(value).length > limit) {
      result.error = "Text exceeds the " + limit + "-byte input limit.";
    } else {
      validationTimer = setTimeout(async () => {
        if (draft !== result) return;
        try {
          const answer = await command("validate_text", { text: value });
          if (draft !== result) return;
          result.cells = answer.cells;
        } catch (error) {
          if (draft !== result) return;
          result.error = error.message;
        }
        updateControls();
      }, 160);
    }
  }
  updateControls();
}

function updateControls() {
  let countLabel = "— / " + inputLimit + " cells";
  if (draft.cells !== null) countLabel = draft.cells + " / " + inputLimit + " cells";
  else if (!draft.error) countLabel = device ? "Counting cells…" : "Connect to count cells";
  byId("count").textContent = countLabel;
  byId("validation").textContent = draft.error;
  byId("validation").hidden = !draft.error;
  text.setAttribute("aria-invalid", String(Boolean(draft.error)));

  const control = Boolean(device?.control);
  const ready = control && device.pca_ready && !device.serial_busy;
  const running = ["playing", "stepping"].includes(device?.playback);
  const paused = device?.playback === "paused";
  const held = running || paused;
  const total = device?.total_cells ?? device?.total_characters ?? 0;
  const hasQueue = total > 0;
  const validText = draft.value === text.value && draft.cells > 0 && !draft.error;
  const stepsLeft = hasQueue && device.current_index < total;
  byId("queue").disabled = !control || held || editorBusy || !validText;
  byId("start-text").disabled = !ready || held || editorBusy || !validText;
  byId("play").disabled = !ready || held || !hasQueue || editorBusy;
  byId("pause").disabled = !control || !running;
  byId("resume").disabled = !ready || !paused;
  byId("next").disabled = !ready || !stepsLeft || editorBusy;
  byId("stop").disabled = !control;
  byId("clear").disabled = !control || !hasQueue;
  byId("save-settings").disabled = !control;
  byId("show-letter").disabled = !ready || editorBusy;
  byId("blank").disabled = !ready || editorBusy;
  byId("show-pattern").disabled = !ready || editorBusy;
  byId("control-notice").hidden = !device || control;
  byId("claim").hidden = !device?.control_available;
  byId("control-note").textContent = device?.control_available
    ? "Control is available." : "Another browser is controlling playback.";
}

function render(status) {
  const refreshDraft = !device || device.text_byte_limit !== status.text_byte_limit ||
    device.queue_limit !== status.queue_limit;
  device = status;
  inputLimit = status.queue_limit;
  const expanded = Boolean(status.text_byte_limit);
  byId("pattern-picker").hidden = !expanded;
  byId("text-hint").textContent = expanded ? "Letters, numbers, punctuation, and six-dot Braille." :
    "Letters, spaces, and line breaks.";
  setBadge("esp-status", "Online", "good");
  setBadge("pca-status", status.pca_ready ? "Initialized" : "Unavailable", status.pca_ready ? "good" : "error");
  byId("firmware-version").textContent = "V" + status.version;

  const state = status.playback;
  const tones = { playing: "good", stepping: "good", paused: "waiting", error: "error" };
  setBadge("playback-state", state[0].toUpperCase() + state.slice(1), tones[state] || "neutral");
  byId("character").textContent = formatCharacter(status.current_character, status.cell_kind);
  byId("transition-target").hidden = !status.target_character;
  byId("target-character").textContent = formatCharacter(status.target_character, status.target_kind);
  const raised = [];
  for (const dot of dots) {
    const number = Number(dot.dataset.dot);
    const active = status.dots !== null && Boolean(status.dots & (1 << (number - 1)));
    dot.classList.toggle("raised", active);
    if (active) raised.push(number);
  }
  raised.sort((a, b) => a - b);
  const pattern = raised.length ? raised.join(", ") : "None";
  byId("pattern").textContent = status.dots === null ? "Unknown" : pattern;
  const total = status.total_cells ?? status.total_characters;
  byId("progress-text").textContent = status.current_index + " of " + total;
  const progress = byId("progress");
  progress.max = Math.max(1, total);
  progress.value = status.current_index;

  const sweepAvailable = status.version === 2;
  byId("sweep-settings").hidden = !sweepAvailable;
  interval.disabled = !sweepAvailable;
  const timing = [status.version, status.dwell_ms, status.transition_mode, status.transition_ms].join("/");
  if (serverTiming !== timing) {
    serverTiming = timing;
    dwell.min = status.dwell_min_ms;
    dwell.max = status.dwell_max_ms;
    dwell.value = status.dwell_ms;
    if (sweepAvailable) {
      mode.value = status.transition_mode;
      interval.min = status.transition_min_ms;
      interval.max = status.transition_max_ms;
      interval.value = status.transition_ms;
    }
  }
  if (status.playback_error) feedback(status.playback_error, true);
  if (refreshDraft) checkDraft();
  else updateControls();
}

function formatCharacter(character, kind) {
  if (character === " " || character === "\u2800") return "Blank";
  const indicators = { capital: "Capital indicator", capital_end: "Capitals terminator",
    number: "Number indicator", grade1: "Grade 1 indicator" };
  if (character && indicators[kind]) return indicators[kind] + " · " + character;
  return character || "—";
}

function command(type, fields = {}) {
  if (socket?.readyState !== WebSocket.OPEN) return Promise.reject(new Error("WebSocket is disconnected."));
  const id = ++nextId;
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      pending.delete(id);
      reject(new Error("The ESP32 did not acknowledge " + type + "."));
    }, 4500);
    pending.set(id, { resolve, reject, timer });
    try {
      socket.send(JSON.stringify({ type, id, ...fields }));
    } catch (error) {
      clearTimeout(timer);
      pending.delete(id);
      reject(error);
    }
  });
}

function receive(event) {
  let message;
  try {
    message = JSON.parse(event.data);
  } catch {
    return;
  }
  lastMessage = Date.now();
  if (message.type === "status") {
    render(message);
    return;
  }
  if (message.type !== "error" && message.type !== "ack") return;
  const request = pending.get(message.id);
  const errorText = message.position ? message.message + " Position " + message.position + "." : message.message;
  if (!request) {
    if (message.type === "error") feedback(errorText, true);
    return;
  }
  clearTimeout(request.timer);
  pending.delete(message.id);
  if (message.type === "error") request.reject(new Error(errorText));
  else request.resolve(message);
}

function connect() {
  setBadge("socket-status", "Connecting", "waiting");
  const connection = new WebSocket("ws://" + location.hostname + ":81/ws");
  socket = connection;
  connection.addEventListener("open", () => {
    retryMs = 500;
    lastMessage = Date.now();
    setBadge("socket-status", "Connected", "good");
    command("hello").then(() => {
      feedback(device?.playback === "paused" && device.control ? "Connected. Select Resume to continue." : "");
    }).catch((error) => feedback(error.message, true));
  });
  connection.addEventListener("message", receive);
  connection.addEventListener("close", () => {
    device = undefined;
    queuedText = null;
    startIntent += 1;
    serverTiming = "";
    for (const { reject, timer } of pending.values()) {
      clearTimeout(timer);
      reject(new Error("WebSocket disconnected."));
    }
    pending.clear();
    setBadge("socket-status", "Disconnected", "error");
    setBadge("esp-status", "Offline", "error");
    setBadge("pca-status", "Unknown", "waiting");
    setBadge("playback-state", "Offline", "error");
    feedback("Connection lost. Reconnecting…");
    checkDraft();
    setTimeout(connect, retryMs);
    retryMs = Math.min(4000, retryMs * 2);
  });
}

async function run(type, fields, success) {
  try {
    await command(type, fields);
    if (success) feedback(success);
  } catch (error) {
    feedback(error.message, true);
  }
}

async function queueEditor(start) {
  if (draft.error || !draft.cells || draft.value !== text.value) return;
  const value = draft.value;
  let count = draft.cells;
  const intent = ++startIntent;
  editorBusy = true;
  updateControls();
  try {
    if (!start || value !== queuedText) {
      const answer = await command("queue_text", { text: value });
      if (intent !== startIntent) return;
      queuedText = value;
      count = answer.cells ?? count;
    }
    if (start) await command("play");
    feedback(start ? "Playback started." : count + " cells queued.");
  } catch (error) {
    feedback(error.message, true);
  } finally {
    editorBusy = false;
    updateControls();
  }
}

text.addEventListener("input", () => {
  draftRevision += 1;
  checkDraft();
});
byId("clear-text").addEventListener("click", () => {
  draftRevision += 1;
  text.value = "";
  file.value = "";
  feedback("");
  checkDraft();
});

file.addEventListener("change", () => {
  const selected = file.files[0];
  if (!selected) return;
  const revision = ++draftRevision;
  file.value = "";
  if (!/\.txt$/i.test(selected.name)) {
    feedback("Choose a .txt file.", true);
    return;
  }
  const byteLimit = device?.text_byte_limit ?? 4 * inputLimit;
  if (selected.size > byteLimit + 3) {
    feedback("The file exceeds the " + byteLimit + "-byte input limit.", true);
    return;
  }
  const reader = new FileReader();
  reader.addEventListener("load", () => {
    if (revision !== draftRevision) return;
    text.value = reader.result;
    checkDraft();
    feedback("Loaded " + selected.name + ".");
  });
  reader.addEventListener("error", () => {
    if (revision === draftRevision) feedback("Could not read the text file.", true);
  });
  reader.readAsText(selected, "UTF-8");
});

byId("claim").addEventListener("click", () => run("hello", {}, "Control requested."));
byId("queue").addEventListener("click", () => queueEditor(false));
byId("start-text").addEventListener("click", () => queueEditor(true));
for (const [id, type] of Object.entries({ play: "play", pause: "pause", resume: "resume", next: "next", stop: "stop", clear: "clear" })) {
  byId(id).addEventListener("click", () => {
    if (type === "clear" || type === "stop") startIntent += 1;
    if (type === "clear") queuedText = null;
    run(type, {}, "");
  });
}
byId("show-letter").addEventListener("click", () => run("manual_letter", { character: letter.value }, "Letter command accepted."));
byId("blank").addEventListener("click", () => run("manual_letter", { character: "blank" }, "Blank command accepted."));

for (const button of document.querySelectorAll("[data-pick]")) {
  button.addEventListener("click", () => {
    const dot = Number(button.dataset.pick);
    const bit = 1 << (dot - 1);
    selectedDots ^= bit;
    button.setAttribute("aria-pressed", String(Boolean(selectedDots & bit)));
    const raised = [1, 2, 3, 4, 5, 6].filter((number) => selectedDots & (1 << (number - 1)));
    byId("pattern-selection").textContent = raised.length ? "Dots " + raised.join(", ") : "Blank";
  });
}
byId("show-pattern").addEventListener("click", () =>
  run("manual_cell", { dots: selectedDots }, "Pattern command accepted."));
byId("insert-pattern").addEventListener("click", () => {
  text.setRangeText(String.fromCodePoint(0x2800 + selectedDots), text.selectionStart, text.selectionEnd, "end");
  draftRevision += 1;
  text.focus();
  checkDraft();
});

byId("settings").addEventListener("submit", (event) => {
  event.preventDefault();
  const settings = { dwell_ms: dwell.valueAsNumber };
  if (device?.version === 2) {
    settings.transition_mode = mode.value;
    settings.transition_ms = interval.valueAsNumber;
  }
  run("set_settings", settings, "Timing applied.");
});

setInterval(() => {
  if (socket?.readyState !== WebSocket.OPEN) return;
  if (Date.now() - lastMessage > 4500) socket.close();
  else command("status").catch(() => {});
}, 2000);
updateControls();
connect();
