// make_step_animations.js - draws the animated SVG pictures shown for recipe steps that have no video clip.
// Run once with Node (node tools/make_step_animations.js); it writes web/media/steps/<id>.svg.
// This is only an asset generator: the program itself (C++) decides WHICH animation a step gets,
// see data/techniques.txt and src/core/Techniques.cpp.
//
// Every picture is built from a few reusable parts (cutting board + knife, pan on a gas hob, pot,
// bowl, oven...) so the same scene is reused for similar steps, e.g. "cut" works for any vegetable.
// The parts are shaded like a food illustration: gradients give volume, soft blurred shadows sit
// under each object, the board has wood grain and the counter a stone texture. All shared
// gradients/filters live in DEFS. Animations are plain CSS inside the SVG, so they also play inside <img>.
const fs = require("fs");
const path = require("path");
const OUT = path.join(__dirname, "..", "web", "media", "steps");

// ---------- animation helpers ----------
let keys = {}; // keyframes used by the current picture
const KEYS = {
  chop: "0%,100%{transform:translateY(-28px)}45%,60%{transform:translateY(0)}",
  slide: "0%,100%{transform:translateX(-34px)}50%{transform:translateX(34px)}",
  updown: "0%,100%{transform:translateY(-22px)}50%{transform:translateY(16px)}",
  press: "0%,100%{transform:translateY(-24px)}50%{transform:translateY(0)}",
  squash: "0%,30%,100%{transform:scale(1,1)}50%{transform:scale(1.18,.78)}",
  jig: "0%,100%{transform:translate(0,0)}25%{transform:translate(1px,-3px)}50%{transform:translate(-1px,0)}75%{transform:translate(1px,-2px)}",
  flame: "0%,100%{transform:scaleY(1)}50%{transform:scaleY(.72)}",
  rise: "0%{opacity:0;transform:translateY(0) scale(.8)}30%{opacity:.75}100%{opacity:0;transform:translateY(-46px) scale(1.4)}",
  bubble: "0%{opacity:0;transform:translateY(0) scale(.5)}20%{opacity:1}100%{opacity:0;transform:translateY(-30px) scale(1.2)}",
  fall: "0%{opacity:0;transform:translateY(-34px)}15%{opacity:1}85%{opacity:1}100%{opacity:0;transform:translateY(46px)}",
  circ: "0%,100%{transform:translate(-16px,0)}25%{transform:translate(0,5px)}50%{transform:translate(16px,0)}75%{transform:translate(0,-5px)}",
  spin: "to{transform:rotate(360deg)}",
  bob: "0%,100%{transform:translateY(0)}50%{transform:translateY(-7px)}",
  turn: "0%,40%{transform:scaleY(1)}50%{transform:scaleY(-.1)}60%,100%{transform:scaleY(1)}",
  toss: "0%,20%,100%{transform:translateY(0) scaleY(1)}45%{transform:translateY(-62px) scaleY(-1)}70%{transform:translateY(0) scaleY(1)}",
  hop: "0%,100%{transform:translateY(0)}40%{transform:translateY(-26px)}",
  tilt: "0%,100%{transform:rotate(0)}30%,75%{transform:rotate(-38deg)}",
  tiltR: "0%,100%{transform:rotate(0)}30%,75%{transform:rotate(38deg)}",
  stream: "0%,28%{opacity:0}35%,72%{opacity:1}80%,100%{opacity:0}",
  fillup: "0%,30%{transform:scaleY(.05)}78%,100%{transform:scaleY(1)}",
  grow: "0%,25%{transform:scale(.05)}70%,100%{transform:scale(1)}",
  widen: "0%,100%{transform:scaleX(.7)}50%{transform:scaleX(1.15)}",
  brown: "0%{fill:#F1DFAE}100%{fill:#C27A2C}",
  glow: "0%,100%{opacity:.35}50%{opacity:.85}",
  shake: "0%,100%{transform:rotate(150deg) translateY(0)}50%{transform:rotate(150deg) translateY(8px)}",
  dash: "to{stroke-dashoffset:-20}",
  rub: "0%,100%{transform:translateY(-26px)}50%{transform:translateY(18px)}",
  turntable: "0%,100%{transform:scaleX(1)}50%{transform:scaleX(.55)}",
  wobble: "0%,100%{transform:rotate(-2deg)}50%{transform:rotate(2deg)}",
  lid: "0%,80%,100%{transform:translateY(0)}88%{transform:translateY(-4px)}",
  puff: "0%{transform:scale(.8);fill:#F1DFAE}100%{transform:scale(1);fill:#C98638}",
};
// style for an animated element. origin is relative to the element's own box.
function A(name, dur, opts = {}) {
  keys[name] = KEYS[name] || opts.frames;
  const delay = opts.delay ? ` ${opts.delay}s` : "";
  const ease = opts.ease || "ease-in-out";
  return `style="animation:${name} ${dur}s ${ease}${delay} infinite;transform-box:fill-box;transform-origin:${opts.origin || "center"}"`;
}
// item i of n appears at its time and stays until the loop starts again (for sequences)
function seq(i, n, dur, kind = "drop") {
  const s = Math.round(10 + (i * 70) / n), e = s + 10;
  const from = kind === "drop" ? "opacity:0;transform:translateY(-70px)" : "opacity:0;transform:scale(.2)";
  const name = `${kind}${i}of${n}`;
  keys[name] = `0%,${s}%{${from}}${e}%,92%{opacity:1;transform:none}100%{opacity:0}`;
  return `style="animation:${name} ${dur}s ease-out infinite;transform-box:fill-box;transform-origin:center"`;
}

// ---------- shared gradients and filters (one copy per file, used by id) ----------
// radial(id, light, mid, dark): a ball lit from the upper left (food, ceramic).
const radial = (id, a, b, c, cx = 0.36, cy = 0.32) =>
  `<radialGradient id="${id}" cx="${cx}" cy="${cy}" r=".75"><stop offset="0" stop-color="${a}"/><stop offset=".55" stop-color="${b}"/><stop offset="1" stop-color="${c}"/></radialGradient>`;
// linear(id, [colors], vertical?): metal, wood, long vegetables.
const linear = (id, colors, vertical = true) =>
  `<linearGradient id="${id}" x1="0" y1="0" x2="${vertical ? 0 : 1}" y2="${vertical ? 1 : 0}">${colors.map((c, i) => `<stop offset="${(i / (colors.length - 1)).toFixed(2)}" stop-color="${c}"/>`).join("")}</linearGradient>`;
