// A new version of the game reading an old save (onboarding chapter 11; from save-data.html section
// 5). Loading matches the file's records to the struct's fields by the hash of the field's name: a
// record with no field is skipped, a field with no record keeps its default, a record whose type
// changed is skipped, and arrays copy what fits (duality/save/save.cpp's decode). Keep the cases the
// same as that code.
//
//     <div data-widget="save-versions"></div>

(function () {
  "use strict";
  // Version 1's struct and the values in the player's file.
  const V1 = [
    { name: "best", type: "int", value: "4210" },
    { name: "musicOn", type: "bool", value: "false" },
    { name: "stars", type: "uint8_t[4]", value: "{3, 2, 3, 1}" },
  ];
  const CASES = {
    add: { label: "adds a field", fields: [
      { name: "best", type: "int", def: "0" }, { name: "musicOn", type: "bool", def: "true" },
      { name: "stars", type: "uint8_t[4]", def: "{}" }, { name: "games", type: "int", def: "0" }],
      note: "games is new, so it starts at its default, and everything else is kept." },
    remove: { label: "removes a field", fields: [
      { name: "best", type: "int", def: "0" }, { name: "stars", type: "uint8_t[4]", def: "{}" }],
      note: "musicOn's record has no field to go to, so it's skipped. The rest loads." },
    grow: { label: "grows an array", fields: [
      { name: "best", type: "int", def: "0" }, { name: "musicOn", type: "bool", def: "true" },
      { name: "stars", type: "uint8_t[6]", def: "{}" }],
      grown: "{3, 2, 3, 1, 0, 0}",
      note: "The 4 saved stars are copied and the 2 new ones stay 0." },
    retype: { label: "changes a type", fields: [
      { name: "best", type: "fx12", def: "0" }, { name: "musicOn", type: "bool", def: "true" },
      { name: "stars", type: "uint8_t[4]", def: "{}" }],
      lost: true, note: "best is fx12 now, so the int record is skipped and the player's best score is back to 0." },
    rename: { label: "renames a field", fields: [
      { name: "highScore", type: "int", def: "0" }, { name: "musicOn", type: "bool", def: "true" },
      { name: "stars", type: "uint8_t[4]", def: "{}" }],
      lost: true, note: "To the file, highScore is a different field from best, so the player's best score is back to 0." },
  };

  const isArray = t => t.includes("[");
  const sameKind = (a, b) => a === b || (isArray(a) && isArray(b) && a.split("[")[0] === b.split("[")[0]);

  dsw.define("save-versions", host => {
    const { h } = dsw;
    const fileBox = h("div"), structBox = h("div"), resultBox = h("div");
    const note = h("p", { class: "dsw-sm-message", "aria-live": "polite" });
    const line = (text, cls) => h("div", { class: "dsw-sv-field" + (cls ? " " + cls : ""), text });

    function show(key) {
      const c = CASES[key];
      fileBox.textContent = ""; structBox.textContent = ""; resultBox.textContent = "";
      for (const r of V1) {
        const f = c.fields.find(f => f.name === r.name);
        const used = f && sameKind(f.type, r.type);
        fileBox.append(line(r.name + " = " + r.value + (used ? "" : "  (skipped)"), used ? "kept" : "skipped"));
      }
      for (const f of c.fields) structBox.append(line(f.type + " " + f.name + " = " + f.def + ";"));
      for (const f of c.fields) {
        const r = V1.find(r => r.name === f.name);
        if (r && sameKind(f.type, r.type))
          resultBox.append(line(f.name + " = " + (r.type !== f.type ? c.grown : r.value) + "  (from the file)", "kept"));
        else
          resultBox.append(line(f.name + " = " + f.def + "  (default)", "default"));
      }
      note.className = "dsw-sm-message" + (c.lost ? " dsw-bad-text" : "");
      note.textContent = c.note;
    }

    const pick = dsw.choice({ label: "Version 2", value: "add",
      options: Object.entries(CASES).map(([value, c]) => ({ value, label: c.label })),
      onChange: show });

    host.append(h("p", { class: "dsw-title", text: "Loading version 1's save in version 2" }), pick,
      h("div", { class: "dsw-grid dsw-section" },
        h("div", { class: "dsw-card" }, h("p", { class: "dsw-small", text: "The player's file, written by version 1" }), fileBox),
        h("div", { class: "dsw-card" }, h("p", { class: "dsw-small", text: "The struct in version 2" }), structBox),
        h("div", { class: "dsw-card" }, h("p", { class: "dsw-small", text: "After save::load in version 2" }), resultBox)),
      note,
      dsw.legend([{ label: "loaded from the file", swatch: "var(--dsw-series-3)" },
        { label: "default value", swatch: null }]));
    show("add");
  });
})();
