// SPDX-License-Identifier: GPL-2.0-or-later
// A small expression evaluator: + − × ÷ % ^ ² ! √, brackets, functions, π and e. Never eval(). null: not an expression.
const names = ["sin⁻¹", "cos⁻¹", "tan⁻¹", "sin", "cos", "tan", "ln", "log"];
const snap = v => Math.abs(v) < 1e-15 ? 0 : v; // sin(180°) is 0 and not 0.0000000000000001
function factorial(n) {
    if (!Number.isInteger(n) || n < 0 || n > 170) return NaN;
    let v = 1;
    for (let i = 2; i <= n; i++) v *= i;
    return v;
}
export function evaluate(text, degrees = true) {
    const s = text.replace(/\s/g, "").replace(/−/g, "-").replace(/×/g, "*").replace(/÷/g, "/"), turn = degrees ? Math.PI / 180 : 1;
    let i = 0, depth = 0, percent = false; // percent: what was read last is a bare "10%"
    function apply(name, v) {
        switch (name) {
        case "sin": return snap(Math.sin(v * turn));
        case "cos": return snap(Math.cos(v * turn));
        case "tan": return snap(Math.sin(v * turn)) / snap(Math.cos(v * turn));
        case "sin⁻¹": return Math.asin(v) / turn;
        case "cos⁻¹": return Math.acos(v) / turn;
        case "tan⁻¹": return Math.atan(v) / turn;
        case "ln": return Math.log(v);
        case "log": return Math.log10(v);
        }
    }
    function value() { // a number, a constant, a bracket, or a function of one of these
        if (depth > 100) return null;
        if (s[i] === "π") { i++; return Math.PI; }
        if (s[i] === "e") { i++; return Math.E; }
        if (s[i] === "√") {
            i++; depth++;
            const v = value();
            depth--;
            return v === null ? null : Math.sqrt(v);
        }
        const name = names.find(n => s.startsWith(n + "(", i));
        if (name) i += name.length;
        if (s[i] === "(") {
            i++; depth++;
            const v = sum();
            // The last brackets may be left open: "√(9" is clear enough.
            if (v === null || (i < s.length && s[i] !== ")")) return null;
            i++; depth--;
            return name ? apply(name, v) : v;
        }
        const m = /^(\d+\.?\d*|\.\d+)/.exec(s.slice(i));
        if (!m) return null;
        i += m[0].length;
        return Number(m[0]);
    }
    function power() {
        let v = value();
        percent = false;
        while (v !== null && i < s.length && "%²!".includes(s[i])) {
            const op = s[i++];
            v = op === "%" ? v / 100 : op === "²" ? v * v : factorial(v);
            percent = op === "%";
        }
        if (v !== null && s[i] === "^") {
            i++; depth++;
            const w = depth > 100 ? null : signed(); // from the right: 2^3^2 is 2^9
            depth--; percent = false;
            return w === null ? null : Math.pow(v, w);
        }
        return v;
    }
    function signed() { // −3² is −9
        let minus = false;
        while (s[i] === "-") { i++; minus = !minus; }
        const v = power();
        return v === null ? null : minus ? -v : v;
    }
    function product() {
        let v = signed();
        while (v !== null && i < s.length && !"+-)^%²!".includes(s[i])) { // 2(3), 2π and 2√3 are products; 1.2.3 is nothing
            if (/[\d.]{2}/.test(s.slice(i - 1, i + 1))) return null;
            const op = s[i];
            if (op === "*" || op === "/") i++;
            const w = signed();
            if (w === null) return null;
            v = op === "/" ? v / w : v * w;
            percent = false;
        }
        return v;
    }
    function sum() {
        let v = product();
        while (v !== null && (s[i] === "+" || s[i] === "-")) {
            const op = s[i++], w = product();
            if (w === null) return null;
            const part = percent ? v * w : w; // 200 + 10% is 220, as on every phone
            v = op === "+" ? v + part : v - part;
            percent = false;
        }
        return v;
    }
    const v = s ? sum() : null;
    return v === null || i < s.length || !Number.isFinite(v) ? null : v;
}
export function format(v) {
    const r = Number(v.toPrecision(12)); // hides 0.1 + 0.2 = 0.30000000000000004
    return (Math.abs(r) >= 1e15 ? r.toExponential() : String(Object.is(r, -0) ? 0 : r)).replace(/e\+?(-?\d+)$/, "×10^$1").replace(/-/g, "−");
}
// What a key adds. A result is one value: squaring −3 or 2×10^21 needs brackets around it.
export function append(expression, key, done) {
    if (done && !"+−×÷^²!%".includes(key)) return key;
    if (done && "^²!%".includes(key) && !/^[\d.]+$/.test(expression)) return "(" + expression + ")" + key;
    return expression + key;
}
export function shorten(expression) {
    const name = names.find(n => expression.endsWith(n + "("));
    return expression.slice(0, name ? -name.length - 1 : -1);
}