const DEFS =
  // soft shadows and highlights
  `<filter id="soft" x="-30%" y="-60%" width="160%" height="220%"><feGaussianBlur stdDeviation="3"/></filter>` +
  `<filter id="blur1" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="1.2"/></filter>` +
  `<filter id="steamBlur" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="2.2"/></filter>` +
  // stone countertop: fine noise on top of a warm cream gradient
  `<filter id="stone" x="0" y="0" width="100%" height="100%"><feTurbulence type="fractalNoise" baseFrequency=".85" numOctaves="2" seed="7"/><feColorMatrix values="0 0 0 0 .42  0 0 0 0 .36  0 0 0 0 .30  0 0 0 .13 0"/></filter>` +
  linear("gCounter", ["#FBF4E9", "#F1E6D4", "#E6D8C2"]) +
  `<radialGradient id="gVignette" cx=".5" cy=".45" r=".75"><stop offset=".6" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#5A4128" stop-opacity=".22"/></radialGradient>` +
  // wood (board, rolling pin, spoons) with grain lines
  linear("gWood", ["#E7B67A", "#D9A066", "#C98C4E", "#D49A5C"], false) +
  linear("gWoodEdge", ["#B47B42", "#8C5A2B"]) +
  `<pattern id="grain" width="220" height="44" patternUnits="userSpaceOnUse"><path d="M0 8q55 -4 110 2t110 -1M0 19q60 5 120 -1t100 2M0 31q50 -5 100 1t120 -2M0 39q70 3 140 -2t80 1" stroke="#9C6631" stroke-opacity=".28" stroke-width="1.2" fill="none"/></pattern>` +
  linear("gHandle", ["#6B4128", "#4A2A18", "#3A2112"]) +
  // metals
  linear("gSteel", ["#F7F9FA", "#D5DCE1", "#A9B3BA", "#E3E8EB"]) +
  linear("gSteelH", ["#8A959D", "#E8EDF0", "#B4BEC5", "#77828A"], false) +
  radial("gIron", "#4C4C4E", "#2C2C2E", "#141415", 0.45, 0.4) +
  linear("gIronSide", ["#3A3A3C", "#1B1B1C"]) +
  linear("gHob", ["#34373C", "#1E2023"]) +
  linear("gFlame", ["#E9F4FF", "#7DB7FF", "#2F6FE6", "#1E4FC0"]) +
  `<radialGradient id="gSheen" cx=".35" cy=".3" r=".7"><stop offset="0" stop-color="#FFF" stop-opacity=".55"/><stop offset=".5" stop-color="#FFF" stop-opacity=".08"/><stop offset="1" stop-color="#FFF" stop-opacity="0"/></radialGradient>` +
  radial("gWater", "#E4F4FB", "#A9D6EC", "#6FAFCF") +
  radial("gOil", "#FCE79A", "#EBC34A", "#B98A17") +
  // ceramic bowl / plate (white with the site's navy rim)
  radial("gCeramic", "#FFFFFF", "#F2EFEA", "#D6D0C6", 0.3, 0.25) +
  linear("gGlass", ["#F4FBFF", "#D7EDF8", "#BFDDEE"], false) +
  // skin for hands
  radial("gSkin", "#F6D3B2", "#E3AE85", "#B97D57") +
  // food
  radial("gPotato", "#E9CF97", "#C9A15B", "#8A6630") +
  radial("gOnion", "#F8E2B4", "#E2B46F", "#A06D33") +
  radial("gGarlic", "#FFFFFF", "#F1EBDD", "#C9BB98") +
  radial("gTomato", "#FF8A6A", "#E2412F", "#931D12") +
  linear("gCarrot", ["#FFB86A", "#F08A24", "#B45A0E"]) +
  radial("gPepper", "#FF7A5C", "#D93A2B", "#861A10") +
  radial("gCabbage", "#DDF0B6", "#A3CF70", "#5C8C34") +
  radial("gEggplant", "#A56FB3", "#6B3A7A", "#2E1238") +
  radial("gMush", "#D3A779", "#A9784F", "#64401F") +
  radial("gMeat", "#F49A8E", "#D45A5A", "#8E2C2A") +
  radial("gApple", "#FF7B6E", "#D63B33", "#8E1C17") +
  linear("gBanana", ["#FBE38A", "#F4D03F", "#C9A227"]) +
  linear("gCucumber", ["#7CC25F", "#4F9A3E", "#2C6420"]) +
  radial("gPumpkin", "#FFC07A", "#F08A24", "#A8520C") +
  linear("gSausage", ["#D88068", "#B5523B", "#6E2A1A"]) +
  radial("gDough", "#FFF8E2", "#F1DFAE", "#CDAE6E") +
  radial("gBread", "#F7D9A0", "#DDA35A", "#9C6127") +
  radial("gLeaf", "#7FC566", "#4E9A3A", "#245A1A") +
  radial("gYolk", "#FFE27A", "#F5B400", "#C77E00") +
  radial("gPancake", "#F5D08E", "#E2A54C", "#A86A24");

// ---------- small drawing helpers ----------
// soft contact shadow under an object
const shadow = (cx, cy, rx, ry, op = 0.25) => `<ellipse cx="${cx}" cy="${cy}" rx="${rx}" ry="${ry}" fill="#3B2614" opacity="${op}" filter="url(#soft)"/>`;
// specular highlight (a blurred white spot)
const shine = (cx, cy, rx, ry, op = 0.55) => `<ellipse cx="${cx}" cy="${cy}" rx="${rx}" ry="${ry}" fill="#FFFFFF" opacity="${op}" filter="url(#blur1)"/>`;

