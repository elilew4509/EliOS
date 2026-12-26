// SPDX-License-Identifier: GPL-2.0-or-later
// "5 mi in km", "72 F to C", "1/2 cup in ml", "5'11\" in cm": measures, for the search on the home screen.
// Every kind has a base; a unit is how many of it. Cups, gallons and tons are those of the United States.
const kinds = [
    { mm: 0.001, cm: 0.01, m: 1, km: 1000, in: 0.0254, ft: 0.3048, yd: 0.9144, mi: 1609.344, nmi: 1852, "µm": 1e-6, nm: 1e-9, ly: 9.4607304725808e15 },
    { mg: 1e-6, g: 0.001, kg: 1, t: 1000, oz: 0.028349523125, lb: 0.45359237, st: 6.35029318, ton: 907.18474 },
    { ml: 0.001, cl: 0.01, dl: 0.1, l: 1, tsp: 0.00492892159375, tbsp: 0.01478676478125, "fl oz": 0.0295735295625, cup: 0.2365882365, pt: 0.473176473, qt: 0.946352946, gal: 3.785411784, "cm³": 0.001, "m³": 1000, "in³": 0.016387064, "ft³": 28.316846592 },
    { "mm²": 1e-6, "cm²": 1e-4, "m²": 1, "km²": 1e6, "in²": 0.00064516, "ft²": 0.09290304, "yd²": 0.83612736, "mi²": 2589988.110336, acre: 4046.8564224, ha: 1e4 },
    { "m/s": 1, "km/h": 1 / 3.6, mph: 0.44704, kn: 1852 / 3600, "ft/s": 0.3048 },
    { ms: 0.001, s: 1, min: 60, h: 3600, d: 86400, wk: 604800, yr: 31557600 },
    { J: 1, kJ: 1000, cal: 4.184, kcal: 4184, Wh: 3600, kWh: 3.6e6, eV: 1.602176634e-19 },
    { Pa: 1, hPa: 100, kPa: 1000, bar: 1e5, atm: 101325, psi: 6894.757293168, mmHg: 133.322387415 },
    { W: 1, kW: 1000, hp: 745.6998715822702 },
    { bit: 0.125, B: 1, KB: 1e3, MB: 1e6, GB: 1e9, TB: 1e12, KiB: 1024, MiB: 1048576, GiB: 1073741824 },
    { "°": Math.PI / 180, rad: 1 },
];
const heat = { "°C": [1, 273.15], "°F": [5 / 9, 459.67 * 5 / 9], K: [1, 0] }; // kelvin = a × v + b
const also = {
    millimeter: "mm", centimeter: "cm", meter: "m", metre: "m", kilometer: "km", kilometre: "km", inch: "in", inche: "in", "\"": "in", foot: "ft", feet: "ft", "'": "ft", yard: "yd", mile: "mi", "nautical mile": "nmi", micrometer: "µm", um: "µm", nanometer: "nm", "light year": "ly", "light-year": "ly",
    milligram: "mg", gram: "g", kilogram: "kg", kilo: "kg", tonne: "t", ounce: "oz", pound: "lb", stone: "st",
    milliliter: "ml", centiliter: "cl", deciliter: "dl", liter: "l", litre: "l", teaspoon: "tsp", tablespoon: "tbsp", "fluid ounce": "fl oz", floz: "fl oz", pint: "pt", quart: "qt", gallon: "gal", cc: "cm³",
    hectare: "ha", kmh: "km/h", kph: "km/h", "mi/h": "mph", "miles per hour": "mph", knot: "kn", fps: "ft/s",
    millisecond: "ms", second: "s", sec: "s", minute: "min", hour: "h", hr: "h", day: "d", week: "wk", year: "yr",
    joule: "J", kilojoule: "kJ", calorie: "cal", kilocalorie: "kcal", pascal: "Pa", atmosphere: "atm", watt: "W", kilowatt: "kW", horsepower: "hp",
    byte: "B", kilobyte: "KB", megabyte: "MB", gigabyte: "GB", terabyte: "TB", degree: "°", deg: "°", radian: "rad",
    c: "°C", celsius: "°C", f: "°F", fahrenheit: "°F", kelvin: "K",
};
const byName = {};
for (const kind of [...kinds, heat]) for (const unit in kind) byName[unit.toLowerCase()] = { unit: unit, kind: kind };
function find(text) {
    const t = text.trim().toLowerCase().replace(/\.$/, "").replace(/^(?:(?:degrees?|deg)\s+|°\s*)(?=[a-z])/, "").replace(/^(?:square|sq\.?) (.+)$/, "$1²").replace(/^cubic (.+)$/, "$1³").replace(/\^?2$/, "²").replace(/\^?3$/, "³");
    const power = /[²³]$/.exec(t), root = power ? t.slice(0, -1) : t;
    for (const name of [root, root.replace(/s$/, "")]) {
        const short = also[name] || name, hit = byName[(power ? short + power[0] : short).toLowerCase()];
        if (hit) return hit;
    }
    return null;
}
// "1,000.5" and "1,5"; a comma before three digits parts thousands, as it does in America.
export function plain(text) { return text.replace(/(^|[^\d.,])([1-9]\d{0,2}(?:,\d{3})+)(?![\d,])/g, (_, before, n) => before + n.replace(/,/g, "")).replace(/,(?=\d)/g, "."); }
function number(text) {
    const m = /^(-|−)?(?:(\d*\.?\d+|\d+\.)|(?:(\d+)\s+)?(\d+)\s*\/\s*(\d+))$/.exec(plain(text.trim()));
    if (!m) return NaN;
    const v = m[2] !== undefined ? Number(m[2]) : Number(m[3] || 0) + Number(m[4]) / Number(m[5]);
    return m[1] ? -v : v;
}
// { value, unit }, or null if it isn't a measure and the unit it is wanted in
export function convert(text) {
    const words = text.trim().replace(/\s*(?:=\s*\??|\?)$/, "").split(/\s+/);
    for (let i = words.length - 2; i > 0; i--) { // from the end: "5 in in cm"
        if (!/^(?:in|to|as|into)$/i.test(words[i])) continue;
        const to = find(words.slice(i + 1).join(" ")), left = words.slice(0, i).join(" ");
        if (!to) continue;
        const tall = /^(\d+)\s*(?:'|’|ft|feet|foot)\s*(\d+(?:\.\d+)?)\s*(?:"|”|''|in|inches)?$/i.exec(left);
        const m = tall ? null : /^([-−]?[\d.,\/ ]*\d\.?)\s*([^\d\s.,\/].*)$/.exec(left);
        const from = tall ? byName.ft : m ? find(m[2]) : null, v = tall ? Number(tall[1]) + Number(tall[2]) / 12 : m ? number(m[1]) : NaN;
        if (!from || from.kind !== to.kind || !Number.isFinite(v)) continue;
        const a = from.kind[from.unit], b = to.kind[to.unit];
        const out = from.kind === heat ? (a[0] * v + a[1] - b[1]) / b[0] : v * a / b;
        return Number.isFinite(out) ? { value: Math.abs(out) < 1e-9 && from.kind === heat ? 0 : Number(out.toPrecision(8)), unit: to.unit } : null;
    }
    return null;
}
