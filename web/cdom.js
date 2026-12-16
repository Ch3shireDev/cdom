// cdom.js - the whole browser side of CDOM.
// Loads a wasm module built from C, applies its command buffer to the DOM,
// and feeds DOM events back as a queue the C code polls.
// The command format is documented in cdom.h (enum cdom_command).

const COMMAND_CREATE = 1;
const COMMAND_APPEND = 2;
const COMMAND_TEXT = 3;
const COMMAND_HIDDEN = 4;
const COMMAND_DISABLED = 5;
const EVENT_CLICK = 1;
const EVENT_INPUT = 2;
const NONE = 255;
const OWNED = new Set(["id", "hidden", "disabled"]); // state lives in C
const ATTRIBUTE = /([^\s=]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"']+)))?/g;

export async function cdomStart(url, mount) {
  const response = await fetch(url);
  const { instance } = await WebAssembly.instantiate(await response.arrayBuffer(), {});
  const wasm = instance.exports;
  const decoder = new TextDecoder();
  const encoder = new TextEncoder();
  const elements = [];

  const bytes = () => new Uint8Array(wasm.memory.buffer);
  const string = (memory, at, length) => decoder.decode(memory.subarray(at, at + length));

  function setText(element, text) {
    if (element.nodeType === Node.TEXT_NODE) element.data = text;
    else if (element.tagName === "INPUT") { if (element.value !== text) element.value = text; }
    else element.textContent = text;
  }

  function create(index, events, name, attributes) {
    if (name === "#text") { elements[index] = document.createTextNode(""); return; }
    const element = document.createElement(name);
    for (const match of attributes.matchAll(ATTRIBUTE)) {
      if (!OWNED.has(match[1])) element.setAttribute(match[1], match[2] ?? match[3] ?? match[4] ?? "");
    }
    if (events & EVENT_CLICK) {
      element.addEventListener("click", () => wasm.cdom_wasm_event(EVENT_CLICK, index));
    }
    if (events & EVENT_INPUT) {
      element.addEventListener("input", () => {
        const buffer = wasm.cdom_wasm_input_buffer();
        const size = wasm.cdom_wasm_input_size();
        const { written } = encoder.encodeInto(element.value, bytes().subarray(buffer, buffer + size));
        wasm.cdom_wasm_input(index, written);
        // C keeps at most CDOM_TEXT_SIZE - 1 bytes; show what C actually has.
        const memory = bytes();
        const text = wasm.cdom_wasm_node_text(index);
        let end = text;
        while (memory[end]) end++;
        const kept = string(memory, text, end - text);
        if (kept !== element.value) element.value = kept;
      });
    }
    elements[index] = element;
  }

  function apply() {
    const memory = bytes();
    let at = wasm.cdom_wasm_commands();
    const end = at + wasm.cdom_wasm_command_length();
    while (at < end) {
      const command = memory[at++];
      const index = memory[at++];
      if (command === COMMAND_CREATE) {
        const events = memory[at++];
        const nameLength = memory[at++];
        const name = string(memory, at, nameLength);
        at += nameLength;
        const attrLength = memory[at++];
        create(index, events, name, string(memory, at, attrLength));
        at += attrLength;
      } else if (command === COMMAND_APPEND) {
        const child = memory[at++];
        (index === NONE ? mount : elements[index]).appendChild(elements[child]);
      } else if (command === COMMAND_TEXT) {
        const length = memory[at++];
        setText(elements[index], string(memory, at, length));
        at += length;
      } else if (command === COMMAND_HIDDEN) {
        const flag = memory[at++];
        if (elements[index].nodeType === Node.ELEMENT_NODE) elements[index].hidden = flag !== 0;
      } else if (command === COMMAND_DISABLED) {
        const flag = memory[at++];
        if (elements[index].nodeType === Node.ELEMENT_NODE) elements[index].disabled = flag !== 0;
      } else {
        throw new Error(`cdom: unknown command ${command}`);
      }
    }
  }

  mount.replaceChildren();
  wasm.app_init();
  apply();
  // Polling, like a main loop on a device: one app_frame per animation frame.
  let reported = false;
  function frame() {
    wasm.app_frame();
    apply();
    if (!reported && wasm.cdom_assert_line()) {
      reported = true;
      console.error(`cdom: assertion failed at cdom.h:${wasm.cdom_assert_line()}`);
    }
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
  return wasm;
}