// ---------- food drawings: f(x, y) draws the item centred at x,y ----------
const FOOD = {
  potato: (x, y) => shadow(x + 3, y + 15, 26, 6) + `<path d="M${x - 27} ${y + 2}C${x - 28} ${y - 14} ${x - 10} ${y - 19} ${x + 4} ${y - 18}C${x + 22} ${y - 18} ${x + 29} ${y - 6} ${x + 27} ${y + 4}C${x + 25} ${y + 16} ${x + 8} ${y + 19} ${x - 6} ${y + 18}C${x - 20} ${y + 17} ${x - 26} ${y + 12} ${x - 27} ${y + 2}z" fill="url(#gPotato)"/>` +
    [[-10, -4], [11, 6], [2, -10], [-15, 8]].map(([dx, dy]) => `<ellipse cx="${x + dx}" cy="${y + dy}" rx="2.2" ry="1.4" fill="#6E4F22" opacity=".55"/>`).join("") + shine(x - 9, y - 9, 8, 3.5, 0.35),
  onion: (x, y) => shadow(x + 3, y + 18, 20, 5) + `<circle cx="${x}" cy="${y}" r="21" fill="url(#gOnion)"/>` +
    `<path d="M${x - 12} ${y - 15}Q${x - 2} ${y + 1} ${x - 11} ${y + 17}M${x + 12} ${y - 15}Q${x + 2} ${y + 1} ${x + 11} ${y + 17}M${x} ${y - 20}V${y + 20}" stroke="#9A6A32" stroke-opacity=".45" fill="none"/>` +
    `<path d="M${x} ${y - 20}q-2 -8 -6 -11M${x} ${y - 20}q2 -9 5 -11" stroke="#9A6A32" stroke-width="2" fill="none" stroke-linecap="round"/>` + shine(x - 8, y - 9, 6, 4),
  garlic: (x, y) => shadow(x + 2, y + 17, 20, 4) + `<path d="M${x} ${y - 22}C${x + 6} ${y - 12} ${x + 24} ${y - 6} ${x + 20} ${y + 8}C${x + 16} ${y + 20} ${x - 16} ${y + 20} ${x - 20} ${y + 8}C${x - 24} ${y - 6} ${x - 6} ${y - 12} ${x} ${y - 22}z" fill="url(#gGarlic)"/>` +
    `<path d="M${x} ${y - 14}V${y + 16}M${x - 9} ${y - 6}Q${x - 6} ${y + 6} ${x - 8} ${y + 16}M${x + 9} ${y - 6}Q${x + 6} ${y + 6} ${x + 8} ${y + 16}" stroke="#B9AA85" stroke-opacity=".7" fill="none"/>` +
    `<path d="M${x - 6} ${y + 17}q6 4 12 0" stroke="#8C7A55" stroke-width="2" fill="none"/>` + shine(x - 8, y - 2, 4, 7, 0.6),
  tomato: (x, y) => shadow(x + 3, y + 18, 21, 5) + `<circle cx="${x}" cy="${y}" r="21" fill="url(#gTomato)"/>` +
    `<path d="M${x - 10} ${y - 18}l10 5 10 -5 -4 8 -6 -2 -6 2z" fill="url(#gLeaf)"/><path d="M${x} ${y - 16}v-6" stroke="#3B6E2A" stroke-width="2.5" stroke-linecap="round"/>` + shine(x - 8, y - 8, 6, 4, 0.7),
  carrot: (x, y) => shadow(x - 2, y + 9, 34, 4) + `<path d="M${x - 36} ${y - 8}Q${x - 39} ${y} ${x - 36} ${y + 8}L${x + 30} ${y + 2.5}Q${x + 34} ${y} ${x + 30} ${y - 2.5}z" fill="url(#gCarrot)"/>` +
    [-24, -10, 6, 18].map((d) => `<path d="M${x + d} ${y - 5}q2 5 0 10" stroke="#A9520C" stroke-opacity=".45" fill="none"/>`).join("") +
    `<path d="M${x - 37} ${y}c-6 -4 -10 -10 -12 -14M${x - 37} ${y}c-8 -1 -12 -2 -16 -1M${x - 37} ${y}c-6 4 -9 9 -12 13" stroke="#3E8E3E" stroke-width="2.5" fill="none" stroke-linecap="round"/>` + shine(x - 6, y - 4, 22, 1.8, 0.45),
  pepper: (x, y) => shadow(x + 3, y + 20, 22, 5) + `<path d="M${x - 20} ${y - 12}Q${x} ${y - 24} ${x + 20} ${y - 12}Q${x + 26} ${y + 14} ${x + 8} ${y + 20}Q${x} ${y + 14} ${x - 8} ${y + 20}Q${x - 26} ${y + 14} ${x - 20} ${y - 12}z" fill="url(#gPepper)"/>` +
    `<path d="M${x - 2} ${y - 16}Q${x - 4} ${y + 4} ${x} ${y + 16}" stroke="#7A160C" stroke-opacity=".35" stroke-width="2" fill="none"/>` +
    `<path d="M${x} ${y - 17}q0 -8 5 -12" stroke="#2F6B22" stroke-width="4" fill="none" stroke-linecap="round"/>` + shine(x - 10, y - 4, 4, 9, 0.6),
  cabbage: (x, y) => shadow(x + 3, y + 22, 25, 5) + `<circle cx="${x}" cy="${y}" r="25" fill="url(#gCabbage)"/>` +
    `<path d="M${x} ${y - 25}V${y + 25}M${x} ${y}Q${x - 14} ${y - 8} ${x - 22} ${y - 12}M${x} ${y + 8}Q${x + 14} ${y} ${x + 22} ${y - 6}M${x} ${y - 10}Q${x + 12} ${y - 16} ${x + 16} ${y - 20}M${x} ${y + 14}Q${x - 12} ${y + 10} ${x - 20} ${y + 12}" stroke="#EEF8D8" stroke-opacity=".8" stroke-width="1.6" fill="none"/>` + shine(x - 9, y - 10, 7, 5, 0.4),
  eggplant: (x, y) => shadow(x + 4, y + 14, 32, 5) + `<path d="M${x - 28} ${y - 6}C${x - 20} ${y - 18} ${x + 26} ${y - 20} ${x + 38} ${y - 2}C${x + 42} ${y + 12} ${x + 20} ${y + 18} ${x - 6} ${y + 14}C${x - 24} ${y + 12} ${x - 32} ${y + 4} ${x - 28} ${y - 6}z" fill="url(#gEggplant)"/>` +
    `<path d="M${x - 26} ${y - 9}q-10 9 -2 19l9 -6 -2 -8z" fill="url(#gLeaf)"/>` + shine(x + 4, y - 9, 18, 3, 0.55),
  mushroom: (x, y) => shadow(x + 2, y + 18, 20, 4) + `<path d="M${x - 7} ${y}h14l2 17q-9 4 -18 0z" fill="#EFE3CF" stroke="#C9B48F" stroke-width=".8"/>` +
    `<path d="M${x - 25} ${y + 1}Q${x - 24} ${y - 28} ${x} ${y - 29}Q${x + 24} ${y - 28} ${x + 25} ${y + 1}Q${x} ${y + 5} ${x - 25} ${y + 1}z" fill="url(#gMush)"/>` + shine(x - 8, y - 18, 7, 3.5, 0.4),
  meat: (x, y) => shadow(x + 3, y + 16, 30, 5) + `<path d="M${x - 30} ${y - 6}Q${x - 30} ${y - 16} ${x - 18} ${y - 16}H${x + 22}Q${x + 31} ${y - 14} ${x + 30} ${y - 2}Q${x + 31} ${y + 14} ${x + 16} ${y + 16}H${x - 20}Q${x - 31} ${y + 14} ${x - 30} ${y - 6}z" fill="url(#gMeat)"/>` +
    `<path d="M${x - 22} ${y - 5}q10 6 22 -2q6 -4 12 2M${x - 10} ${y + 8}q10 -4 20 2" stroke="#FBE6DF" stroke-opacity=".8" stroke-width="2" fill="none"/>` +
    `<path d="M${x - 30} ${y + 4}q-1 8 8 11" stroke="#FFF3EA" stroke-width="3" fill="none" opacity=".8"/>` + shine(x - 12, y - 10, 10, 2.5, 0.5),
  herbs: (x, y) => [-14, -5, 4, 13].map((d, i) => `<path d="M${x + d} ${y + 18}Q${x + d - 2} ${y + 4} ${x + d} ${y - 6}" stroke="#2F6B22" stroke-width="1.6" fill="none"/>` +
    `<path d="M${x + d} ${y - 18 + (i % 2) * 6}c7 4 7 13 0 17c-7 -4 -7 -13 0 -17z" fill="url(#gLeaf)"/>` +
    `<path d="M${x + d - 5} ${y - 4 + (i % 2) * 4}c-6 0 -9 -4 -9 -7c4 -1 8 1 9 7z" fill="url(#gLeaf)"/>`).join(""),
  apple: (x, y) => shadow(x + 3, y + 17, 20, 5) + `<path d="M${x} ${y - 14}C${x - 10} ${y - 22} ${x - 22} ${y - 14} ${x - 21} ${y}C${x - 20} ${y + 16} ${x - 8} ${y + 22} ${x} ${y + 18}C${x + 8} ${y + 22} ${x + 20} ${y + 16} ${x + 21} ${y}C${x + 22} ${y - 14} ${x + 10} ${y - 22} ${x} ${y - 14}z" fill="url(#gApple)"/>` +
    `<path d="M${x} ${y - 14}q-1 -7 2 -12" stroke="#5B3A1E" stroke-width="2.5" fill="none" stroke-linecap="round"/><path d="M${x + 2} ${y - 22}c6 -5 12 -3 14 0c-5 4 -10 4 -14 0z" fill="url(#gLeaf)"/>` + shine(x - 9, y - 6, 4, 7, 0.6),
  banana: (x, y) => shadow(x, y + 12, 32, 4) + `<path d="M${x - 34} ${y - 10}Q${x} ${y + 26} ${x + 34} ${y - 10}Q${x} ${y + 8} ${x - 34} ${y - 10}z" fill="url(#gBanana)"/>` +
    `<path d="M${x - 34} ${y - 10}l-4 -3M${x + 34} ${y - 10}l3 -4" stroke="#5B3A1E" stroke-width="3" stroke-linecap="round"/>` +
    `<path d="M${x - 26} ${y - 4}Q${x} ${y + 14} ${x + 26} ${y - 4}" stroke="#FFF6C8" stroke-opacity=".7" stroke-width="2" fill="none"/>`,
  cucumber: (x, y) => shadow(x + 2, y + 11, 35, 4) + `<rect x="${x - 36}" y="${y - 10}" width="72" height="20" rx="10" fill="url(#gCucumber)"/>` +
    [-24, -12, 0, 12, 24].map((d, i) => `<circle cx="${x + d}" cy="${y - 2 + (i % 2) * 4}" r="1" fill="#D7F0B5" opacity=".8"/>`).join("") + shine(x - 4, y - 5, 26, 1.8, 0.5),
  pumpkin: (x, y) => shadow(x + 3, y + 19, 28, 5) + `<ellipse cx="${x}" cy="${y}" rx="28" ry="21" fill="url(#gPumpkin)"/>` +
    `<path d="M${x - 10} ${y - 20}Q${x - 19} ${y} ${x - 10} ${y + 20}M${x + 10} ${y - 20}Q${x + 19} ${y} ${x + 10} ${y + 20}M${x} ${y - 21}V${y + 21}" stroke="#A8520C" stroke-opacity=".5" stroke-width="1.6" fill="none"/>` +
    `<path d="M${x} ${y - 20}q1 -7 5 -10" stroke="#4F6B25" stroke-width="4" fill="none" stroke-linecap="round"/>` + shine(x - 12, y - 8, 5, 6, 0.4),
  sausage: (x, y) => shadow(x + 2, y + 10, 31, 4) + `<rect x="${x - 32}" y="${y - 9}" width="64" height="18" rx="9" fill="url(#gSausage)"/>` + shine(x - 4, y - 4, 22, 1.6, 0.55),
  dough: (x, y) => shadow(x + 2, y + 13, 29, 5) + `<ellipse cx="${x}" cy="${y}" rx="30" ry="16" fill="url(#gDough)"/>` + shine(x - 8, y - 6, 10, 3, 0.5),
  bread: (x, y) => shadow(x + 2, y + 21, 27, 4) + `<path d="M${x - 26} ${y + 20}V${y - 8}Q${x - 30} ${y - 26} ${x} ${y - 24}Q${x + 30} ${y - 26} ${x + 26} ${y - 8}V${y + 20}z" fill="#F6E3B8" stroke="url(#gBread)" stroke-width="5"/>` +
    [[-10, -6], [6, 2], [-4, 10], [12, -10]].map(([dx, dy]) => `<ellipse cx="${x + dx}" cy="${y + dy}" rx="2" ry="1.4" fill="#D9BF8A"/>`).join(""),
};
// colour of the small cut pieces of each food
const PIECE = { potato: "#EAD7A0", onion: "#F3E2BC", garlic: "#F4EFE2", tomato: "#E2412F", carrot: "#F08A24", pepper: "#D93A2B", cabbage: "#C6E39A", eggplant: "#EADCB8", mushroom: "#C9A783", meat: "#D45A5A", herbs: "#4E9A3A", apple: "#F3E3B0", banana: "#F6E7A1", cucumber: "#A9D27A", pumpkin: "#F5A04A", sausage: "#B5523B" };

