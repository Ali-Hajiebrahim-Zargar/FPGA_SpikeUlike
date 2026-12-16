window.startSpikeEditor = (backend, initialData) => {
"use strict";
let data = initialData;
const request = (action,payload={}) => new Promise((resolve,reject) => {
  backend.request(action,JSON.stringify(payload),raw=>{
    try {const result=JSON.parse(raw); if(result.error) reject(new Error(result.error)); else resolve(result);}
    catch(error){reject(error);}
  });
});
let busy = false;
let bulkEnabled = false;
const bulkSelected = new Set();
const bulkDrafts = new Map();
const $ = id => document.getElementById(id);
// The optional web editor also has a numeric bit-index field. Never let a
// wheel/trackpad gesture step its value; typing and spinner buttons still work.
$("jump").addEventListener("wheel", event => {
  if (document.activeElement === event.currentTarget) {
    event.preventDefault();
    // Keep scrolling the page instead of changing the focused input.
    window.scrollBy(event.deltaMode === 1 ? event.deltaX * 16 : event.deltaX,
                    event.deltaMode === 1 ? event.deltaY * 16 : event.deltaY);
  }
}, {passive:false});
const number = n => n.toLocaleString("en-US");
const palette = {
  "Buffers": "#64748b", "Taxel": "#0f9488",
  "SA direct pad connection": "#b68924", "PAER Encoder": "#9260cc",
  "Voltage Generator": "#367ee0", "Bias Generator": "#b65e39"
};
const display = {
  "Buffers": "Output buffers", "Taxel": "Taxel array",
  "SA direct pad connection": "SA direct pad", "PAER Encoder": "PAER encoder",
  "Voltage Generator": "Voltage generators", "Bias Generator": "Bias generator"
};
function groupAdjacent(records, key) {
  const groups = [];
  for (const bit of records) {
    const last = groups[groups.length - 1];
    if (!last || last.name !== bit[key]) groups.push({name: bit[key], bits: [bit]});
    else last.bits.push(bit);
  }
  return groups;
}
function bitString(bits) { return bits.map(bit => bit.value).join(""); }
function makeBlocks() {
  if (bitString(data.records) !== data.sequence) throw new Error("Inconsistent sequence");
  const groups = groupAdjacent(data.records, "block");
  for (const block of groups) {
    block.units = groupAdjacent(block.bits, "unit");
    block.color = palette[block.name] || "#64748b";
    block.label = display[block.name] || block.name;
  }
  return groups;
}
let blocks = makeBlocks();
function isModified(bit) {
  return Boolean(data.editable && data.baseline[bit.index] !== bit.value);
}
function modifiedCount(bits) { return bits.filter(isModified).length; }
let blockIndex = Math.max(0, blocks.findIndex(b => b.name === "Taxel"));
let unitIndex = 0;
let bitIndex = 0;
let theme = 0;
let statusTimer;
function element(tag, cls, text) {
  const el = document.createElement(tag);
  if (cls) el.className = cls;
  if (text !== undefined) el.textContent = String(text);
  return el;
}
function button(cls, label, action, selected) {
  const el = element("button", cls, label);
  el.type = "button";
  el.addEventListener("click", action);
  if (selected !== undefined) el.setAttribute("aria-pressed", String(selected));
  return el;
}
function fieldColor(name, block) {
  if (name.startsWith("FA /") || name.includes("Current fraction") || name === "Voltage Ladder") return "#367ee0";
  if (name.startsWith("SA /") || name.includes("Master current")) return "#0f9488";
  if (name.includes("Pseudo") || block === "PAER Encoder") return "#9260cc";
  if (name.includes("ACE") || name.includes("NMOS") || name.includes("Pad")) return "#b68924";
  return "#64748b";
}
function setStatus(text) {
  $("status").textContent = text;
  clearTimeout(statusTimer);
  statusTimer = setTimeout(() => { $("status").textContent = ""; }, 2800);
}
async function download(bits, filename) {
  try {const result=await request("export",{bits:bitString(bits),filename}); setStatus(result.message);}
  catch(error){showError(error.message);}
}
function safeName(name) { return name.replace(/[^a-z0-9_-]+/gi, "_"); }
async function copyBits(text) {
  try {const result=await request("copy",{bits:text});setStatus(result.message);}
  catch(error){showError(error.message);}
}
const activeBlock = () => blocks[blockIndex];
const activeUnit = () => activeBlock().units[unitIndex];

function chooseBlock(i) {
  if (busy) return;
  blockIndex = i; unitIndex = 0; bitIndex = 0; $("search").value = "";
  render();
}
function renderBlocks() {
  $("map").replaceChildren(); $("blocks").replaceChildren();
  blocks.forEach((block, i) => {
    const selected = i === blockIndex;
    const seg = button(selected ? "active" : "", "", () => chooseBlock(i), selected);
    seg.style.setProperty("--accent", block.color); seg.style.flex = String(block.bits.length);
    seg.title = block.label + ": " + number(block.bits.length) + " bits";
    seg.setAttribute("aria-label", seg.title); $("map").append(seg);
    const count = modifiedCount(block.bits);
    const card = button("block" + (selected ? " active" : "") + (count ? " modified" : ""), undefined, () => chooseBlock(i), selected);
    card.style.setProperty("--accent", block.color);
    const label = element("div", "block-name");
    label.append(element("i", "dot"), document.createTextNode(block.label));
    card.append(label, element("div", "count", number(block.bits.length)),
      element("div", "muted", number(block.units.length) + " instance" + (block.units.length === 1 ? "" : "s")));
    if (count) card.append(element("div", "modified-text muted", count + " modified"));
    $("blocks").append(card);
  });
}
function renderUnits(scrollSelected = false) {
  const block = activeBlock(), filter = $("search").value.trim().toLowerCase();
  $("unit-title").textContent = block.label;
  $("unit-sub").textContent = number(block.units.length) + " instances · indices " +
    block.bits[0].index + "–" + block.bits[block.bits.length-1].index;
  $("units").className = "units" + (block.name === "Bias Generator" || block.name === "Voltage Generator" ? " long" : "");
  $("units").replaceChildren();
  let matches = 0, selectedCard;
  block.units.forEach((unit, i) => {
    if (!unit.name.toLowerCase().includes(filter)) return;
    matches++;
    const count = modifiedCount(unit.bits);
    const card = button("unit" + (unitIndex === i ? " active" : "") + (count ? " modified" : ""), undefined, () => {
      if (busy) return;
      unitIndex = i; bitIndex = 0; renderUnits(); renderInstance();
    }, i === unitIndex);
    card.style.setProperty("--accent", block.color);
    if (block.name === "Taxel" && bulkEnabled && bulkSelected.has(unit.name)) {
      card.classList.add("bulk-selected");
    }
    card.title = unit.name + " · " + bitString(unit.bits);
    const mini = element("div", "mini");
    for (const bit of unit.bits) {
      const stripe = element("i", (bit.value === "1" ? "on" : "") + (isModified(bit) ? " modified" : ""));
      stripe.style.setProperty("--accent", fieldColor(bit.field, block.name));
      mini.append(stripe);
    }
    card.append(element("div", "unit-name", unit.name), mini,
      element("div", "muted", unit.bits[0].index + " · " + unit.bits.length + " b"));
    if (count) card.append(element("div", "modified-text muted", count + " modified"));
    if (card.classList.contains("bulk-selected")) card.append(element("div","bulk-marker","Selected for bulk edit"));
    $("units").append(card);
    if (unitIndex === i) selectedCard = card;
  });
  if (!matches) $("units").append(element("p", "muted", "No matching instances"));
  $("match-count").textContent = matches + " of " + block.units.length + " instances";
  if (scrollSelected && selectedCard) selectedCard.scrollIntoView({block:"nearest"});
}
function renderInstance() {
  const block = activeBlock(), unit = activeUnit(), fields = groupAdjacent(unit.bits,"field");
  $("crumb").textContent = block.label + " / " + unit.name;
  $("selected").textContent = unit.name;
  $("length").textContent = unit.bits.length + " bits";
  $("instance-range").textContent = "Global indices " + unit.bits[0].index + "–" + unit.bits[unit.bits.length - 1].index;
  renderParameters(block, unit);
  renderBulk(block);
  $("raw").replaceChildren();
  $("fields").replaceChildren();
  fields.forEach(field => {
    const color = fieldColor(field.name, block.name);
    const raw = element("span","",bitString(field.bits));
    raw.style.setProperty("--field",color); $("raw").append(raw);
    const section = element("div", "field" + (field.bits.length >= 8 ? " wide" : ""));
    section.style.setProperty("--field",color);
    const head = element("div","fieldhead");
    head.append(element("span","",field.name),element("span","muted",field.bits.length + " bit" + (field.bits.length === 1 ? "" : "s")));
    const cells = element("div","cells");
    for (const bit of field.bits) {
      const local = bit.index - unit.bits[0].index;
      const wrap = element("div","bitwrap");
      const cell = button("bit" + (bit.value === "1" ? " on" : "") + (isModified(bit) ? " modified" : ""), bit.value, () => selectBit(local), false);
      cell.dataset.local = String(local);
      cell.title = bit.label + " · global " + bit.index;
      cell.setAttribute("aria-label", bit.field + ", " + bit.label + ", index " + bit.index + ", value " + bit.value);
      const label = bit.label.replace("denominator (b)","b").replace("numerator (a)","a");
      wrap.append(element("span","local-index",label),cell,element("span","index",bit.index));
      cells.append(wrap);
    }
    section.append(head,cells); $("fields").append(section);
  });
  selectBit(bitIndex);
}
function selectBit(i) {
  const unit = activeUnit();
  if (i < 0 || i >= unit.bits.length) return;
  bitIndex = i;
  const bit = unit.bits[i];
  for (const cell of $("fields").querySelectorAll("button.bit")) {
    const selected = Number(cell.dataset.local) === i;
    cell.classList.toggle("active",selected);
    cell.setAttribute("aria-pressed", String(selected));
  }
  $("previous-bit").disabled = bit.index === 0;
  $("next-bit").disabled = bit.index === data.records.length - 1;
  const info = $("bit-info");
  info.replaceChildren();
  info.append(element("p","detail-label",bit.field + " / " + bit.label + (isModified(bit) ? " · Modified from " + data.baseline[bit.index] : "")));
  const grid = element("div","detailgrid");
  for (const [label,value] of [["Global index",bit.index],["Local index",i],["Logical value",bit.value],
      ["SQIB (ideal)", (data.vddd * (1-Number(bit.value))).toFixed(3) + " V"]]) {
    const item = element("div");
    item.append(element("div","muted",label),element("strong","",value)); grid.append(item);
  }
  info.append(grid,element("p","detail-path",bit.path ? bit.path + ".ff_in.SQIB" : "IC instance path not specified"));
  $("jump").value = bit.index;
}
function jumpTo(index) {
  if (busy) return;
  if (!Number.isInteger(index) || index < 0 || index >= data.records.length) return;
  const bit = data.records[index];
  blockIndex = blocks.findIndex(block => block.name === bit.block);
  unitIndex = activeBlock().units.findIndex(unit => unit.name === bit.unit);
  bitIndex = index - activeUnit().bits[0].index;
  $("search").value = ""; render(true);
}
function render(scrollSelected = false) {
  renderBlocks(); renderUnits(scrollSelected); renderInstance(); renderToolbar();
}
function renderToolbar() {
  $("mode").textContent = data.editable ? "Offline editor" : "Read only";
  $("program-chip").disabled = busy || !data.editable;
  $("editor-toolbar").hidden = !data.editable;
  $("change-legend").hidden = !data.editable;
  if (!data.editable) return;
  const count = modifiedCount(data.records);
  $("change-status").textContent = (data.dirty ? "Working configuration · " : "Original configuration · ") + count + " modified bits";
  $("change-status").classList.toggle("dirty-text", Boolean(data.dirty));
  $("undo").disabled = busy || !data.can_undo;
  $("redo").disabled = busy || !data.can_redo;
  $("reset").disabled = busy || !data.dirty;
  $("save-config").disabled = busy;
  $("config-title").textContent = "Working configuration";
  $("config-note").textContent = "Edits stay in memory until Program chip is pressed. Save configuration to keep them. " + (data.program_status || "No programming command queued.") + " Hardware completion is not confirmed.";
}
function readable(value) {
  if (value === null) return "Unavailable";
  if (typeof value === "boolean") return value ? "Yes" : "No";
  if (typeof value === "number") return Number(value.toPrecision(6)).toString();
  return String(value);
}
// Keep the labels and display values separate from the encoder's boolean keys.
const taxelControls = {
  "FA disabled": {label:"FA circuit", yes:"Disabled", no:"Enabled"},
  "SA disabled": {label:"SA circuit", yes:"Disabled", no:"Enabled"},
  "SA sweep up": {label:"SA sweep direction", yes:"Up", no:"Down"},
  "AER disabled": {label:"AER switch", yes:"Disabled", no:"Enabled"},
  "Pseudo-resistor disabled": {label:"Pseudo-resistor", yes:"Disabled", no:"Enabled"},
  "ACE disabled": {label:"ACE circuit", yes:"Disabled", no:"Enabled"}
};
const taxelParameterOrder = [
  "FA disabled", "FA gain", "SA disabled", "SA gain", "SA sweep up",
  "AER disabled", "Pseudo-resistor disabled", "ACE disabled"
];
function bulkTargets(block) {
  return block.name === "Taxel" && bulkEnabled
    ? block.units.filter(unit => bulkSelected.has(unit.name)).map(unit => unit.name)
    : [activeUnit().name];
}
function refreshBulkSelection() {
  bulkDrafts.clear();
  showError("");
  renderBulk(activeBlock());
  renderUnits();
  renderParameters(activeBlock(),activeUnit());
}
function renderParameters(block, unit) {
  $("parameters").replaceChildren();
  $("electrical-results").replaceChildren();
  const params = data.parameters[block.name]?.[unit.name] || {};
  const bulk = Boolean(data.editable && block.name === "Taxel" && bulkEnabled);
  const targets = bulk ? bulkTargets(block) : [unit.name];
  const entries = block.name === "Taxel"
    ? [...taxelParameterOrder.filter(key => Object.hasOwn(params,key)),
       ...Object.keys(params).filter(key => !taxelParameterOrder.includes(key))]
        .map(key => [key,params[key]])
    : Object.entries(params);
  for (const [label,inspectedValue] of entries) {
    const values = targets.map(name => data.parameters[block.name][name][label]);
    const mixed = bulk && values.length > 0 && values.some(value => value !== values[0]);
    const value = bulk && values.length ? values[0] : inspectedValue;
    const control = block.name === "Taxel" ? taxelControls[label] : undefined;
    const panel = element("div","parameter" + (data.editable ? " editable" : ""));
    if (control && typeof value === "boolean" && label !== "SA sweep up" && !mixed) {
      panel.dataset.circuitState = value ? "disabled" : "enabled";
    }
    if (!data.editable) {
      panel.append(element("div","muted",control ? control.label : label),
        element("strong","",control ? (value ? control.yes : control.no) : readable(value)));
    } else {
      let input;
      const caption = element("label","",control ? control.label : label);
      if (typeof value === "boolean") {
        const invert = label.endsWith("disabled");
        const title = control ? control.label : invert ? label.replace(/disabled$/, "enabled") : label;
        const yes = control ? control.yes : invert ? "Disabled" : "On";
        const no = control ? control.no : invert ? "Enabled" : "Off";
        const preferred = invert ? false : true;
        let draft = bulk && bulkDrafts.has(label) ? bulkDrafts.get(label) === "true" : mixed ? null : value;
        const toggle = button("parameter-toggle","", () => {
          if (busy || !targets.length) return;
          draft = draft === null ? preferred : !draft;
          if (bulk) { bulkDrafts.set(label,String(draft)); paint(); apply.disabled = false; }
          else { paint(); editParameter(label,draft); }
        });
        const apply = bulk ? button("small bulk-apply","Apply to " + targets.length, () => {
          if (busy || !targets.length || draft === null) return;
          bulkDrafts.delete(label); editParameter(label,draft);
        }) : null;
        function paint() {
          const state = !targets.length ? "No selection" : draft === null ? "Mixed values" : draft ? yes : no;
          toggle.replaceChildren(element("span","",title),element("strong","",state));
          toggle.setAttribute("aria-pressed", draft === null ? "mixed" : String(draft === preferred));
          if (label === "SA sweep up" || draft === null || !targets.length) delete panel.dataset.circuitState;
          else panel.dataset.circuitState = draft === preferred ? "enabled" : "disabled";
        }
        panel.classList.add("boolean-row");
        toggle.disabled = busy || !targets.length;
        paint(); panel.append(toggle);
        if (apply) {apply.disabled = busy || !targets.length || !bulkDrafts.has(label); panel.append(apply);}
        $("parameters").append(panel);
        continue;
      } else {
        if (label === "Transistor type") {
          input = element("select");
          for (const [code,name] of [["n","NMOS"],["p","PMOS"]]) {
            const option = element("option","",name); option.value = code; input.append(option);
          }
        } else {
          input = element("input");
          input.type = typeof value === "number" ? "number" : "text";
          if (input.type === "number") {
            input.step = "any"; input.min = "0";
            if (label === "Target voltage (V)") input.max = String(data.vdda);
          } else input.placeholder = "e.g. 100n, 2u";
        }
        input.value = bulk && mixed ? "" : String(value);
        if (bulk && mixed) input.placeholder = "Mixed values";
        input.addEventListener("change", () => {
          if (bulk) return;
          if (input.type === "number" && (input.value === "" || !input.checkValidity())) {
            showError("Enter a valid " + label.toLowerCase());
            input.value = String(value); return;
          }
          editParameter(label,input.type === "number" ? Number(input.value) : input.value.trim());
        });
        panel.append(caption,input);
      }
      input.id = "parameter-" + label.replace(/[^a-z0-9]+/gi,"-");
      caption.htmlFor = input.id;
      input.disabled = busy || (bulk && !targets.length);
      if (bulk) {
        if (bulkDrafts.has(label)) {
          input.value = bulkDrafts.get(label);
          if (control && label !== "SA sweep up") panel.dataset.circuitState = input.value === "true" ? "disabled" : "enabled";
        }
        const apply = button("small bulk-apply","Apply to " + targets.length, () => {
          if (busy || !targets.length) return;
          if (input.value === "" || !input.checkValidity()) {
            showError("Choose a valid value for " + (control ? control.label : label)); return;
          }
          const nextValue = control ? input.value === "true" :
            input.type === "number" ? Number(input.value) : input.value.trim();
          bulkDrafts.delete(label);
          editParameter(label,nextValue);
        });
        const rememberDraft = () => {
          bulkDrafts.set(label,input.value);
          apply.disabled = busy || !targets.length || input.value === "" || !input.checkValidity();
        };
        input.addEventListener("input",rememberDraft);
        input.addEventListener("change",rememberDraft);
        apply.disabled = busy || !targets.length || input.value === "" || !input.checkValidity();
        panel.append(apply);
      }
    }
    $("parameters").append(panel);
  }
  for (const [label,value] of Object.entries(data.results?.[block.name]?.[unit.name] || {})) {
    const panel = element("div","parameter");
    panel.append(element("div","muted",label),element("strong","",readable(value)));
    $("electrical-results").append(panel);
  }
}
function renderBulk(block) {
  const visible = Boolean(data.editable && block.name === "Taxel");
  $("bulk-controls").hidden = !visible;
  $("bulk-options").hidden = !visible || !bulkEnabled;
  $("bulk-toggle").checked = bulkEnabled;
  if (!visible || !bulkEnabled) return;
  $("bulk-grid").replaceChildren();
  for (const unit of block.units) {
    const label = element("label"), input = element("input");
    input.type = "checkbox"; input.checked = bulkSelected.has(unit.name); input.disabled = busy;
    input.addEventListener("change", () => {
      if (input.checked) bulkSelected.add(unit.name); else bulkSelected.delete(unit.name);
      refreshBulkSelection();
    });
    label.append(input,document.createTextNode(unit.name)); $("bulk-grid").append(label);
  }
  $("bulk-count").textContent = bulkSelected.size + " selected";
}
function showError(message) {
  $("edit-error").textContent = message || "";
  $("edit-error").hidden = !message;
}
function setBusy(value) {
  busy = value;
  for (const node of document.querySelectorAll("#parameters input,#parameters select,#parameters button,#bulk-controls input,#bulk-controls button,#download-all,#export-block,#export-unit,#copy-unit")) node.disabled = value;
  renderToolbar();
}
async function mutate(action, payload = {}) {
  if (!data.editable || busy) return;
  showError("");
  setBusy(true);
  try {
    const result = await request(action,payload);
    data = result.state; blocks = makeBlocks();
    if (action !== "update") bulkDrafts.clear();
    setStatus(action === "update" ? "Programming chain updated for " + payload.units.length + (payload.units.length === 1 ? " instance" : " instances") : "Configuration " + action + " complete");
  } catch (error) {
    showError(error.message);
  } finally {
    setBusy(false);
    render();
  }
}
function editParameter(field,value) {
  const block = activeBlock(), unit = activeUnit();
  const units = bulkTargets(block);
  if (!units.length) {
    showError("Select at least one taxel");
    renderParameters(block,unit); return;
  }
  mutate("update",{block:block.name,units,field,value});
}
$("undo").addEventListener("click",() => mutate("undo"));
$("redo").addEventListener("click",() => mutate("redo"));
$("reset").addEventListener("click",() => {
  if (confirm("Restore the original loaded configuration? You can undo this action.")) mutate("reset");
});
$("bulk-toggle").addEventListener("change",() => {
  bulkEnabled = $("bulk-toggle").checked;
  if (bulkEnabled && !bulkSelected.size) bulkSelected.add(activeUnit().name);
  refreshBulkSelection();
});
$("bulk-all").addEventListener("click",() => {
  activeBlock().units.forEach(unit => bulkSelected.add(unit.name)); refreshBulkSelection();
});
$("bulk-clear").addEventListener("click",() => {bulkSelected.clear(); refreshBulkSelection();});
$("save-config").addEventListener("click",async () => {
  if (busy || !data.editable) return;
  setBusy(true); showError("");
  try {const result=await request("save");setStatus(result.message);}
  catch(error){showError(error.message);}
  finally {setBusy(false);render();}
});
$("program-chip").addEventListener("click",async () => {
  if (busy || !data.editable) return;
  setBusy(true);showError("");
  try {const result=await request("program");data=result.state;setStatus(result.message);}
  catch(error){showError(error.message);}
  finally {setBusy(false);render();}
});
$("total").textContent = number(data.records.length);
$("last-index").textContent = "Last transmitted · " + (data.records.length-1);
$("config-path").textContent = data.config + " · VDDA " + data.vdda + " V · VDDD " + data.vddd + " V";
$("jump").max = data.records.length - 1;
$("search").addEventListener("input",() => renderUnits());
$("download-all").addEventListener("click",() => download(data.records,"programming_bits.txt"));
$("export-block").addEventListener("click",() => download(activeBlock().bits,safeName(activeBlock().name)+"_bits.txt"));
$("export-unit").addEventListener("click",() => download(activeUnit().bits,safeName(activeUnit().name)+"_bits.txt"));
$("copy-unit").addEventListener("click",() => copyBits(bitString(activeUnit().bits)));
$("previous-bit").addEventListener("click",() => jumpTo(activeUnit().bits[bitIndex].index-1));
$("next-bit").addEventListener("click",() => jumpTo(activeUnit().bits[bitIndex].index+1));
$("jump-form").addEventListener("submit", event => {event.preventDefault(); jumpTo(Number($("jump").value));});
$("theme").addEventListener("click",() => {
  theme = (theme+1)%3;
  const label = ["auto","light","dark"][theme];
  if (theme === 0) delete document.documentElement.dataset.theme;
  else document.documentElement.dataset.theme = label;
  $("theme").textContent = "Theme: " + label;
});
render();
};
