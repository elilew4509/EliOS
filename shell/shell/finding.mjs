// SPDX-License-Identifier: GPL-2.0-or-later
import { plain } from "units.mjs";
// What the search on the home screen shows, in this order. Each row: kind, name, detail, icon or glyph, and what to open.
export function rows(text, apps, pages, sum, events, found, measure, meaning) {
    const t = text.trim();
    if (!t)
        return [];
    const out = apps.map(a => ({ kind: "app", name: a.name, detail: "", icon: a.icon, glyph: "", open: a.id }));
    if (sum !== "")
        out.push({ kind: "sum", name: "= " + sum, detail: "", icon: "", glyph: "calculator", open: written(t) });
    else if (measure)
        out.push({ kind: "sum", name: "= " + measure.text, detail: "", icon: "", glyph: "calculator", open: measure.number });
    if (t.length > 1) {
        const words = t.toLowerCase().split(/\s+/);
        for (const p of pages)
            if (words.every(w => (" " + p.name + " " + p.words).toLowerCase().includes(" " + w)))
                out.push({ kind: "page", name: p.name, detail: "Settings", icon: "", glyph: p.glyph, open: p.id });
        for (const e of events)
            out.push({ kind: "event", name: e.title, detail: e.when, icon: "", glyph: "calendar", open: e.day });
        for (const f of found)
            out.push({ kind: f.kind, name: f.title, detail: f.detail, icon: "", glyph: f.kind === "note" ? "check-list" : "file", open: f.path });
        if (meaning && meaning.word !== undefined)
            out.push({ kind: "word", name: meaning.word, detail: meaning.meanings[0].text, icon: "", glyph: "dictionary", open: meaning.asked });
        const address = /^(https?:\/\/)?[a-z0-9-]+(\.[a-z0-9-]+)*\.[a-z]{2,}(:\d+)?(\/\S*)?$/i.test(t);
        out.push({ kind: "web", name: address ? "Open " + t : "Search the web for \"" + t + "\"", detail: "", icon: "", glyph: "globe",
            open: !address ? "https://duckduckgo.com/?q=" + encodeURIComponent(t) : /^https?:/i.test(t) ? t : "https://" + t });
    }
    return out;
}
// A sum as people type it on a keyboard, in the calculator's own signs; "" if it is none: "2048" and "e" are words here.
export function written(text) {
    const t = text.trim().replace(/=$/, "").trim();
    if (!/\d/.test(t) || !/[-+*\/×÷^%!²√(−]|\dx\d|\d x \d/.test(t) || /^\d{1,4}([-\/.])\d{1,2}\1\d{1,4}$/.test(t)) // the last one is a date
        return "";
    return plain(t).replace(/(\d)\s*x\s*(?=\d)/g, "$1×").replace(/\*/g, "×").replace(/\//g, "÷").replace(/-/g, "−").replace(/sqrt/gi, "√").replace(/\bpi\b/gi, "π").replace(/\s/g, "");
}
// The row that Return opens: the chosen one. The web only if somebody went there: what is typed here goes nowhere by itself.
export function chosen(rows, index, picked) {
    const row = rows[Math.max(0, index)];
    return row && (row.kind !== "web" || picked) ? row : null;
}