// ---------- reusable scene parts ----------
const W = 320, H = 200;
// cream stone counter with a soft vignette (same colours as the site and the step videos)
const bg = () => `<rect width="${W}" height="${H}" rx="14" fill="url(#gCounter)"/><rect width="${W}" height="${H}" rx="14" filter="url(#stone)"/><rect width="${W}" height="${H}" rx="14" fill="url(#gVignette)"/>`;
// honey-oak board: top face with grain, a darker front edge for thickness, and a hanging hole
const board = () => shadow(162, 176, 112, 8, 0.3) +
  `<rect x="50" y="134" width="220" height="44" rx="10" fill="url(#gWoodEdge)"/>` +
  `<rect x="50" y="128" width="220" height="44" rx="10" fill="url(#gWood)"/><rect x="50" y="128" width="220" height="44" rx="10" fill="url(#grain)"/>` +
  `<path d="M60 129.5H260" stroke="#F6D2A2" stroke-opacity=".7" stroke-width="1.5"/>` +
  `<circle cx="252" cy="140" r="4.5" fill="#7A4D24"/><circle cx="252" cy="141" r="3" fill="#4A2E15"/>`;
// chef's knife: steel blade with a bevel and edge highlight, black-brown handle with rivets
const knife = (x, y) => `<g ${A("chop", 0.7)}>` +
  `<path d="M${x - 14} ${y}h52v18Q${x + 6} ${y + 20} ${x - 14} ${y + 4}z" fill="url(#gSteel)" stroke="#7D878E" stroke-width="1"/>` +
  `<path d="M${x - 10} ${y + 5}Q${x + 8} ${y + 16} ${x + 38} ${y + 15}" stroke="#FFFFFF" stroke-opacity=".8" stroke-width="1.2" fill="none"/>` +
  `<rect x="${x + 36}" y="${y - 2}" width="6" height="16" rx="2" fill="url(#gSteelH)"/>` +
  `<rect x="${x + 41}" y="${y - 1}" width="40" height="13" rx="5" fill="url(#gHandle)"/>` +
  [52, 62, 72].map((d) => `<circle cx="${x + d}" cy="${y + 5.5}" r="1.6" fill="#D5DCE1"/>`).join("") + `</g>`;
const smallKnife = (x, y) => `<path d="M${x} ${y}h30l-6 7h-24z" fill="url(#gSteel)" stroke="#7D878E" stroke-width="1"/><path d="M${x + 2} ${y + 5.5}h22" stroke="#FFF" stroke-opacity=".7"/>` +
  `<rect x="${x + 29}" y="${y - 2}" width="27" height="10" rx="4" fill="url(#gHandle)"/><circle cx="${x + 38}" cy="${y + 3}" r="1.2" fill="#D5DCE1"/><circle cx="${x + 47}" cy="${y + 3}" r="1.2" fill="#D5DCE1"/>`;
// gas flames: blue cones with a pale core (like a real hob)
const flames = (x, n = 3) => Array.from({ length: n }, (_, i) =>
  `<path d="M${x + i * 26} 182q-6 -6 -3 -14q2 -4 3 -8q2 4 3 8q3 8 -3 14z" fill="url(#gFlame)" opacity=".92" ${A("flame", 0.45 + i * 0.13, { origin: "bottom" })}/>`).join("");
// gas hob: dark glass plate with a cast-iron grate
const stove = () => `<rect x="62" y="180" width="196" height="16" rx="5" fill="url(#gHob)"/><path d="M70 182H250" stroke="#55595F" stroke-width="1"/>` +
  `<rect x="96" y="178" width="128" height="4" rx="2" fill="#151617"/>` + flames(134);
// cast-iron frying pan: handle, dark side wall, rim and seasoned cooking surface
const pan = () => shadow(152, 178, 76, 6, 0.35) +
  `<path d="M220 146L292 140Q298 140 298 146Q298 152 292 152L222 156z" fill="url(#gIronSide)"/><circle cx="288" cy="146" r="2.6" fill="#0E0E0F"/>` +
  `<path d="M80 150Q82 174 150 174Q218 174 220 150z" fill="url(#gIronSide)"/>` +
  `<ellipse cx="150" cy="150" rx="70" ry="13" fill="#2A2A2C"/><ellipse cx="150" cy="151" rx="64" ry="10.5" fill="url(#gIron)"/>` +
  `<path d="M96 145Q150 133 204 145" stroke="#77777B" stroke-opacity=".5" stroke-width="1.2" fill="none"/>`;
// stainless pot: brushed body with reflections, rolled rim, steel handles, liquid surface with sheen
const pot = (water = "#9FD3F0") => shadow(160, 178, 80, 6, 0.35) +
  `<rect x="72" y="105" width="20" height="9" rx="4.5" fill="url(#gSteelH)"/><rect x="228" y="105" width="20" height="9" rx="4.5" fill="url(#gSteelH)"/>` +
  `<path d="M88 104V166Q88 176 98 176H222Q232 176 232 166V104z" fill="url(#gSteelH)"/>` +
  `<path d="M104 108V170" stroke="#FFFFFF" stroke-opacity=".55" stroke-width="4"/><path d="M214 108V170" stroke="#5E6970" stroke-opacity=".35" stroke-width="3"/>` +
  `<ellipse cx="160" cy="104" rx="72" ry="10" fill="#C9D1D7"/>` +
  `<ellipse cx="160" cy="105" rx="67" ry="7.5" fill="${water === "#9FD3F0" ? "url(#gWater)" : water}"/><ellipse cx="160" cy="105" rx="67" ry="7.5" fill="url(#gSheen)"/>`;
// white ceramic bowl with a navy rim (as in the step videos); 'fill' is what is inside
const bowl = (x = 160, y = 120, fill = "#FFFFFF") => shadow(x + 3, y + 58, 52, 6, 0.3) +
  `<path d="M${x - 62} ${y}Q${x - 58} ${y + 58} ${x} ${y + 58}Q${x + 58} ${y + 58} ${x + 62} ${y}z" fill="url(#gCeramic)"/>` +
  `<path d="M${x - 50} ${y + 14}Q${x - 44} ${y + 46} ${x - 14} ${y + 52}" stroke="#FFFFFF" stroke-opacity=".9" stroke-width="3" fill="none" filter="url(#blur1)"/>` +
  `<ellipse cx="${x}" cy="${y}" rx="62" ry="12" fill="#1F2A44"/><ellipse cx="${x}" cy="${y + 0.5}" rx="59" ry="10.5" fill="#EDE8E0"/>` +
  `<ellipse cx="${x}" cy="${y + 1.5}" rx="55" ry="8.5" fill="${fill}"/><ellipse cx="${x}" cy="${y + 1.5}" rx="55" ry="8.5" fill="url(#gSheen)" opacity=".6"/>`;
// soft, blurred steam wisps
const steam = (x, y) => [0, 18, 36].map((d, i) => `<path d="M${x + d} ${y}q-7 -9 0 -18q7 -9 0 -18" stroke="#FFFFFF" stroke-opacity=".85" stroke-width="6" fill="none" stroke-linecap="round" filter="url(#steamBlur)" ${A("rise", 2.2, { delay: i * 0.6 })}/>`).join("");
const bubbles = (x1, x2, y, color = "#FFFFFF") => [0, 1, 2, 3, 4].map((i) => `<circle cx="${x1 + ((x2 - x1) * i) / 4}" cy="${y}" r="${3 + (i % 3)}" fill="${color}" fill-opacity=".25" stroke="${color}" stroke-opacity=".9" stroke-width="1.5" ${A("bubble", 1.2 + (i % 3) * 0.3, { delay: i * 0.25 })}/>`).join("");
const sizzle = () => [100, 130, 170, 200].map((x, i) => `<circle cx="${x}" cy="140" r="1.8" fill="#FFF3C4" ${A("rise", 1, { delay: i * 0.25 })}/>`).join("");
// wooden handle + steel turner
const spatula = () => `<g ${A("slide", 1.6)}><path d="M150 58L150 128" stroke="url(#gHandle)" stroke-width="7" stroke-linecap="round"/><rect x="133" y="126" width="34" height="13" rx="3" fill="url(#gSteel)" stroke="#7D878E" stroke-width=".8"/><path d="M139 130h22M139 134h22" stroke="#8A959D" stroke-width=".8"/></g>`;
const spoonCirc = (x, y, len = 80) => `<g ${A("circ", 1.4)}><path d="M${x + 10} ${y - len}L${x} ${y}" stroke="url(#gWood)" stroke-width="6" stroke-linecap="round"/><ellipse cx="${x}" cy="${y + 2}" rx="9" ry="6" fill="url(#gWood)" stroke="#9C6631" stroke-width=".8"/></g>`;
// cut pieces: base colour + a light top edge so they read as small cubes
const pieces = (color, spots, w = 10, h = 9) => spots.map(([x, y], i) => `<g ${seq(i, spots.length, 2.8, "pop")}><rect x="${x}" y="${y + 1.5}" width="${w}" height="${h}" rx="2" fill="#000" opacity=".18"/><rect x="${x}" y="${y}" width="${w}" height="${h}" rx="2" fill="${color}"/><rect x="${x + 1}" y="${y + 1}" width="${w - 2}" height="${h / 3}" rx="1" fill="#FFF" opacity=".35"/></g>`).join("");
const big = (item, x, y, s) => `<g transform="translate(${x} ${y}) scale(${s}) translate(${-x} ${-y})">${FOOD[item](x, y)}</g>`;
// brushed-steel kettle
const kettleShape = (x, y) => shadow(x, y + 42, 38, 5, 0.3) + `<path d="M${x - 34} ${y + 40}L${x - 26} ${y - 10}Q${x} ${y - 24} ${x + 26} ${y - 10}L${x + 34} ${y + 40}z" fill="url(#gSteelH)" stroke="#6E7980" stroke-width="1"/>` +
  `<path d="M${x - 18} ${y - 4}L${x - 24} ${y + 36}" stroke="#FFFFFF" stroke-opacity=".7" stroke-width="4"/>` +
  `<path d="M${x + 30} ${y + 8}L${x + 58} ${y - 14}" stroke="url(#gSteel)" stroke-width="9" stroke-linecap="round"/>` +
  `<path d="M${x - 20} ${y - 14}Q${x} ${y - 46} ${x + 20} ${y - 14}" stroke="#222" stroke-width="5" fill="none"/>`;
