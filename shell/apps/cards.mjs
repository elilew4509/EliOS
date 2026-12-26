// SPDX-License-Identifier: GPL-2.0-or-later
// More than signs and spaces. (Qt's engine has no \p{L}.)
const says = /[^\s!-\/:-@\[-`{-~–—]/;
// Study cards from a note: every line "mitosis – division of a cell" is one. Also with "=" or ": ", or a tab, as copied from a table.
export function read(note) {
    const out = [];
    for (const raw of note.split("\n").slice(1)) { // the first line is the title
        const line = raw.trim().replace(/^(?:[-*•☐☑]|\d{1,4}[.)])\s+/, "");
        if (line.startsWith("#"))
            continue;
        // The first sign that stands between two parts; a bare hyphen only between spaces: "well-known - famous".
        const m = /^(.+?)(?:\s*\t\s*|\s+[–—=-]\s+|:\s+)(.+)$/.exec(line);
        if (m && says.test(m[1]) && says.test(m[2]))
            out.push({ front: plain(m[1]), back: plain(m[2]) });
    }
    return out;
}
function plain(text) { return text.replace(/\*\*(\S(?:.*?\S)?)\*\*/g, "$1").replace(/\*(\S(?:.*?\S)?)\*/g, "$1").trim(); }
// One round: a pile of the cards' numbers in a new order, the one that lies on top first.
export function begin(count, random = Math.random) {
    const pile = Array.from({ length: count }, (_, i) => i);
    for (let i = count - 1; i > 0; i--) {
        const j = Math.floor(random() * (i + 1));
        [pile[i], pile[j]] = [pile[j], pile[i]];
    }
    return { pile: pile, count: count, missed: [] };
}
// Known: it is laid away. Not known: it comes back after three others, so that it isn't only an echo.
export function answer(round, knew) {
    const top = round.pile[0], rest = round.pile.slice(1);
    if (top === undefined)
        return round;
    if (!knew)
        rest.splice(Math.min(3, rest.length), 0, top);
    return { pile: rest, count: round.count, missed: knew || round.missed.includes(top) ? round.missed : round.missed.concat([top]) };
}
