// SPDX-License-Identifier: GPL-2.0-or-later
// A small expression evaluator: + − × ÷ % and brackets. Never eval(). null: not an expression.
export function evaluate(text) {
    const s = text.replace(/\s/g, "").replace(/−/g, "-").replace(/×/g, "*").replace(/÷/g, "/");
    let i = 0, depth = 0;
    function primary() {
        if (s[i] === "-") { i++; const v = primary(); return v === null ? null : -v; }
        let v;
        if (s[i] === "(") {
            if (++depth > 100) return null;
            i++;
            v = sum();
            if (v === null || s[i] !== ")") return null;
            i++; depth--;
        } else {
            const m = /^(\d+\.?\d*|\.\d+)(e[+-]?\d+)?/.exec(s.slice(i));
            if (!m) return null;
            i += m[0].length;
            v = Number(m[0]);
        }
        while (s[i] === "%") { i++; v /= 100; }
        return v;
    }
    function product() {
        let v = primary();
        while (v !== null && (s[i] === "*" || s[i] === "/" || s[i] === "(")) {
            const op = s[i];
            if (op !== "(") i++; // 2(3) means 2 × 3
            const w = primary();
            if (w === null) return null;
            v = op === "/" ? v / w : v * w;
        }
        return v;
    }
    function sum() {
        let v = product();
        while (v !== null && (s[i] === "+" || s[i] === "-")) {
            const op = s[i++], w = product();
            if (w === null) return null;
            v = op === "+" ? v + w : v - w;
        }
        return v;
    }
    const v = s ? sum() : null;
    return v === null || i !== s.length || !Number.isFinite(v) ? null : v;
}
export function format(v) {
    const r = Number(v.toPrecision(12)); // hides 0.1 + 0.2 = 0.30000000000000004
    return String(Object.is(r, -0) ? 0 : r).replace("-", "−").replace("e+", "e+");
}