const cup = (x, y, inside) => shadow(x + 2, y + 52, 30, 4, 0.3) + `<path d="M${x - 34} ${y}L${x - 28} ${y + 50}H${x + 28}L${x + 34} ${y}z" fill="url(#gCeramic)" stroke="#1F2A44" stroke-width="2"/>${inside || ""}`;
// a hand seen from above (used for kneading and pressing)
const hand = (x, y) => `<ellipse cx="${x}" cy="${y}" rx="17" ry="14" fill="url(#gSkin)"/>` +
  [-9, -3, 3, 9].map((d) => `<ellipse cx="${x + d}" cy="${y - 14}" rx="3.4" ry="6" fill="url(#gSkin)"/>`).join("") +
  `<rect x="${x - 15}" y="${y + 6}" width="30" height="14" rx="6" fill="#EFE6D6"/>`;

// ---------- the scenes (one function per kind of action) ----------
const cutSpots = [[206, 140], [220, 138], [234, 141], [248, 139], [212, 153], [226, 152], [240, 154], [254, 152]];
const S = {
  cut: (item) => board() + big(item, 100, 146, 1.3) + pieces(PIECE[item], cutSpots, 12, 10) + knife(124, 126),
  peel: (item) => board() + big(item, 160, 140, 1.3) +
    `<g ${A("slide", 1.4)}>${smallKnife(140, 112)}</g>` +
    [0, 1, 2].map((i) => `<path d="M${150 + i * 12} 120q6 8 0 16" stroke="${PIECE[item] === "#EAD7A0" ? "#8A6630" : "#E58A2E"}" stroke-width="4" stroke-linecap="round" fill="none" ${A("fall", 1.4, { delay: i * 0.45 })}/>`).join(""),
  grate: (item) => board() + shadow(206, 168, 30, 4, 0.3) + `<path d="M176 62h40l12 102h-64z" fill="url(#gSteelH)" stroke="#6E7980" stroke-width="1.5"/><rect x="186" y="54" width="20" height="10" rx="4" fill="url(#gHandle)"/>` +
    [0, 1, 2, 3].map((r) => [0, 1, 2].map((c) => `<path d="M${183 + c * 10 + r} ${82 + r * 18}q3 -4 6 0" stroke="#4E5960" stroke-width="2" fill="none"/>`).join("")).join("") +
    `<g ${A("rub", 0.8)}>${FOOD[item](150, 110)}</g>` +
    [0, 1, 2, 3].map((i) => `<rect x="${236 + i * 6}" y="150" width="3" height="10" rx="1" fill="${PIECE[item]}" ${A("fall", 1, { delay: i * 0.25 })}/>`).join(""),
  mash: (item) => bowl(160, 112) + `<g ${A("squash", 1, { origin: "bottom" })}><ellipse cx="160" cy="146" rx="44" ry="14" fill="${PIECE[item]}"/><ellipse cx="152" cy="142" rx="20" ry="5" fill="#FFF" opacity=".3" filter="url(#blur1)"/></g>` +
    `<g ${A("press", 1)}><path d="M196 30L168 112" stroke="url(#gSteelH)" stroke-width="6" stroke-linecap="round"/><path d="M158 112l-6 18M166 114l-4 18M174 116l-2 18" stroke="#8A959D" stroke-width="4" stroke-linecap="round"/></g>`,
  rinse: () => `<path d="M70 20h70v16h-20v12h-30v-12h-20z" fill="url(#gSteelH)"/>` +
    `<path d="M105 50V128" stroke="#8CC9EA" stroke-opacity=".85" stroke-width="7" stroke-dasharray="10 10" ${A("dash", 0.4, { ease: "linear" })}/>` + bowl(110, 120, "#CDE8F5") +
    [0, 1, 2, 3, 4, 5].map((i) => `<ellipse cx="${84 + i * 10}" cy="${126 + (i % 2) * 4}" rx="4" ry="2.5" fill="#FFFDF5" stroke="#D9D0B4" stroke-width=".8" ${A("jig", 0.5 + i * 0.07)}/>`).join("") +
    `<path d="M200 70l10 14a12 12 0 1 1 -20 0z" fill="#8CC9EA" opacity=".85" ${A("fall", 1.5)}/><path d="M240 90l8 11a10 10 0 1 1 -16 0z" fill="#8CC9EA" opacity=".85" ${A("fall", 1.5, { delay: 0.7 })}/>`,
  crackEgg: () => bowl(160, 128, "#FFF3C4") +
    `<g ${A("crackL", 2.6, { frames: "0%,30%{transform:none}50%,90%{transform:translate(-26px,-6px) rotate(-35deg)}100%{transform:none}" })}><path d="M160 40Q136 42 136 70Q136 86 160 88L154 74L162 64L156 54z" fill="url(#gCeramic)" stroke="#C9BFAE" stroke-width="1"/></g>` +
    `<g ${A("crackR", 2.6, { frames: "0%,30%{transform:none}50%,90%{transform:translate(26px,-6px) rotate(35deg)}100%{transform:none}" })}><path d="M160 40Q184 42 184 70Q184 86 160 88L154 74L162 64L156 54z" fill="url(#gCeramic)" stroke="#C9BFAE" stroke-width="1"/></g>` +
    `<g ${A("yolk", 2.6, { frames: "0%,40%{opacity:0;transform:translateY(0)}45%{opacity:1}70%,92%{opacity:1;transform:translateY(58px)}100%{opacity:0}" })}><ellipse cx="160" cy="74" rx="16" ry="10" fill="#FFFFFF" opacity=".85"/><circle cx="160" cy="74" r="8" fill="url(#gYolk)"/>${shine(157, 71, 2.5, 1.5, 0.8)}</g>`,
  whisk: (color) => bowl(160, 110, color) + bubbles(130, 190, 112, "#FFFFFF") +
    `<g ${A("circ", 0.6)}><path d="M196 24L168 104" stroke="url(#gHandle)" stroke-width="7" stroke-linecap="round"/><path d="M168 104q-18 10 -4 26q14 -4 4 -26M168 104q-6 16 2 26M168 104q8 12 0 26" stroke="#AEB8BF" stroke-width="2" fill="none"/></g>`,
  mix: (colors) => bowl(160, 110) + colors.map((c, i) => `<rect x="${118 + (i % 5) * 16}" y="${104 + Math.floor(i / 5) * 7}" width="11" height="8" rx="2" fill="${c}" ${A("hop", 0.9, { delay: (i % 4) * 0.2 })}/>`).join("") + spoonCirc(160, 112, 90),
  pan: (contents, opts = {}) => stove() + pan() + contents + sizzle() + (opts.spatula ? spatula() : "") + (opts.extra || ""),
  pot: (contents, opts = {}) => stove() + pot(opts.water) + contents + (opts.lid ? `<g ${A("lid", 1.2)}><ellipse cx="160" cy="99" rx="75" ry="11" fill="url(#gSteelH)" stroke="#6E7980" stroke-width="1"/><ellipse cx="148" cy="96" rx="40" ry="4" fill="#FFF" opacity=".45" filter="url(#blur1)"/><rect x="148" y="82" width="24" height="10" rx="4" fill="#222"/></g>` + steam(136, 80)
    : bubbles(110, 210, 104) + steam(130, 86)) + (opts.extra || ""),
  oven: (inside) => shadow(160, 182, 92, 6, 0.35) + `<rect x="70" y="30" width="180" height="150" rx="12" fill="url(#gSteelH)" stroke="#6E7980" stroke-width="1"/><rect x="88" y="62" width="144" height="96" rx="8" fill="#1E1E1F"/><rect x="88" y="62" width="144" height="96" rx="8" fill="#F7931E" ${A("glow", 1.6)}/>` +
    `<path d="M96 70H224" stroke="#FF6A2B" stroke-width="2" opacity=".8"/>` +
    [0, 1, 2, 3].map((i) => `<circle cx="${100 + i * 22}" cy="46" r="5.5" fill="url(#gSteel)" stroke="#6E7980" stroke-width=".8"/>`).join("") + `<rect x="96" y="132" width="128" height="6" rx="3" fill="url(#gSteelH)"/>` + inside +
    `<rect x="88" y="62" width="144" height="96" rx="8" fill="url(#gSheen)" opacity=".35"/>`,
};
// pan contents
const panBits = {
  oil: `<ellipse cx="150" cy="151" rx="48" ry="8" fill="url(#gOil)" ${A("glow", 1.2)}/>` +
    `<g ${A("tilt", 2.6, { origin: "100% 100%" })}><rect x="180" y="34" width="22" height="46" rx="6" fill="url(#gOil)" stroke="#B98A17" stroke-width="1"/><rect x="183" y="40" width="4" height="34" rx="2" fill="#FFF" opacity=".5"/><rect x="186" y="22" width="10" height="14" rx="2" fill="#2F6B22"/></g>` +
    `<path d="M178 70Q160 110 150 146" stroke="#EBC34A" stroke-width="4" fill="none" ${A("stream", 2.6)}/>`,
  onion: [110, 128, 146, 164, 182].map((x, i) => `<ellipse cx="${x}" cy="${146 + (i % 2) * 4}" rx="9" ry="4" fill="none" stroke="#F1DFAE" stroke-width="4" ${A("jig", 0.6)} />`).join("") +
    [110, 146, 182].map((x) => `<ellipse cx="${x + 9}" cy="152" rx="7" ry="3" fill="#F1DFAE" ${A("brown", 4, { ease: "linear" })}/>`).join(""),
  potato: [0, 1, 2, 3, 4, 5].map((i) => `<rect x="${104 + i * 15}" y="${142 + (i % 2) * 5}" width="24" height="6" rx="2" fill="#F1DFAE" ${A("brown", 4, { ease: "linear", delay: i * 0.2 })}/>`).join(""),
  egg: `<path d="M118 150Q120 132 146 136Q176 128 184 148Q172 162 146 160Q120 164 118 150z" fill="#FFFFFF"/><path d="M122 150Q126 140 146 141" stroke="#E7D9B8" stroke-width="2" fill="none"/><g ${A("bob", 2)}><circle cx="150" cy="147" r="10" fill="url(#gYolk)"/>${shine(147, 144, 3, 2, 0.8)}</g>`,
  meat: [0, 1, 2, 3].map((i) => `<rect x="${106 + i * 24}" y="138" width="18" height="12" rx="4" fill="url(#gMeat)" ${A("turn", 1.6, { delay: i * 0.4 })}/>`).join(""),
  patty: `<g ${A("turn", 2.2)}><ellipse cx="150" cy="145" rx="30" ry="9" fill="#7A3E22"/><ellipse cx="146" cy="143" rx="20" ry="4" fill="#A55A33" opacity=".7"/></g>`,
  bread: [0, 1].map((i) => `<rect x="${108 + i * 50}" y="134" width="38" height="14" rx="4" fill="url(#gBread)" stroke="#9C6127" stroke-width="1" ${A("turn", 2, { delay: i * 0.8 })}/>`).join(""),
  veg: ["#F08A24", "#4F9A3E", "#D93A2B", "#F1DFAE", "#F08A24", "#4F9A3E", "#D93A2B"].map((c, i) => `<rect x="${104 + i * 13}" y="${140 + (i % 2) * 5}" width="9" height="8" rx="2" fill="${c}" ${A("jig", 0.5 + (i % 3) * 0.1)}/>`).join(""),
  omelette: `<ellipse cx="150" cy="148" rx="52" ry="9" fill="#F5CF4A"/><ellipse cx="140" cy="146" rx="30" ry="4" fill="#FFE68A" opacity=".7"/>` + [0, 1, 2].map((i) => `<ellipse cx="${126 + i * 24}" cy="147" rx="6" ry="2" fill="#D9A21A" ${A("jig", 0.7)}/>`).join(""),
  stirfry: ["#F08A24", "#4F9A3E", "#D93A2B", "#E8C07A", "#C0574B", "#4F9A3E"].map((c, i) => `<rect x="${106 + i * 15}" y="140" width="10" height="9" rx="2" fill="${c}" ${A("hop", 0.7, { delay: (i % 3) * 0.15 })}/>`).join(""),
  dough: [0, 1, 2].map((i) => `<path d="M${108 + i * 30} 146q12 -10 24 0q-12 6 -24 0z" fill="#F1DFAE" ${A("puff", 3, { ease: "linear", delay: i * 0.3 })}/>`).join(""),
};
const shaker = () => `<g transform="translate(190 30)"><g ${A("shake", 0.5)}><rect x="-12" y="-20" width="24" height="36" rx="6" fill="url(#gCeramic)" stroke="#1F2A44" stroke-width="1.5"/><rect x="-12" y="-26" width="24" height="10" rx="3" fill="url(#gSteelH)"/></g></g>` +
  [0, 1, 2, 3, 4].map((i) => `<circle cx="${172 + i * 6}" cy="${80 + (i % 2) * 6}" r="1.6" fill="#3A3A3A" ${A("fall", 0.9, { delay: i * 0.18 })}/>`).join("");
