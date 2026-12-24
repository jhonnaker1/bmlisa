//
// media.js
//
// The disks in the Lisa's drives (GET /api/media): the dashboard's Disks
// card, and putting a disk image from the Files page in a drive. From BMNeXT,
// through BMAmiga and BMTRS80.
//
// This file is part of BMLisa, a bare metal Apple Lisa emulator for the
// Raspberry Pi. See LICENSE for licensing details.
//

import { $ } from "./util.js";
import * as api from "./api.js";
import { diskKind } from "./machine.js";
import { popupConfirm } from "./popup-dialog.js";

const KINDS = { floppy: "Disk Copy 4.2", hard: "ProFile" };

// Changing the hard disk is switching the Lisa off and on.
const HARD_DISK_TEXT = "Shut the Lisa down first (its power button, F10): " +
  "what isn't saved is lost.";

let drives = [];

// Asks which drives there are. On failure the last answer stays.
export async function loadDrivesInUse() {
  drives = (await api.getMedia()).drives;
}

const fileName = (path) => path.slice(path.lastIndexOf("/") + 1);

// ---- the Disks card ----

function message(text, isErr = false) {
  $("action-msg").className = isErr ? "msg err" : "msg";
  $("action-msg").textContent = text;
}

async function eject(d, button) {
  if (d.kind === "hard" && !(await popupConfirm({
    title: "Take the hard disk out?",
    text: "The Lisa starts again without one. " + HARD_DISK_TEXT,
    ok: "Take it out",
    danger: true,
  }))) return;
  button.disabled = true;
  try {
    await api.ejectDisk(d.id);
    message("Ejected " + fileName(d.image) + ".");
  } catch (e) {
    message("Could not eject " + fileName(d.image) + " — " + e.message, true);
  }
  refreshDisks();
}

// The floppy drives and the hard disk.
export async function refreshDisks() {
  try {
    await loadDrivesInUse();
  } catch (e) {
    return;   // the status shows that it's offline
  }
  const box = $("d-drives");
  // Not from under a finger or the keyboard when nothing has changed.
  const state = JSON.stringify(drives);
  if (box.dataset.state === state && !box.querySelector(":disabled")) return;
  box.dataset.state = state;
  box.replaceChildren();
  for (const d of drives) {
    const unit = document.createElement("span");
    unit.className = "unit";
    unit.textContent = d.name;
    const img = document.createElement("span");
    img.className = d.inserted ? "img" : "img empty";
    img.textContent = d.inserted ? fileName(d.image) : "(empty)";
    img.title = d.image;
    const kind = document.createElement("span");
    kind.className = "kind";
    kind.textContent = KINDS[d.kind] || "";
    const text = document.createElement("div");
    text.append(img, kind);
    const button = document.createElement("button");
    button.type = "button";
    button.className = "btn";
    button.textContent = "Eject";
    button.setAttribute("aria-label", button.textContent + " " + d.name);
    button.style.visibility = d.inserted ? "" : "hidden";
    button.addEventListener("click", () => eject(d, button));
    box.append(unit, text, button);
  }
}

// ---- putting one in, from the Files page ----

async function insert(drive, e, vol, path, show) {
  if (drive.kind === "hard" && !(await popupConfirm({
    title: "Use " + e.name + " as the hard disk?",
    text: "The Lisa starts again from it. " + HARD_DISK_TEXT,
    ok: "Use it",
  }))) return;
  show("Putting " + e.name + " in…");
  try {
    await api.insertDisk(drive.id, vol, path);
    show(e.name + (drive.kind === "hard" ? " is the hard disk." : " is in the " + drive.name.toLowerCase() + " drive."));
  } catch (err) {
    show("Could not put " + e.name + " in — " + err.message, true);
  }
  loadDrivesInUse().catch(() => {});
}

// The Actions of file `e` that put it in a drive. SHOW(text, isErr) tells how
// it went.
export function insertActions(e, vol, path, show) {
  const kind = diskKind((e.name.split(".").pop() || "").toLowerCase(), e.size);
  if (!kind) return [];
  return drives.filter((d) => d.kind === kind).map((d) => ({
    label: kind === "hard" ? "Use as the hard disk" : "Put in the " + d.name.toLowerCase() + " drive",
    run: () => insert(d, e, vol, path, show),
  }));
}
