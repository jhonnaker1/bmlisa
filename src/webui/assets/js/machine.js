//
// BMC64 - A bare metal Commodore emulator for Raspberry Pi
// Copyright (C) 2026 aminch <https://github.com/aminch>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
//
// Modified for BMA800XL from BMC64's src/webui/assets/js/machine.js: the
// Atari 800XL, without profiles and the BASIC editor.
//
// Modified for BMApple2 and BMLisa.
//
// The machine BMLisa is running and what the web UI can do on it, from the
// "machine" and "caps" of /api/status (webui_machine.cpp on the device).
//

import * as api from "./api.js";

// Nothing is offered until the device has answered.
let current = { name: "", settings: "", run: new Set(), disk: {} };

// Takes the machine from a /api/status answer.
export function setMachine(status) {
  const caps = (status && status.caps) || {};
  current = {
    name: (status && status.machine) || "",
    settings: caps.settings || "",
    run: new Set((caps.run || []).map((t) => String(t).toLowerCase())),
    disk: caps.disk || {},
  };
}

// Asks the device once; on failure the status polling fills it in later.
export async function loadMachine() {
  try {
    setMachine(await api.getStatus());
  } catch (e) {
    /* keep what we have */
  }
}

// Machine name, e.g. "Lisa 2".
export const machineName = () => current.name;

// The part before any comma (the whole name, for the Lisa).
export const machineShortName = () => current.name.split(",")[0] || "machine";

// Name for display.
export const machineDisplayName = () => current.name || "machine";

// The emulator's settings file, "/bmlisa.cfg".
export const mainSettingsFile = () => current.settings;

// Whether Autostart accepts files with this extension.
export const canRun = (ext) => current.run.has(String(ext).toLowerCase());

// Larger than any floppy image (800K), smaller than any ProFile's (5 MB).
const HARD_DISK_BYTES = 4 * 1024 * 1024;

// The kind of drive for a file with this extension and size: "floppy",
// "hard", or undefined. A .dc42, say, can be either; the device looks inside.
export function diskKind(ext, size) {
  const kind = size > HARD_DISK_BYTES ? "hard" : "floppy";
  return (current.disk[kind] || []).includes(String(ext).toLowerCase()) ? kind : undefined;
}