const cascade = (spots, colors, w = 10, h = 7) => spots.map(([x, y], i) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="2" fill="${colors[i % colors.length]}" ${A("fall", 1.2, { delay: i * 0.2 })}/>`).join("");

// ---------- every technique id from data/techniques.txt -> its picture ----------
const PICTURES = {
  // knife work (one scene reused for every food)
  peel: S.peel("potato"),
  "cut-potato": S.cut("potato"), "chop-onion": S.cut("onion"), "chop-garlic": S.cut("garlic"), "slice-tomato": S.cut("tomato"),
  "cut-carrot": S.cut("carrot"), "slice-pepper": S.cut("pepper"), "cut-cabbage": S.cut("cabbage"), "cut-eggplant": S.cut("eggplant"),
  "cut-mushrooms": S.cut("mushroom"), "cut-meat": S.cut("meat"), "chop-herbs": S.cut("herbs"), "cut-fruit": S.cut("apple"),
  "slice-banana": S.cut("banana"), "chop-vegetables": S.cut("cucumber"), "cut-pumpkin": S.cut("pumpkin"), "cut-sausage": S.cut("sausage"),
  grate: S.grate("carrot"),
  "mash-banana": S.mash("banana"), "mash-potato": S.mash("potato"),
  rinse: S.rinse(),
  soak: bowl(160, 100, "#CFE9F7") + [0, 1, 2, 3, 4, 5, 6].map((i) => `<ellipse cx="${122 + i * 12}" cy="${104 + (i % 3) * 3}" rx="5" ry="3.5" fill="url(#gLeaf)" ${A("bob", 2 + (i % 3) * 0.4, { delay: i * 0.2 })}/>`).join("") + bubbles(130, 190, 104) +
    shadow(264, 70, 22, 4, 0.25) + `<circle cx="262" cy="46" r="22" fill="url(#gCeramic)" stroke="#1F2A44" stroke-width="2"/><path d="M262 46V30" stroke="#222" stroke-width="2.5" stroke-linecap="round"/><path d="M262 46h12" stroke="#D9472B" stroke-width="2" stroke-linecap="round" ${A("spin", 3, { ease: "linear", origin: "0% 50%" })}/>`,
  // eggs and batter
  "crack-egg": S.crackEgg(),
  "beat-eggs": S.whisk("#F5CF4A"), "mix-batter": S.whisk("#F1E2BE"),
  omelette: S.pan(panBits.omelette, { spatula: true }),
  "fry-egg": S.pan(panBits.egg),
  "pancake-pour": stove() + pan() + `<ellipse cx="150" cy="148" rx="40" ry="8" fill="url(#gDough)" ${A("grow", 2.6)}/>` +
    `<g ${A("tiltR", 2.6, { origin: "0% 100%" })}><path d="M120 50h40Q160 80 140 80Q120 80 120 50z" fill="url(#gSteelH)"/><path d="M120 52L80 26" stroke="#6E7980" stroke-width="5" stroke-linecap="round"/></g><path d="M150 82V140" stroke="#F1DFAE" stroke-width="6" ${A("stream", 2.6)}/>`,
  "pancake-flip": stove() + pan() + `<ellipse cx="150" cy="146" rx="40" ry="8" fill="url(#gPancake)" ${A("toss", 1.8)}/>`,
  // microwave and kettle
  microwave: shadow(160, 172, 112, 6, 0.35) + `<rect x="50" y="40" width="220" height="130" rx="12" fill="url(#gSteelH)" stroke="#6E7980" stroke-width="1"/><rect x="66" y="56" width="140" height="98" rx="6" fill="#222"/><rect x="66" y="56" width="140" height="98" rx="6" fill="#FFE08A" ${A("glow", 1.4)}/>` +
    `<ellipse cx="136" cy="138" rx="46" ry="7" fill="#F4F4F2" opacity=".9" ${A("turntable", 2)}/><path d="M118 132h36v-14q-18 -8 -36 0z" fill="url(#gTomato)" ${A("turntable", 2)}/><rect x="66" y="56" width="140" height="98" rx="6" fill="url(#gSheen)" opacity=".45"/>` +
    `<rect x="218" y="62" width="40" height="16" rx="3" fill="#10181D"/><text x="238" y="74" font-family="monospace" font-size="11" fill="#7CFC8A" text-anchor="middle">ON</text>` +
    [0, 1, 2].map((i) => `<circle cx="238" cy="${96 + i * 18}" r="6" fill="url(#gSteel)" stroke="#6E7980" stroke-width=".8"/>`).join(""),
  kettle: `<rect x="110" y="168" width="100" height="12" rx="5" fill="url(#gHob)"/><circle cx="196" cy="174" r="3" fill="#FF4D4D" ${A("glow", 1)}/>` + kettleShape(160, 120) + steam(214, 92),
  noodles: `<g transform="translate(150 40)"><g ${A("tilt", 2.8, { origin: "0% 100%" })}>${kettleShape(0, 40)}</g></g>` +
    `<path d="M214 94Q226 120 226 140" stroke="#A9D6EC" stroke-width="5" fill="none" ${A("stream", 2.8)}/>` +
    cup(226, 136, `<rect x="198" y="140" width="56" height="44" fill="#CDE8F5" opacity=".9" ${A("fillup", 2.8, { origin: "bottom" })}/><path d="M200 160q6 -8 12 0t12 0t12 0t12 0" stroke="#F1DFAE" stroke-width="4" fill="none"/>`),
  // frying
  "add-oil": S.pan(panBits.oil),
  "fry-onion": S.pan(panBits.onion, { spatula: true }),
  "fry-potatoes": S.pan(panBits.potato, { spatula: true }),
  "fry-meat": S.pan(panBits.meat),
  "fry-patty": S.pan(panBits.patty),
  meatballs: S.pan(`<ellipse cx="150" cy="150" rx="56" ry="9" fill="#B5321F"/><ellipse cx="140" cy="148" rx="30" ry="3" fill="#E0644A" opacity=".6"/>` + [0, 1, 2, 3].map((i) => `<g ${A("bob", 1.4, { delay: i * 0.3 })}><circle cx="${116 + i * 22}" cy="146" r="9" fill="#6E3F25"/>${shine(113 + i * 22, 143, 3, 2, 0.4)}</g>`).join("")),
  "stir-fry": stove() + pan() + panBits.stirfry + flames(108, 5) + sizzle(),
  "fry-bread": S.pan(panBits.bread),
  "fry-vegetables": S.pan(panBits.veg, { spatula: true }),
  "deep-fry": stove() + pot("#EBC34A") + [0, 1, 2].map((i) => `<path d="M${104 + i * 40} 106q17 -16 34 0q-17 9 -34 0z" fill="url(#gBread)" ${A("bob", 1 + i * 0.2)}/>`).join("") + bubbles(108, 212, 106, "#FFF3C4"),
  season: S.pan(panBits.veg) + shaker(),
  // pots
  "boil-pasta": S.pot([0, 1, 2, 3, 4].map((i) => `<path d="M${120 + i * 18} 106L${136 + i * 18} 78" stroke="#F1DFAE" stroke-width="4" stroke-linecap="round" ${A("jig", 0.6)}/>`).join("")),
  "noodles-stove": S.pot([0, 1, 2].map((i) => `<path d="M110 ${104 + i * 3}q10 -6 20 0t20 0t20 0t20 0t20 0" stroke="#F1DFAE" stroke-width="3" fill="none" ${A("jig", 0.7 + i * 0.1)}/>`).join("")),
  dumplings: S.pot([0, 1, 2, 3].map((i) => `<path d="M${112 + i * 26} 106a11 11 0 0 1 22 0z" fill="url(#gDough)" stroke="#CDAE6E" stroke-width="1" ${A("bob", 1.2, { delay: i * 0.3 })}/>`).join("")),
  "boil-pot": S.pot([0, 1, 2, 3, 4, 5].map((i) => `<circle cx="${110 + i * 20}" cy="106" r="4" fill="none" stroke="#FFFFFF" stroke-width="2" ${A("bubble", 0.8, { delay: i * 0.15 })}/>`).join("")),
  simmer: S.pot("", { lid: true }),
  "stir-soup": S.pot("", { water: "#E39A52", extra: spoonCirc(160, 106, 80) }),
  "blend-soup": stove().replace(/<path[^>]*flame[^>]*\/>/g, "") + pot("#F0A04A") +
    `<g ${A("updown", 0.6)}><rect x="152" y="20" width="16" height="70" rx="6" fill="url(#gSteelH)" stroke="#6E7980" stroke-width="1"/><path d="M146 90h28l-4 16h-20z" fill="url(#gSteel)"/></g>` + bubbles(120, 200, 104, "#FFE0B5"),
  "serve-soup": bowl(200, 130, "#E39A52") + `<g ${A("tilt", 2.6, { origin: "100% 0%" })}><path d="M110 40L150 92" stroke="url(#gSteelH)" stroke-width="5" stroke-linecap="round"/><path d="M140 86h36q0 22 -18 22q-18 0 -18 -22z" fill="url(#gSteelH)"/></g>` +
    `<path d="M176 100Q190 112 194 126" stroke="#E39A52" stroke-width="6" fill="none" ${A("stream", 2.6)}/>`,
  // cold dishes
  marinate: S.mix(["#C0574B", "#F3E2BC", "#C0574B", "#C0574B", "#F3E2BC", "#C0574B", "#F3E2BC", "#C0574B", "#C0574B", "#F3E2BC"]),
  "mix-salad": S.mix(["#E2412F", "#4F9A3E", "#A9D27A", "#F3E2BC", "#E2412F", "#4F9A3E", "#A9D27A", "#E2412F", "#4F9A3E", "#F3E2BC"]),
  "yogurt-bowl": bowl(160, 120, "#FBF8F1") + cascade([[130, 40], [150, 46], [170, 40], [190, 46], [140, 52], [180, 52]], ["#F6E7A1", "#8B5A2B", "#D63B33"], 9, 8),
  blend: shadow(160, 182, 52, 5, 0.35) + `<path d="M120 30h80l-10 110h-60z" fill="url(#gGlass)" stroke="#9FB6C3" stroke-width="1.5" opacity=".95"/><rect x="112" y="140" width="96" height="40" rx="8" fill="url(#gHob)"/><circle cx="160" cy="160" r="6" fill="#7CFC8A"/>` +
    `<path d="M130 70h60l-6 68h-48z" fill="#F6E7A1"/><g ${A("spin", 0.6, { ease: "linear", origin: "50% 50%" })}>${[0, 1, 2, 3].map((i) => `<circle cx="${160 + 18 * Math.cos(i * 1.57)}" cy="${104 + 18 * Math.sin(i * 1.57)}" r="5" fill="${i % 2 ? "#FFFFFF" : "#F4D03F"}"/>`).join("")}</g>` +
    `<path d="M128 36L122 132" stroke="#FFF" stroke-opacity=".7" stroke-width="4"/>`,
  "spread-butter": board() + `<rect x="100" y="104" width="120" height="44" rx="8" fill="#F6E3B8" stroke="url(#gBread)" stroke-width="4"/><rect x="106" y="110" width="108" height="32" rx="6" fill="#F7E27A" ${A("fillup", 2, { frames: "0%{transform:scaleX(0)}80%,100%{transform:scaleX(1)}", origin: "left" })}/>` + `<g ${A("slide", 2)}>${smallKnife(150, 100)}</g>`,
  spread: board() + `<rect x="100" y="104" width="120" height="44" rx="8" fill="#F6E3B8" stroke="url(#gBread)" stroke-width="4"/><rect x="106" y="110" width="108" height="32" rx="6" fill="#A8622F" ${A("fillup", 2, { frames: "0%{transform:scaleX(0)}80%,100%{transform:scaleX(1)}", origin: "left" })}/>` + `<g ${A("slide", 2)}>${smallKnife(150, 100)}</g>`,
  "cut-sandwich": board() + [["url(#gBread)", 10], ["url(#gLeaf)", 6], ["url(#gTomato)", 6], ["#F5CF4A", 5], ["url(#gBread)", 12]].map(([c, h], i) => `<rect x="110" y="${150 - i * 9 - h}" width="100" height="${h}" rx="5" fill="${c}" ${seq(i, 5, 3.2)}/>`).join(""),
  garnish: shadow(162, 170, 96, 8, 0.3) + `<ellipse cx="160" cy="150" rx="96" ry="22" fill="url(#gCeramic)" stroke="#1F2A44" stroke-width="2"/><ellipse cx="160" cy="146" rx="62" ry="12" fill="#E39A52"/><ellipse cx="148" cy="143" rx="30" ry="4" fill="#FFF" opacity=".3" filter="url(#blur1)"/>` +
    cascade([[120, 70], [140, 62], [160, 72], [180, 64], [200, 70], [150, 80], [172, 84]], ["#4E9A3A", "#2F6B22"], 6, 4),
  // dough work (Uzbek pastries and dumplings)
  knead: board() + `<g ${A("squash", 1.2, { origin: "bottom" })}><ellipse cx="160" cy="132" rx="40" ry="20" fill="url(#gDough)"/></g>` +
    `<g ${A("press", 1.2)}>${hand(144, 102)}${hand(178, 102)}</g>`,
  "roll-dough": board() + `<g ${A("widen", 1.6)}><ellipse cx="160" cy="146" rx="70" ry="12" fill="url(#gDough)"/></g>` +
    `<g ${A("slide", 1.6)}>${shadow(160, 140, 60, 4, 0.25)}<rect x="110" y="118" width="100" height="18" rx="9" fill="url(#gWood)"/><rect x="114" y="121" width="92" height="4" rx="2" fill="#FFF" opacity=".35"/><rect x="88" y="123" width="24" height="8" rx="4" fill="url(#gHandle)"/><rect x="208" y="123" width="24" height="8" rx="4" fill="url(#gHandle)"/></g>`,
  "fill-fold": board() + `<ellipse cx="160" cy="146" rx="62" ry="16" fill="url(#gDough)"/>` +
    `<circle cx="160" cy="144" r="14" fill="url(#gMeat)" ${A("drop", 3, { frames: "0%,5%{opacity:0;transform:translateY(-60px)}25%,92%{opacity:1;transform:none}100%{opacity:0}" })}/>` +
    `<path d="M98 146Q160 96 222 146z" fill="url(#gDough)" stroke="#CDAE6E" stroke-width="1" ${A("fold", 3, { frames: "0%,40%{transform:scaleY(-1);opacity:0}45%{opacity:1}65%,92%{transform:scaleY(1);opacity:1}100%{opacity:0}", origin: "bottom" })}/>` +
    `<path d="M112 140l6 -6M132 128l4 -7M156 122v-7M180 125l4 -7M202 134l6 -6" stroke="#B9965A" stroke-width="3" stroke-linecap="round" ${A("stream", 3, { frames: "0%,65%{opacity:0}72%,92%{opacity:1}100%{opacity:0}" })}/>`,
  bake: S.oven([0, 1, 2].map((i) => `<path d="M${108 + i * 38} 130q15 -26 30 0z" fill="#F1DFAE" ${A("puff", 3, { ease: "linear" })}/>`).join("")),
  grill: S.oven(`<path d="M96 116H224" stroke="url(#gSteelH)" stroke-width="3"/>` + [0, 1, 2, 3, 4].map((i) => `<rect x="${106 + i * 22}" y="108" width="16" height="16" rx="4" fill="${i % 2 ? "url(#gOnion)" : "url(#gMeat)"}" ${A("turn", 2, { delay: i * 0.2 })}/>`).join("")),
  steam: stove() + [0, 1, 2].map((i) => `<rect x="96" y="${150 - i * 34}" width="128" height="30" rx="6" fill="url(#gSteelH)" stroke="#6E7980" stroke-width="1"/>` + [0, 1, 2].map((j) => `<path d="M${116 + j * 34} ${170 - i * 34}a12 12 0 0 1 24 0z" fill="url(#gDough)" stroke="#CDAE6E" stroke-width=".8"/>`).join("")).join("") +
    `<ellipse cx="160" cy="82" rx="68" ry="8" fill="url(#gSteelH)" stroke="#6E7980" stroke-width="1"/>` + steam(130, 72),
  "layer-pot": stove() + pot("#00000000") + [["url(#gMeat)", 14], ["#F3E2BC", 10], ["url(#gCarrot)", 10], ["url(#gPotato)", 12], ["url(#gCabbage)", 12]].map(([c, h], i) => `<rect x="96" y="${168 - i * 13 - h}" width="128" height="${h}" rx="4" fill="${c}" ${seq(i, 5, 3.4)}/>`).join(""),
  skewer: board() + `<path d="M70 120H262" stroke="url(#gSteelH)" stroke-width="4" stroke-linecap="round"/><circle cx="262" cy="120" r="5" fill="url(#gHandle)"/>` +
    [0, 1, 2, 3, 4].map((i) => `<rect x="${92 + i * 26}" y="110" width="20" height="20" rx="5" fill="${i % 2 ? "url(#gOnion)" : "url(#gMeat)"}" ${seq(i, 5, 3, "pop")}/>`).join(""),
  "pour-tea": `<g transform="translate(110 70)"><g ${A("tilt", 3, { frames: "0%,15%,85%,100%{transform:rotate(0)}35%,65%{transform:rotate(-40deg)}", origin: "100% 100%" })}><ellipse cx="0" cy="20" rx="40" ry="30" fill="url(#gCeramic)" stroke="#2E6DA4" stroke-width="2"/><path d="M-22 18q11 -12 22 0t22 0M-18 30q9 -8 18 0t18 0" stroke="#2E6DA4" stroke-width="2" fill="none"/><path d="M38 14L64 -6" stroke="#2E6DA4" stroke-width="7" stroke-linecap="round"/><rect x="-10" y="-14" width="20" height="8" rx="3" fill="#2E6DA4"/></g></g>` +
    `<path d="M176 62Q196 96 200 128" stroke="#B88A1C" stroke-width="5" fill="none" ${A("stream", 3, { frames: "0%,30%{opacity:0}38%,62%{opacity:1}70%,100%{opacity:0}" })}/>` +
    shadow(202, 170, 34, 4, 0.3) + `<path d="M168 126h64q-4 40 -32 40q-28 0 -32 -40z" fill="url(#gCeramic)" stroke="#2E6DA4" stroke-width="2"/><path d="M172 132h56q-4 28 -28 30q-24 -2 -28 -30z" fill="#B88A1C" ${A("fillup", 3, { origin: "bottom" })}/>`,
  "stuff-peppers": board() + `<path d="M126 100Q160 88 194 100Q204 150 172 162Q160 154 148 162Q116 150 126 100z" fill="url(#gPepper)"/><ellipse cx="160" cy="100" rx="34" ry="8" fill="#8E1E13"/>` +
    `<ellipse cx="160" cy="102" rx="26" ry="6" fill="#C9A783" ${A("grow", 2.4)}/>` + shine(140, 120, 4, 14, 0.5) +
    `<g ${A("press", 1.2)}><path d="M210 20L168 80" stroke="url(#gWood)" stroke-width="6" stroke-linecap="round"/><ellipse cx="164" cy="84" rx="12" ry="7" fill="#C9A783" stroke="#9C6631" stroke-width="1"/></g>`,
};

// ---------- write the files ----------
fs.mkdirSync(OUT, { recursive: true });
for (const [id, body] of Object.entries(PICTURES)) {
  // 'keys' holds every keyframe made while building; each file only gets the ones it uses.
  const used = [...new Set([...body.matchAll(/animation:([\w-]+) /g)].map((m) => m[1]))];
  const css = used.map((k) => `@keyframes ${k}{${keys[k]}}`).join("");
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${W} ${H}" role="img"><defs>${DEFS}</defs><style>${css}</style>${bg()}${body}</svg>\n`;
  fs.writeFileSync(path.join(OUT, id + ".svg"), svg);
}
console.log(`Wrote ${Object.keys(PICTURES).length} animations to ${OUT}`);
