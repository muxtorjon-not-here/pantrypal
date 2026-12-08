/* PantryPal browser interface.
 * This file only draws the pages. Every decision (matching recipes, fixing typos, filters,
 * prices, saving files) is made by the C++ server through the /api/... endpoints.
 */
"use strict";

// ======================================================================
// Small helpers
// ======================================================================
const $ = (sel, root = document) => root.querySelector(sel);
const $$ = (sel, root = document) => Array.from(root.querySelectorAll(sel));
const main = $("#main");

function esc(value) {
  return String(value ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
}
const money = (n) => `${Number(n || 0).toLocaleString("en-US")} ${t("so'm")}`;
const cap = (s) => String(s || "").charAt(0).toUpperCase() + String(s || "").slice(1);
const plural = (n, word) => `${n} ${word}${n === 1 ? "" : "s"}`;

const DEFAULT_CATEGORY_ICONS = {
  vegetable: "🥦", fruit: "🍎", herb: "🌿", grain: "🌾", legume: "🫘", dairy: "🥛", egg: "🥚",
  meat: "🥩", fish: "🐟", sauce: "🥫", spice: "🌶️", baking: "🧁", sweet: "🍯", nut: "🥜", staple: "🧂", other: "🛍️",
};
const CATEGORY_ICONS = { ...DEFAULT_CATEGORY_ICONS }; // plus the group emojis chosen by staff (loadBootstrap)
// The emoji of an ingredient: its own one (chosen on the admin page) or its group's.
function ingIcon(name, category) {
  const item = (state.catalog || []).find((i) => i.name === name);
  return (item && item.icon) || CATEGORY_ICONS[category || (item && item.category)] || "🛍️";
}
const DIET_LABEL = { vegan: "🌱 Vegan", vegetarian: "🥚 Vegetarian", meat: "🍖 Meat" };
const EQUIPMENT = [
  { id: "stove", label: "Stove", icon: "🔥" },
  { id: "oven", label: "Oven", icon: "♨️" },
  { id: "microwave", label: "Microwave", icon: "📡" },
  { id: "kettle", label: "Kettle", icon: "☕" },
];

// ======================================================================
// Talking to the C++ server
// ======================================================================
// Every page draw gets a number. If the visitor already moved to another page while an answer was on its way,
// that old answer is dropped (StaleError) instead of painting the old page over the new one.
let renderNumber = 0;
class StaleError extends Error {}

const api = {
  async get(path, params) {
    const url = params ? `${path}?${new URLSearchParams(params)}` : path;
    const startedAt = renderNumber;
    const res = await fetch(url, { headers: { "X-Lang": LANG } });
    if (startedAt !== renderNumber) throw new StaleError("page changed");
    return api.handle(res);
  },
  async post(path, data = {}) {
    const res = await fetch(path, {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded", "X-Lang": LANG },
      body: new URLSearchParams(data),
    });
    return api.handle(res);
  },
  async handle(res) {
    let data = null;
    try { data = await res.json(); } catch { /* not JSON */ }
    if (res.status === 401 && data && data.needLogin) {
      if (state.me) toast(t("Please log in again."));
      applyMe(null);
      if (currentRoute.name !== "login") { state.afterLogin = location.hash; location.hash = "#/login"; }
    }
    if (res.status === 403 && data && data.mustChangePassword && currentRoute.name !== "password") location.hash = "#/password";
    if (!res.ok) {
      const err = new Error((data && (data.error || (data.errors || []).join(" "))) || `Request failed (${res.status})`);
      err.data = data;
      throw err;
    }
    return data;
  },
};

// Shared state loaded once at start-up.
const state = { catalog: [], categories: [], settings: {}, today: "", recipeCount: 0,
  me: null, site: { announcement: "", signupsOpen: true }, afterLogin: null, booted: false };

// ======================================================================
// Toasts, modal, theme
// ======================================================================
function toast(message, type = "") {
  if (!message) return;
  const el = document.createElement("div");
  el.className = `toast ${type}`;
  el.textContent = t(message);
  $("#toasts").appendChild(el);
  setTimeout(() => el.remove(), 3800);
}
function showError(err) {
  if (err instanceof StaleError) return; // the page it belonged to is gone
  toast(err.message || String(err), "error");
}

function openModal(html, onMount) {
  const root = $("#modal-root");
  root.innerHTML = `<div class="modal-backdrop"><div class="modal" role="dialog" aria-modal="true">${html}</div></div>`;
  const backdrop = $(".modal-backdrop", root);
  backdrop.addEventListener("click", (e) => { if (e.target === backdrop) closeModal(); });
  const first = $("button, input", root);
  if (first) first.focus();
  if (onMount) onMount($(".modal", root));
}
function closeModal() { $("#modal-root").innerHTML = ""; }
document.addEventListener("keydown", (e) => { if (e.key === "Escape" && $("#modal-root").innerHTML) closeModal(); });

function applyTheme(theme) {
  if (theme) document.documentElement.setAttribute("data-theme", theme);
  else document.documentElement.removeAttribute("data-theme");
}
try { applyTheme(localStorage.getItem("pp-theme")); } catch { /* storage blocked */ }
$("#theme-toggle").addEventListener("click", () => {
  const current = document.documentElement.getAttribute("data-theme") ||
    (matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light");
  const next = current === "dark" ? "light" : "dark";
  applyTheme(next);
  try { localStorage.setItem("pp-theme", next); } catch { /* ignore */ }
});

// ======================================================================
// Kitchen timers (kept while you move between pages)
// ======================================================================
const timers = [];
let timerTick = null;

function beep() {
  try {
    const ctx = new (window.AudioContext || window.webkitAudioContext)();
    [0, 0.35, 0.7].forEach((offset) => {
      const osc = ctx.createOscillator();
      const gain = ctx.createGain();
      osc.frequency.value = 880;
      gain.gain.setValueAtTime(0.25, ctx.currentTime + offset);
      gain.gain.exponentialRampToValueAtTime(0.001, ctx.currentTime + offset + 0.3);
      osc.connect(gain).connect(ctx.destination);
      osc.start(ctx.currentTime + offset);
      osc.stop(ctx.currentTime + offset + 0.3);
    });
  } catch { /* audio not available */ }
}

// "45 s", "5 min", "1 min 30 s": the same wording everywhere a timer length is shown.
function timerText(seconds) {
  const m = Math.floor(seconds / 60), s = Math.round(seconds % 60);
  if (!m) return `${s} ${t("s")}`;
  return s ? `${m} ${t("min")} ${s} ${t("s")}` : `${m} ${t("min")}`;
}
function startTimer(label, seconds) {
  timers.push({ id: Date.now() + Math.random(), label, end: Date.now() + seconds * 1000, done: false });
  toast(`⏱ Timer started: ${timerText(seconds)}`);
  renderTimers();
  if (!timerTick) timerTick = setInterval(renderTimers, 500);
}
function formatClock(ms) {
  const total = Math.max(0, Math.ceil(ms / 1000));
  const m = Math.floor(total / 60);
  const s = total % 60;
  return `${m}:${String(s).padStart(2, "0")}`;
}
function renderTimers() {
  const now = Date.now();
  for (const t of timers) {
    if (!t.done && t.end <= now) {
      t.done = true;
      beep();
      toast(`⏰ Time's up: ${t.label}`, "success");
    }
  }
  $("#timers").innerHTML = timers.map((t) => `
    <div class="timer-chip ${t.done ? "done" : ""}">
      <span class="t">${t.done ? "Done!" : formatClock(t.end - now)}</span>
      <span class="lbl" title="${esc(t.label)}">${esc(t.label)}</span>
      <button class="btn btn-sm btn-ghost" data-timer="${t.id}" aria-label="Dismiss timer">✕</button>
    </div>`).join("");
  if (!timers.length && timerTick) { clearInterval(timerTick); timerTick = null; }
}
$("#timers").addEventListener("click", (e) => {
  const btn = e.target.closest("[data-timer]");
  if (!btn) return;
  const i = timers.findIndex((t) => String(t.id) === btn.dataset.timer);
  if (i >= 0) timers.splice(i, 1);
  renderTimers();
});

// ======================================================================
// Header badges
// ======================================================================
async function refreshBadges() {
  try {
    const s = await api.get("/api/summary");
    setBadge("#badge-pantry", s.pantryCount);
    setBadge("#badge-shopping", s.shoppingCount);
    return s;
  } catch { return null; }
}
function setBadge(sel, n) {
  const el = $(sel);
  el.hidden = !n;
  el.textContent = n > 99 ? "99+" : n;
}

// ======================================================================
// Ingredient autocomplete (uses the catalog sent by the server)
// ======================================================================
function catalogMatches(text, limit = 8) {
  const q = text.trim().toLowerCase();
  if (!q) return [];
  const starts = [], contains = [];
  for (const item of state.catalog) {
    const aliasHit = item.aliases.find((a) => a.startsWith(q));
    const label = (item.label || "").toLowerCase();
    if (item.name.startsWith(q) || (label && label.startsWith(q))) starts.push({ item, via: "" });
    else if (aliasHit) starts.push({ item, via: aliasHit });
    else if (item.name.includes(q)) contains.push({ item, via: "" });
  }
  return starts.concat(contains).slice(0, limit);
}

function attachAutocomplete(input, onPick) {
  const box = input.parentElement;
  let list = null, items = [], active = -1;
  const close = () => { if (list) list.remove(); list = null; active = -1; };
  const pick = (name) => { input.value = name; close(); onPick && onPick(name); };
  const draw = () => {
    items = catalogMatches(input.value);
    if (!items.length) return close();
    if (!list) {
      list = document.createElement("ul");
      list.className = "autocomplete";
      list.setAttribute("role", "listbox");
      box.appendChild(list);
      list.addEventListener("mousedown", (e) => {
        const li = e.target.closest("li");
        if (li) { e.preventDefault(); pick(li.dataset.name); }
      });
    }
    list.innerHTML = items.map((m, i) => `
      <li role="option" data-name="${esc(m.item.name)}" class="${i === active ? "active" : ""}">
        <span>${ingIcon(m.item.name, m.item.category)} ${esc(m.item.label || m.item.name)}</span>
        <small>${m.via ? `“${esc(m.via)}”` : esc(m.item.category)}</small>
      </li>`).join("");
  };
  input.setAttribute("autocomplete", "off");
  input.addEventListener("input", () => { active = -1; draw(); });
  input.addEventListener("blur", () => setTimeout(close, 120));
  input.addEventListener("keydown", (e) => {
    if (!list) return;
    if (e.key === "ArrowDown") { active = Math.min(active + 1, items.length - 1); draw(); e.preventDefault(); }
    else if (e.key === "ArrowUp") { active = Math.max(active - 1, 0); draw(); e.preventDefault(); }
    else if (e.key === "Enter" && active >= 0) { e.preventDefault(); pick(items[active].item.name); }
    else if (e.key === "Escape") close();
  });
}

// ======================================================================
// Recipe card (used on many pages)
// ======================================================================
function recipeCard(r) {
  const status = !state.me ? "" : r.ready ? "ready" : "almost";
  const missing = !state.me ? `<p class="small muted card-desc">${esc(r.description)}</p>` : r.missing.length
    ? `<div class="missing">${t("Missing")}: ${(r.missingLabels || r.missing).map(esc).join(", ")} · ~${money(r.missingCost)}</div>`
    : `<div><span class="pill green">✓ Ready to cook</span></div>`;
  return `
    <a class="recipe-card ${status}" href="#/recipe/${encodeURIComponent(r.id)}">
      ${r.photo
        ? `<div class="art photo"><img src="${esc(r.photo)}" alt="${esc(r.name)}" loading="lazy" decoding="async"></div>`
        : `<div class="art" aria-hidden="true">${esc(r.icon)}</div>`}
      <button class="fav-btn logged-in-only ${r.favorite ? "on" : ""}" data-fav="${esc(r.id)}" aria-label="${r.favorite ? "Remove from" : "Add to"} favorites" title="Favorite">${r.favorite ? "♥" : "♡"}</button>
      <div class="body">
        <h3>${esc(r.name)}</h3>
        <div class="meta"><span>⏱ ${r.minutes} min</span><span>${esc(r.difficulty)}</span><span>${DIET_LABEL[r.diet] || ""}</span></div>
        ${state.me ? `<div class="progress" title="You have ${r.haveCount} of ${r.requiredCount} ingredients"><span style="width:${r.percent}%"></span></div>` : ""}
        ${missing}
        <div class="foot">
          ${r.hidden ? `<span class="pill hidden-pill" title="${t("Only staff can see this recipe")}">🙈 ${t("Hidden")}</span>` : ""}
          ${r.expiringUsed ? `<span class="pill red">🕒 Uses ${plural(r.expiringUsed, "item")} expiring soon</span>` : ""}
          ${r.ratingCount ? `<span class="pill amber" title="${r.ratingCount} rating(s)">★ ${(r.ratingTenths / 10).toFixed(1)}</span>` : ""}
          ${r.likes ? `<span class="pill" title="Likes">👍 ${r.likes}</span>` : ""}${r.comments ? `<span class="pill" title="Comments">💬 ${r.comments}</span>` : ""}
          ${r.mine ? `<span class="pill primary">My recipe</span>` : r.userCreated ? `<span class="pill">by ${esc(r.authorName || "a user")}</span>` : ""}
          ${r.equipment.filter((e) => e !== "stove" && e !== "none").map((e) => `<span class="pill">${esc(cap(e))}</span>`).join("")}
          ${r.equipment.includes("none") ? `<span class="pill">No cooking</span>` : ""}
        </div>
      </div>
    </a>`;
}

// Favorite buttons inside cards (one listener for the whole page).
main.addEventListener("click", async (e) => {
  const btn = e.target.closest("[data-fav]");
  if (!btn) return;
  e.preventDefault();
  e.stopPropagation();
  try {
    const res = await api.post("/api/favorites/toggle", { id: btn.dataset.fav });
    btn.classList.toggle("on", res.favorite);
    btn.textContent = res.favorite ? "♥" : "♡";
    toast(res.favorite ? "Saved to favorites" : "Removed from favorites");
    if (currentRoute.name === "favorites") render();
  } catch (err) { showError(err); }
});

// ======================================================================
// Step pictures: a real video clip if the step has one, else animated SVGs chosen by the C++ technique matcher.
// A step can have two (e.g. peel, then cut); they are shown one after another.
// ======================================================================
function clipPlayer(clips, extraClass = "") {
  if (!clips || !clips.length) return "";
  return `
    <figure class="clip anim ${extraClass}">
      <img src="${esc(clips[0].src)}" data-clips="${esc(JSON.stringify(clips.map((c) => c.src)))}" alt="Animation: ${esc(clips.map((c) => c.title).join(", then "))}">
      <figcaption class="clip-label">${clips.map((c, i) => `<span data-clip-index="${i}" class="${i ? "" : "on"}">${esc(c.title)}</span>`).join('<span class="arrow">→</span>')}</figcaption>
    </figure>`;
}

// A real cooking clip when the C++ server found one for this step (s.video), otherwise the SVG animation.
// Clips are muted and loop like a GIF; they only load when scrolled into view (see startClips).
function stepMedia(s, extraClass = "") {
  if (!s.video) return clipPlayer(s.animations, extraClass);
  return `
    <figure class="clip video ${extraClass}">
      <video src="${esc(s.video)}" muted loop playsinline preload="metadata" aria-label="Video of this step"></video>
    </figure>`;
}

// Two-part steps switch picture every few seconds. The SVGs animate by themselves.
const CLIP_SWITCH_MS = 3500;       // how long each picture of a two-part step is shown
const VIDEO_VISIBLE_SHARE = 0.25;  // a step video plays once a quarter of it is on screen
let clipSwitcher = null;
let videoWatcher = null;
function startClips(root) {
  clearInterval(clipSwitcher);
  // Play step videos only while they are on screen, so a long recipe doesn't play ten at once.
  if (videoWatcher) videoWatcher.disconnect();
  const videos = $$("figure.clip.video video", root);
  for (const v of videos) {
    v.addEventListener("error", () => { const fig = v.closest(".clip"); if (fig) fig.hidden = true; });
  }
  if (videos.length) {
    videoWatcher = new IntersectionObserver((entries) => {
      for (const e of entries) {
        if (e.isIntersecting) e.target.play().catch(() => {}); // autoplay may be blocked: then it just shows a still
        else e.target.pause();
      }
    }, { threshold: VIDEO_VISIBLE_SHARE });
    videos.forEach((v) => videoWatcher.observe(v));
  }
  for (const img of $$("img[data-clips]", root)) {
    img.addEventListener("error", () => { const fig = img.closest(".clip"); if (fig) fig.hidden = true; });
  }
  const multi = $$("img[data-clips]", root).filter((img) => JSON.parse(img.dataset.clips).length > 1);
  if (!multi.length) return;
  clipSwitcher = setInterval(() => {
    for (const img of multi) {
      if (!img.isConnected) continue;
      const list = JSON.parse(img.dataset.clips);
      const next = (Number(img.dataset.current || 0) + 1) % list.length;
      img.dataset.current = next;
      img.src = list[next];
      const fig = img.closest(".clip");
      if (fig) $$("[data-clip-index]", fig).forEach((el) => el.classList.toggle("on", Number(el.dataset.clipIndex) === next));
    }
  }, CLIP_SWITCH_MS);
}

function emptyState(icon, title, text, actionHtml = "") {
  return `<div class="empty"><div class="big">${icon}</div><h3>${title}</h3><p>${text}</p>${actionHtml}</div>`;
}

// ======================================================================
// Page: Home
// ======================================================================
async function pageHome() {
  const s = await api.get("/api/summary");
  setBadge("#badge-pantry", s.pantryCount);
  setBadge("#badge-shopping", s.shoppingCount);
  const expiring = s.expiring.length ? `
    <div class="alert">
      <span class="alert-icon">🕒</span>
      <div style="flex:1;min-width:200px"><strong>Use soon:</strong> ${s.expiring.slice(0, 3).map((e) =>
        `${esc(e.label || e.name)} <span class="muted small">(${e.daysLeft < 0 ? t("expired") : e.daysLeft === 0 ? t("today") : `${e.daysLeft} ${t("d")}`})</span>`).join(", ")}${
        s.expiring.length > 3 ? ` <span class="muted">+${s.expiring.length - 3} ${t("more")}</span>` : ""}.
        <span>Recipes that use these are shown first.</span></div>
      <a class="btn btn-sm" href="#/recipes">See recipes</a>
    </div>` : "";

  const top = s.top.length
    ? `<div class="grid">${s.top.map(recipeCard).join("")}</div>`
    : emptyState("🧺", "Your pantry is empty", "Add what you have at home and PantryPal will find meals you can cook.",
        `<a class="btn btn-primary" href="#/pantry">Pick ingredients</a>`);

  main.innerHTML = `
    <section class="hero">
      <div>
        <div class="eyebrow">Cook with what you have</div>
        <h1>Pick the ingredients you have. <span>Get the meals you can cook,</span> with every step.</h1>
        <p class="lead">PantryPal turns a half-empty dorm fridge into real meals. Less food waste, less money on delivery, more confidence in the kitchen.</p>
        <div class="btn-row">
          <a class="btn btn-primary btn-lg" href="#/pantry">🧺 Pick ingredients</a>
          <a class="btn btn-lg" href="#/recipes">🍳 Find recipes</a>
          <button class="btn btn-lg btn-ghost" id="surprise">🎲 Surprise me</button>
        </div>
      </div>
      <img class="hero-photo hero-photo-tall" src="/media/home/cooking-with-pantrypal.jpg" alt="Someone cooking at the stove while following a PantryPal recipe on a tablet" width="380" height="475">
    </section>

    <div class="stat-cards">
      <a class="stat-card" href="#/pantry"><div class="num">${s.pantryCount}</div><div class="label">items in your pantry</div></a>
      <a class="stat-card" href="#/recipes"><div class="num" style="color:var(--green)">${s.readyCount}</div><div class="label">meals ready to cook</div></a>
      <a class="stat-card" href="#/recipes"><div class="num" style="color:var(--amber)">${s.almostCount}</div><div class="label">missing only 1–2 items</div></a>
      ${s.stats.totalCooked
        ? `<a class="stat-card" href="#/stats"><div class="num">${s.stats.totalCooked}</div><div class="label">${t("meals cooked")} · ~${money(s.stats.estimatedSavings)} ${t("saved")}</div></a>`
        : `<a class="stat-card" href="#/recipes"><div class="num">🍳</div><div class="label">Cook your first meal to start tracking savings</div></a>`}
    </div>
    ${expiring}

    <section class="section">
      <div class="section-head"><h2>Best matches right now</h2><a href="#/recipes">All recipes →</a></div>
      ${top}
    </section>

    <section class="section">
      <div class="section-head"><h2>How it works</h2></div>
      <div class="steps-how">
        <div class="card"><div class="how-num">1</div><h3>Pick what you have</h3><p class="muted">Type ingredients or tap them from the list. Typos like “tomatos”, plurals and Uzbek names like “tuxum” are understood.</p></div>
        <div class="card"><div class="how-num">2</div><h3>Get matching meals</h3><p class="muted">The Smart Matcher shows meals you can cook now and ones missing only one or two items, filtered by time, diet, budget and equipment.</p></div>
        <div class="card"><div class="how-num">3</div><h3>Cook step by step</h3><p class="muted">Follow short numbered steps with built-in timers. Missing items go to your shopping list with a price estimate.</p></div>
      </div>
    </section>`;

  $("#surprise").addEventListener("click", surpriseMe);
}

async function surpriseMe() {
  try {
    const r = await api.get("/api/random");
    location.hash = `#/recipe/${encodeURIComponent(r.id)}`;
  } catch (err) { showError(err); }
}

// ======================================================================
// Page: Pantry (Ingredient Picker)
// ======================================================================
async function pagePantry() {
  const data = await api.get("/api/pantry");
  let pantry = data.items;
  let filter = "";

  main.innerHTML = `
    <div class="page-head">
      <div><h1>My pantry</h1><p>Add what you have at home. Add an expiry date to food that goes off soon and PantryPal will suggest recipes that use it first.</p></div>
      <a class="btn btn-primary" href="#/recipes">🍳 Find recipes</a>
    </div>
    <div class="two-col">
      <div>
        <div class="card">
          <h3>Add an ingredient</h3>
          <form id="add-form" class="form-row" novalidate>
            <div class="add-box">
              <input type="text" id="add-name" placeholder="e.g. eggs, pomidor, chiken…" aria-label="Ingredient name" maxlength="60">
            </div>
            <input type="date" id="add-expiry" class="shrink" style="width:170px" aria-label="Expiry date (optional)" title="Expiry date (optional)">
            <button class="btn btn-primary shrink" type="submit">Add</button>
          </form>
          <p class="hint">Expiry date is optional. Typos, Uzbek and Russian names are fine.</p>
          <div id="add-result"></div>
        </div>

        <div class="card" style="margin-top:16px">
          <div class="section-head" style="margin-bottom:10px">
            <h3 style="margin:0">Quick pick</h3>
            <input type="search" id="chip-filter" placeholder="Filter…" style="max-width:200px;min-height:36px" aria-label="Filter ingredient list">
          </div>
          <div id="chips"></div>
        </div>
      </div>

      <aside class="card sticky">
        <div class="section-head" style="margin-bottom:6px">
          <h3 style="margin:0">In your pantry <span class="muted" id="pantry-count"></span></h3>
          <button class="btn btn-sm btn-ghost btn-danger" id="clear-pantry">Clear</button>
        </div>
        <div id="pantry-items"></div>
      </aside>
    </div>`;

  const has = (name) => pantry.some((p) => p.name === name);

  // Clicks change the page AT ONCE; the requests go to the C++ server one after another in the background.
  // When the last one has answered, the page shows the server's list (the server has the final word).
  let pending = 0;
  let queue = Promise.resolve();
  let serverList = null;
  function sendInBackground(path, data) {
    pending++;
    queue = queue.then(async () => {
      try { serverList = (await api.post(path, data)).items; }
      catch (err) { showError(err); }
      pending--;
      if (pending === 0 && serverList) {
        pantry = serverList;
        drawPantry();
        drawChips();
      }
    });
  }
  function toggleLocally(name) {
    if (has(name)) {
      pantry = pantry.filter((p) => p.name !== name);
      sendInBackground("/api/pantry/remove", { name });
    } else {
      const item = state.catalog.find((i) => i.name === name);
      pantry = [...pantry, { name, category: item ? item.category : "other", expiry: "", daysLeft: null }];
      sendInBackground("/api/pantry/add", { name });
    }
    drawPantry();
  }

  function drawPantry() {
    $("#pantry-count").textContent = `(${pantry.length})`;
    $("#clear-pantry").hidden = !pantry.length;
    setBadge("#badge-pantry", pantry.length);
    if (!pantry.length) {
      $("#pantry-items").innerHTML = `<p class="muted" style="margin-top:12px">Nothing here yet. Tap ingredients on the left to add them.</p>`;
      return;
    }
    const sorted = [...pantry].sort((a, b) => {
      const da = a.daysLeft ?? 9999, db = b.daysLeft ?? 9999;
      return da - db || a.name.localeCompare(b.name);
    });
    $("#pantry-items").innerHTML = `<ul class="pantry-list">${sorted.map((p) => {
      let badge = "";
      if (p.daysLeft !== null) {
        if (p.daysLeft < 0) badge = `<span class="pill red">Expired</span>`;
        else if (p.daysLeft <= 3) badge = `<span class="pill red">${p.daysLeft === 0 ? "Today" : `${p.daysLeft}d left`}</span>`;
      }
      return `<li>
        <span aria-hidden="true">${ingIcon(p.name, p.category)}</span>
        <span class="name">${esc(p.label || p.name)}</span>
        <span class="pantry-badge">${badge}</span>
        <input type="date" value="${esc(p.expiry)}" data-expiry="${esc(p.name)}" aria-label="Expiry date for ${esc(p.name)}" title="Expiry date">
        <button class="btn btn-sm btn-ghost" data-remove="${esc(p.name)}" aria-label="Remove ${esc(p.name)}">✕</button>
      </li>`;
    }).join("")}</ul>`;
  }

  function drawChips() {
    const f = filter.trim().toLowerCase();
    const html = state.categories.map((cat) => {
      const items = state.catalog.filter((i) => i.category === cat && !i.staple &&
        (!f || i.name.includes(f) || i.aliases.some((a) => a.includes(f))));
      if (!items.length) return "";
      return `<div class="cat-block"><h4>${CATEGORY_ICONS[cat] || ""} ${esc(t("cat:" + cat))}</h4><div class="chips">${items.map((i) =>
        `<button type="button" class="chip ${has(i.name) ? "on" : ""}" data-chip="${esc(i.name)}" aria-pressed="${has(i.name)}">${i.icon ? esc(i.icon) + " " : ""}${esc(i.label || i.name)}</button>`).join("")}</div></div>`;
    }).join("");
    $("#chips").innerHTML = html || `<p class="muted">No ingredient matches “${esc(filter)}”.</p>`;
  }

  async function addIngredient(name, expiry = "") {
    const res = await api.post("/api/pantry/add", { name, expiry });
    pantry = res.items;
    const box = $("#add-result");
    if (res.status === "suggestions") {
      box.innerHTML = `<div class="suggest-box"><strong>${esc(res.message)}</strong><div class="chips" style="margin-top:8px">${
        res.suggestions.map((s) => `<button type="button" class="chip" data-suggest="${esc(s)}">${esc(s)}</button>`).join("")}</div></div>`;
    } else if (res.status === "unknown") {
      box.innerHTML = `<div class="suggest-box">${esc(res.message)} Try a simpler name, or pick from the list below.</div>`;
    } else {
      box.innerHTML = "";
      toast(res.message, res.status === "corrected" ? "" : "success");
    }
    drawPantry();
    drawChips();
    return res;
  }

  attachAutocomplete($("#add-name"));
  $("#add-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const name = $("#add-name").value.trim();
    if (!name) { toast("Type an ingredient first", "error"); return; }
    const button = $("#add-form button[type=submit]");
    if (button.disabled) return; // previous request still running
    button.disabled = true;
    try {
      const res = await addIngredient(name, $("#add-expiry").value);
      if (res.status === "exact" || res.status === "corrected") {
        $("#add-name").value = "";
        $("#add-expiry").value = "";
      }
      $("#add-name").focus();
    } catch (err) { showError(err); }
    finally { button.disabled = false; }
  });

  $("#add-result").addEventListener("click", async (e) => {
    const b = e.target.closest("[data-suggest]");
    if (!b) return;
    try {
      await addIngredient(b.dataset.suggest, $("#add-expiry").value);
      $("#add-name").value = "";
    } catch (err) { showError(err); }
  });

  $("#chips").addEventListener("click", (e) => {
    const chip = e.target.closest("[data-chip]");
    if (!chip) return;
    toggleLocally(chip.dataset.chip);
    const on = has(chip.dataset.chip);
    chip.classList.toggle("on", on);
    chip.setAttribute("aria-pressed", String(on));
  });

  $("#chip-filter").addEventListener("input", (e) => { filter = e.target.value; drawChips(); });

  $("#pantry-items").addEventListener("click", (e) => {
    const b = e.target.closest("[data-remove]");
    if (!b) return;
    toggleLocally(b.dataset.remove);
    drawChips();
  });
  $("#pantry-items").addEventListener("change", async (e) => {
    const input = e.target.closest("[data-expiry]");
    if (!input) return;
    try {
      pantry = (await api.post("/api/pantry/expiry", { name: input.dataset.expiry, expiry: input.value })).items;
      drawPantry();
      toast("Expiry date saved");
    } catch (err) { showError(err); }
  });
  $("#clear-pantry").addEventListener("click", () => {
    openModal(`<h2>Clear your pantry?</h2><p class="muted">This removes all ${pantry.length} items. Your recipes, favorites and history stay.</p>
      <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">Clear pantry</button></div>`, (m) => {
      $("#m-cancel", m).onclick = closeModal;
      $("#m-ok", m).onclick = async () => {
        try { pantry = (await api.post("/api/pantry/clear")).items; drawPantry(); drawChips(); closeModal(); }
        catch (err) { showError(err); }
      };
    });
  });

  drawPantry();
  drawChips();
}

// ======================================================================
// Page: Recipes (Smart Matcher + Student Mode)
// ======================================================================
const recipeView = { search: "", browse: false };
const MOBILE_VISIBLE_CARDS = 6; // phones: "Missing a few items" shows this many cards before "Show all"

async function pageRecipes() {
  const s = state.settings;
  const guest = !state.me;
  if (guest) recipeView.browse = true; // no pantry yet: show every recipe
  main.innerHTML = `
    <div class="page-head">
      <div><h1>${guest ? t("All recipes") : t("Recipes for you")}</h1><p>${guest
        ? t("Look around freely. Create a free account to match recipes with the food you have at home.")
        : t("Meals you can cook now and meals missing only one or two ingredients, sorted ready-first.")}</p></div>
      <div class="btn-row"><button class="btn" id="surprise2">🎲 Surprise me</button>${guest
        ? `<a class="btn btn-primary" href="#/login/signup">${t("Create a free account")}</a>`
        : `<a class="btn" href="#/new">＋ Add recipe</a>`}</div>
    </div>
    <div class="sidebar-layout${guest ? " no-sidebar" : ""}">
      <aside class="card sticky" id="filters" aria-label="Student Mode filters" ${guest ? "hidden" : ""}>
        <details class="filters" ${window.innerWidth > 980 ? "open" : ""}>
        <summary><h3>🎓 Student Mode <span class="muted small" id="filter-summary"></span></h3></summary>
        <label class="field"><span>Max cooking time</span>
          <div class="segmented" data-setting="maxMinutes">
            ${[[0, "Any"], [10, "10m"], [20, "20m"], [30, "30m"], [60, "1h"]].map(([v, l]) => `<button type="button" data-value="${v}" class="${s.maxMinutes === v ? "on" : ""}">${l}</button>`).join("")}
          </div></label>
        <label class="field"><span>Diet</span>
          <div class="segmented" data-setting="diet">
            ${[["any", "Any"], ["vegetarian", "Veggie"], ["vegan", "Vegan"]].map(([v, l]) => `<button type="button" data-value="${v}" class="${s.diet === v ? "on" : ""}">${l}</button>`).join("")}
          </div></label>
        <label class="field"><span>Missing ingredients allowed</span>
          <div class="segmented" data-setting="maxMissing">
            ${[0, 1, 2, 3].map((v) => `<button type="button" data-value="${v}" class="${s.maxMissing === v ? "on" : ""}">${v === 0 ? "None" : v}</button>`).join("")}
          </div></label>
        <label class="field"><span>Max extra spend</span>
          <select id="budget">
            ${[[0, "Any amount"], [5000, "Up to 5,000 so'm"], [15000, "Up to 15,000 so'm"], [30000, "Up to 30,000 so'm"], [60000, "Up to 60,000 so'm"]]
              .map(([v, l]) => `<option value="${v}" ${s.maxBudget === v ? "selected" : ""}>${l}</option>`).join("")}
          </select></label>
        <div class="field"><span style="display:block;font-weight:600;font-size:.9rem;margin-bottom:6px">My equipment</span>
          ${EQUIPMENT.map((e) => `<label class="checkline"><input type="checkbox" data-equipment="${e.id}" ${s.equipment.includes(e.id) ? "checked" : ""}> ${e.icon} ${e.label}</label>`).join("")}
          <div class="hint">No-cook recipes are always shown.</div>
        </div>
        <label class="switch"><span><strong style="font-size:.9rem">Assume basics</strong><br><span class="hint">salt, pepper, oil, water</span></span>
          <input type="checkbox" id="staples" ${s.assumeStaples ? "checked" : ""}></label>
        </details>
      </aside>

      <section>
        <div class="form-row" style="margin-bottom:16px;align-items:center">
          <input type="search" id="search" placeholder="Search recipes, ingredients or tags (e.g. soup, uzbek, rice)…" value="${esc(recipeView.search)}" aria-label="Search recipes">
          <label class="checkline shrink nowrap" ${guest ? "hidden" : ""}><input type="checkbox" id="browse" ${recipeView.browse ? "checked" : ""}> Show all recipes</label>
        </div>
        <div id="results"><p class="muted">Finding recipes…</p></div>
      </section>
    </div>`;

  // One-line summary shown next to the "Student Mode" title (useful when the panel is collapsed).
  function drawFilterSummary() {
    const st = state.settings;
    const parts = [];
    if (st.maxMinutes) parts.push(`≤${st.maxMinutes} min`);
    if (st.diet !== "any") parts.push(st.diet);
    if (st.maxBudget) parts.push(`≤${money(st.maxBudget)}`);
    parts.push(`${st.maxMissing} missing`);
    $("#filter-summary").textContent = `· ${parts.join(" · ")}`;
  }
  drawFilterSummary();

  async function saveSetting(data) {
    try {
      state.settings = await api.post("/api/settings", data);
      drawFilterSummary();
      loadResults();
    } catch (err) { showError(err); }
  }

  $$(".segmented[data-setting]").forEach((group) => {
    group.addEventListener("click", (e) => {
      const b = e.target.closest("button");
      if (!b) return;
      $$("button", group).forEach((x) => x.classList.toggle("on", x === b));
      saveSetting({ [group.dataset.setting]: b.dataset.value });
    });
  });
  $("#budget").addEventListener("change", (e) => saveSetting({ maxBudget: e.target.value }));
  $$("[data-equipment]").forEach((cb) => cb.addEventListener("change", () => {
    const list = $$("[data-equipment]").filter((c) => c.checked).map((c) => c.dataset.equipment);
    saveSetting({ equipment: list.join(",") });
  }));
  $("#staples").addEventListener("change", (e) => saveSetting({ assumeStaples: e.target.checked ? "1" : "0" }));

  let searchTimer = null;
  $("#search").addEventListener("input", (e) => {
    recipeView.search = e.target.value;
    clearTimeout(searchTimer);
    searchTimer = setTimeout(loadResults, 200);
  });
  $("#browse").addEventListener("change", (e) => { recipeView.browse = e.target.checked; loadResults(); });
  $("#surprise2").addEventListener("click", surpriseMe);

  let requestNumber = 0;
  async function loadResults() {
    const mine = ++requestNumber;
    try {
      const data = await api.get("/api/recipes", { search: recipeView.search, browse: recipeView.browse ? "1" : "0" });
      if (mine !== requestNumber) return; // a newer search already started
      const ready = data.recipes.filter((r) => r.ready);
      const almost = data.recipes.filter((r) => !r.ready);
      let html = "";
      if (!data.recipes.length) {
        html = emptyState("🔍", "No recipes match", recipeView.search
          ? `Nothing found for “${esc(recipeView.search)}” with your current filters.`
          : "Add more ingredients to your pantry, or relax the Student Mode filters (more missing items, more time, more equipment).",
          `<a class="btn btn-primary" href="#/pantry">Add ingredients</a>`);
      } else {
        if (ready.length) html += `<div class="section-head"><h2>✅ Ready to cook <span class="muted">(${ready.length})</span></h2></div><div class="grid">${ready.map(recipeCard).join("")}</div>`;
        else html += `<div class="alert" style="margin-top:0;margin-bottom:8px"><span class="alert-icon">💡</span><div>Nothing is fully ready yet. The meals below need only a few more items — add them to your shopping list from the recipe page.</div></div>`;
        // On phones a long list is tiring: show the first few, the rest behind a button.
        const fold = window.innerWidth <= 700 && almost.length > MOBILE_VISIBLE_CARDS && ready.length > 0;
        if (almost.length) html += `<div class="section-head" style="margin-top:28px"><h2>${guest ? "📖 " + t("All recipes") : recipeView.browse ? "📖 " + t("Other recipes") : "🛒 " + t("Missing a few items")} <span class="muted">(${almost.length})</span></h2></div>
          <div class="grid ${fold ? "folded" : ""}" id="almost-grid">${almost.map(recipeCard).join("")}</div>
          ${fold ? `<button class="btn" id="show-all" style="margin-top:14px">${t("Show all")} ${almost.length}</button>` : ""}`;
      }
      if (guest && ready.length === 0) html = html.replace(/<div class="alert"[\s\S]*?<\/div><\/div>/, "");
      html += `<p class="muted small" style="margin-top:20px">${t("Showing {0} of {1} recipes", data.count, data.total)}</p>`;
      $("#results").innerHTML = html;
      const showAll = $("#show-all");
      if (showAll) showAll.onclick = () => { $("#almost-grid").classList.remove("folded"); showAll.remove(); };
    } catch (err) { showError(err); }
  }
  loadResults();
}

// ======================================================================
// Page: Recipe detail (Step-by-step cooking)
// ======================================================================
async function pageRecipe(id) {
  const data = await api.get("/api/recipe", { id });
  const r = data.recipe;
  const stateIcon = { have: ["have", "✓"], staple: ["staple", "~"], missing: ["missing", "!"], "optional-have": ["have", "✓"], "optional-missing": ["optional", "?"] };
  const stateText = { have: "You have it", staple: "Basic — assumed you have it", missing: "Missing", "optional-have": "Optional · you have it", "optional-missing": "Optional" };

  main.innerHTML = `
    <p class="no-print"><a href="#/recipes">← Back to recipes</a></p>
    <div class="detail-head">
      ${r.photo
        ? `<div class="detail-art photo"><img src="${esc(r.photo)}" alt="${esc(r.name)}"></div>`
        : `<div class="detail-art" aria-hidden="true">${esc(r.icon)}</div>`}
      <div>
        ${r.hidden ? `<div class="hidden-note">🙈 ${t("Hidden: only staff can see this recipe. Normal users cannot find or open it.")}</div>` : ""}
        <h1>${esc(r.name)}</h1>
        <p class="muted" style="font-size:1.05rem">${esc(r.description)}</p>
        <div class="by-line">${r.userCreated ? `<span>Shared by <strong>${r.mine ? "you" : esc(r.authorName || r.author)}</strong></span>` : ""}
          <span class="rate logged-in-only" id="rate" role="group" aria-label="Your rating">${[1, 2, 3, 4, 5].map((n) =>
            `<button type="button" data-stars="${n}" class="${n <= r.myRating ? "on" : ""}" aria-label="${n} star${n > 1 ? "s" : ""}" title="${n} star${n > 1 ? "s" : ""}">★</button>`).join("")}</span>
          <span class="muted small logged-in-only" id="rate-text">${r.ratingCount ? `${(r.ratingTenths / 10).toFixed(1)} from ${plural(r.ratingCount, "rating")}` : "Be the first to rate"}${r.myRating ? ` · you gave ${r.myRating}` : ""}</span></div>
        <div class="meta">
          <span>⏱ ${r.minutes} min</span><span>🍽 ${plural(r.servings, "serving")}</span><span>📶 ${esc(r.difficulty)}</span>
          <span>${DIET_LABEL[r.diet]}</span><span>🌍 ${esc(t(r.cuisine))}</span>
          <span>🔧 ${r.equipment.map((e) => t(e === "none" ? "no cooking" : e)).map(esc).join(", ")}</span>
          ${data.timesCooked ? `<span>👩‍🍳 cooked ${plural(data.timesCooked, "time")}</span>` : ""}
        </div>
        <div class="btn-row no-print">
          <a class="btn btn-primary btn-lg" href="#/cook/${encodeURIComponent(r.id)}">▶ Start cooking</a>
          ${state.me ? `<button class="btn btn-lg" id="fav">${r.favorite ? t("♥ Saved") : t("♡ Save")}</button>
          <button class="btn btn-lg" id="cooked">✓ I cooked this</button>
          ${r.missing.length ? `<button class="btn btn-lg" id="add-missing">🛒 ${t("Add {0} missing item(s)", r.missing.length)}</button>` : ""}`
          : `<a class="btn btn-lg" href="#/login/signup">${t("Sign up to save it")}</a>`}
          ${r.video ? `<a class="btn btn-lg btn-youtube" href="${esc(r.video)}" target="_blank" rel="noopener noreferrer">▶ Watch on YouTube</a>` : ""}
          <button class="btn btn-lg btn-ghost" id="print-btn" title="Print recipe">🖨 Print</button>
          ${data.canEdit || data.canEditMedia ? `<a class="btn btn-lg btn-ghost" href="#/edit/${encodeURIComponent(r.id)}">✏️ Edit</a>` : ""}
          ${data.canHide ? `<button class="btn btn-lg btn-ghost" id="hide-toggle">${r.hidden ? `👁 ${t("Show to everyone")}` : `🙈 ${t("Hide")}`}</button>` : ""}
          ${data.canDelete ? `<button class="btn btn-lg btn-ghost btn-danger" id="delete">🗑 Delete</button>` : ""}
        </div>
      </div>
    </div>

    <div class="two-col" style="grid-template-columns:minmax(0,1fr) minmax(0,1.35fr)">
      <section class="card">
        <div class="section-head" style="margin-bottom:6px"><h3 style="margin:0">Ingredients</h3>
          ${state.me ? `<span class="pill ${r.ready ? "green" : "amber"}">${r.haveCount}/${r.requiredCount} · ${r.percent}%</span>` : ""}</div>
        ${!state.me ? "" : r.missing.length ? `<p class="small muted">Missing items cost about <strong>${money(r.missingCost)}</strong>.</p>` : `<p class="small" style="color:var(--green);font-weight:600">You have everything you need!</p>`}
        <ul class="ing-list">
          ${data.ingredients.map((i) => {
            const [cls, mark] = state.me ? stateIcon[i.state] : ["staple", "•"]; // guests have no pantry to compare with
            const optional = i.state.startsWith("optional");
            return `<li>
              <span class="ing-state ${cls}" title="${stateText[i.state]}">${mark}</span>
              <div style="flex:1">
                <div><span class="ing-name">${esc(i.label || i.name)}</span>${optional ? ` <span class="pill">optional</span>` : ""}${i.expiringSoon ? ` <span class="pill red">use soon</span>` : ""}</div>
                <div class="ing-amount">${esc(i.amount)}${i.state === "missing" && state.me ? ` · ~${money(i.price)}${i.onShoppingList ? ` · ${t("on shopping list")}` : ""}` : ""}${i.state === "staple" ? ` · ${t("basic")}` : ""}</div>
              </div>
            </li>`;
          }).join("")}
        </ul>
      </section>
      <section class="card">
        <h3>Steps</h3>
        <ol class="step-list">
          ${data.steps.map((s, i) => `<li class="${s.video || s.animations.length ? "has-clip" : ""}">
            <span class="step-num">${i + 1}</span>
            <div><div>${esc(s.text)}</div>
              ${s.timerSeconds ? `<button class="btn btn-sm timer-btn no-print" data-timer-sec="${s.timerSeconds}" data-timer-label="${esc(r.name)} · step ${i + 1}">⏱ Start ${timerText(s.timerSeconds)} timer</button>` : ""}
            </div>
            ${stepMedia(s, "small no-print")}</li>`).join("")}
        </ol>
      </section>
    </div>
    <section class="card community-box no-print" id="community-box" aria-label="Likes and comments"><p class="muted">Loading comments…</p></section>`;
  loadCommunityBox(r);

  $("#print-btn").addEventListener("click", () => window.print());
  if (!state.me) { startClips(main); bindTimers(r); return; }
  $("#fav").addEventListener("click", async (e) => {
    try {
      const res = await api.post("/api/favorites/toggle", { id: r.id });
      e.target.textContent = res.favorite ? t("♥ Saved") : t("♡ Save");
      toast(res.favorite ? "Saved to favorites" : "Removed from favorites");
    } catch (err) { showError(err); }
  });
  const addMissing = $("#add-missing");
  if (addMissing) addMissing.addEventListener("click", async () => {
    try {
      const res = await api.post("/api/shopping/addMissing", { id: r.id });
      toast(res.message, "success");
      refreshBadges();
      render();
    } catch (err) { showError(err); }
  });
  startClips(main);
  $("#cooked").addEventListener("click", () => openCookedModal(r));
  bindTimers(r);
  const del = $("#delete");
  if (del) del.addEventListener("click", () => confirmDeleteRecipe(r.id, r.name, () => { location.hash = "#/recipes"; }));
  const hideToggle = $("#hide-toggle");
  if (hideToggle) hideToggle.addEventListener("click", () => setRecipeHidden(r.id, !r.hidden, hideToggle, render));
  $("#rate").addEventListener("click", async (e) => {
    const b = e.target.closest("[data-stars]");
    if (!b) return;
    try {
      const res = await api.post("/api/recipes/rate", { id: r.id, stars: b.dataset.stars });
      $$("[data-stars]").forEach((x) => x.classList.toggle("on", Number(x.dataset.stars) <= res.myRating));
      $("#rate-text").textContent = `${(res.ratingTenths / 10).toFixed(1)} from ${plural(res.ratingCount, "rating")} · you gave ${res.myRating}`;
      toast("Thanks for rating!", "success");
    } catch (err) { showError(err); }
  });
}

function bindTimers() {
  $$("[data-timer-sec]").forEach((b) => b.addEventListener("click", () => startTimer(b.dataset.timerLabel, Number(b.dataset.timerSec))));
}

function openCookedModal(r) {
  if (!state.me) { // guests cannot save history
    toast(t("Well done! Create a free account to keep your cooking history."), "success");
    location.hash = `#/recipe/${encodeURIComponent(r.id)}`;
    return;
  }
  openModal(`
    <h2>Nice cooking! 👩‍🍳</h2>
    <p class="muted">Save <strong>${esc(r.name)}</strong> to your cooking history.</p>
    <label class="checkline" style="margin:14px 0 20px"><input type="checkbox" id="m-use" checked> Remove the ingredients I used from my pantry <span class="muted small">(basics like salt and oil stay)</span></label>
    <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">Save</button></div>`, (m) => {
    $("#m-cancel", m).onclick = closeModal;
    $("#m-ok", m).onclick = async () => {
      try {
        const res = await api.post("/api/cooked", { id: r.id, useIngredients: $("#m-use", m).checked ? "1" : "0" });
        closeModal();
        toast(res.message, "success");
        refreshBadges();
        if (currentRoute.name === "cook") location.hash = `#/recipe/${encodeURIComponent(r.id)}`;
        else render();
      } catch (err) { showError(err); }
    };
  });
}

// ======================================================================
// Page: Cook mode (one big step at a time)
// ======================================================================
let cookKeyHandler = null;

async function pageCook(id) {
  const data = await api.get("/api/recipe", { id });
  const r = data.recipe;
  const steps = data.steps;
  let index = 0;
  let localTimer = null; // { end, paused, remaining }
  let localTick = null;

  const root = document.createElement("div");
  root.className = "cook";
  root.setAttribute("role", "dialog");
  root.setAttribute("aria-label", `Cooking ${r.name}`);
  document.body.appendChild(root);
  main.innerHTML = "";

  function stopLocalTimer() { clearInterval(localTick); localTick = null; localTimer = null; }

  // Timer buttons only change the clock and the button label. Re-drawing the whole step would restart its clip.
  function updateTimerUI() {
    const s = steps[index];
    const clock = $("#c-clock", root), btn = $("#c-start", root);
    if (clock) clock.textContent = formatClock(localTimer ? (localTimer.paused ? localTimer.remaining : localTimer.end - Date.now()) : s.timerSeconds * 1000);
    if (btn) btn.textContent = localTimer && !localTimer.paused ? "⏸ " + t("Pause") : "▶ " + t("Start timer");
  }

  function draw() {
    const s = steps[index];
    const last = index === steps.length - 1;
    root.innerHTML = `
      <div class="cook-top">
        <span style="font-size:1.6rem">${esc(r.icon)}</span>
        <span class="title">${esc(r.name)}</span>
        <button class="btn btn-sm" id="c-exit">✕ Exit</button>
      </div>
      <div class="cook-progress"><span style="width:${((index + 1) / steps.length) * 100}%"></span></div>
      <div class="cook-body">
        <div class="cook-step" aria-live="polite">
          ${s.video || s.animations.length ? stepMedia(s, "big")
            : r.photo ? `<figure class="clip big"><img src="${esc(r.photo)}" alt="${esc(r.name)}"></figure>` : ""}
          <div class="label">Step ${index + 1} of ${steps.length}</div>
          <div class="text">${esc(s.text)}</div>
          ${s.timerSeconds ? `<div class="cook-timer">
              <div class="clock" id="c-clock">${formatClock((localTimer ? (localTimer.paused ? localTimer.remaining : localTimer.end - Date.now()) : s.timerSeconds * 1000))}</div>
              <div class="btn-row">
                <button class="btn btn-primary" id="c-start">${localTimer && !localTimer.paused ? "⏸ Pause" : "▶ Start timer"}</button>
                <button class="btn" id="c-reset">↺ Reset</button>
                <button class="btn btn-ghost" id="c-bg" title="Keep this timer running in the corner while you continue">Run in background</button>
              </div>
            </div>` : ""}
          ${index === 0 ? `<div class="cook-ings"><strong>You need:</strong> ${data.ingredients.filter((i) => !i.state.startsWith("optional")).map((i) => `${esc(i.label || i.name)} (${esc(i.amount)})`).join(", ")}</div>` : ""}
        </div>
      </div>
      <div class="cook-nav">
        <button class="btn btn-lg" id="c-prev" ${index === 0 ? "disabled" : ""}>← Back</button>
        <button class="btn btn-lg btn-primary" id="c-next">${last ? "✓ Finish" : "Next step →"}</button>
      </div>`;

    startClips(root);
    $("#c-exit", root).onclick = () => { location.hash = `#/recipe/${encodeURIComponent(r.id)}`; };
    $("#c-prev", root).onclick = () => go(-1);
    $("#c-next", root).onclick = () => (last ? finish() : go(1));
    if (s.timerSeconds) {
      $("#c-start", root).onclick = () => {
        if (!localTimer) {
          localTimer = { end: Date.now() + s.timerSeconds * 1000, paused: false, remaining: 0 };
        } else if (localTimer.paused) {
          localTimer.end = Date.now() + localTimer.remaining;
          localTimer.paused = false;
        } else {
          localTimer.remaining = localTimer.end - Date.now();
          localTimer.paused = true;
        }
        if (!localTick) localTick = setInterval(tick, 250);
        updateTimerUI();
      };
      $("#c-reset", root).onclick = () => { stopLocalTimer(); updateTimerUI(); };
      $("#c-bg", root).onclick = () => {
        // the paused time counts too, so "Run in background" never restarts a half-used timer
        const left = !localTimer ? s.timerSeconds * 1000 : localTimer.paused ? localTimer.remaining : localTimer.end - Date.now();
        startTimer(`${r.name} · step ${index + 1}`, Math.max(1, Math.round(left / 1000)));
        stopLocalTimer();
        updateTimerUI();
      };
    }
  }

  function tick() {
    if (!localTimer || localTimer.paused) return;
    const left = localTimer.end - Date.now();
    const clock = $("#c-clock", root);
    if (clock) clock.textContent = formatClock(left);
    if (left <= 0) {
      stopLocalTimer();
      beep();
      toast("⏰ Time's up! Go to the next step when ready.", "success");
      if (clock) clock.textContent = "Done!";
    }
  }

  function go(delta) {
    stopLocalTimer();
    index = Math.max(0, Math.min(steps.length - 1, index + delta));
    draw();
  }
  function finish() {
    stopLocalTimer();
    openCookedModal(r);
  }

  cookKeyHandler = (e) => {
    if ($("#modal-root").innerHTML) return;
    if (e.key === "ArrowRight") { index === steps.length - 1 ? finish() : go(1); }
    else if (e.key === "ArrowLeft") go(-1);
    else if (e.key === "Escape") location.hash = `#/recipe/${encodeURIComponent(r.id)}`;
  };
  document.addEventListener("keydown", cookKeyHandler);
  // A phone propped up in the kitchen must not lock in the middle of a step.
  let wakeLock = null;
  const keepAwake = async () => {
    try { if ("wakeLock" in navigator && document.visibilityState === "visible") wakeLock = await navigator.wakeLock.request("screen"); }
    catch { /* not supported or not allowed: the screen may turn off as usual */ }
  };
  keepAwake();
  document.addEventListener("visibilitychange", keepAwake); // the lock ends when the tab is hidden; ask again
  cookCleanup = () => {
    stopLocalTimer();
    document.removeEventListener("keydown", cookKeyHandler);
    document.removeEventListener("visibilitychange", keepAwake);
    if (wakeLock) wakeLock.release().catch(() => {});
    root.remove();
  };
  draw();
}
let cookCleanup = null;

// ======================================================================
// Page: Shopping list
// ======================================================================
async function pageShopping() {
  let list = await api.get("/api/shopping");

  main.innerHTML = `
    <div class="page-head">
      <div><h1>Shopping list</h1><p>Missing ingredients from recipes land here, with a price estimate. Tick items as you buy them, then move them to your pantry in one click.</p></div>
      <div class="btn-row no-print"><button class="btn" id="copy">📋 Copy</button><button class="btn" id="print-list">🖨 Print</button></div>
    </div>
    <div class="two-col">
      <section class="card">
        <form id="shop-form" class="form-row no-print" novalidate>
          <div class="add-box"><input type="text" id="shop-name" placeholder="Add an item (e.g. milk, bread, dish soap)" aria-label="Item to buy" maxlength="60"></div>
          <button class="btn btn-primary shrink" type="submit">Add</button>
        </form>
        <div id="shop-items" style="margin-top:8px"></div>
      </section>
      <aside class="card sticky no-print">
        <h3>Summary</h3>
        <div id="shop-summary"></div>
      </aside>
    </div>`;

  function draw() {
    setBadge("#badge-shopping", list.items.length);
    const bought = list.items.filter((i) => i.checked).length;
    if (!list.items.length) {
      $("#shop-items").innerHTML = emptyState("🛒", "Your list is empty", "Open a recipe that is missing something and tap “Add missing items”.", `<a class="btn" href="#/recipes">Browse recipes</a>`);
    } else {
      $("#shop-items").innerHTML = `<ul class="shop-list">${list.items.map((i) => `
        <li class="${i.checked ? "done" : ""}">
          <input type="checkbox" data-toggle="${esc(i.name)}" ${i.checked ? "checked" : ""} aria-label="Bought ${esc(i.name)}">
          <span aria-hidden="true">${ingIcon(i.name, i.category)}</span>
          <div class="grow">
            <div class="name">${esc(i.label || i.name)}</div>
            <div class="small muted">${i.known ? `${esc(i.buyUnit)} · ~${money(i.price)}` : "price unknown"}${i.forRecipe ? ` · for ${esc(i.forRecipe)}` : ""}</div>
          </div>
          <button class="btn btn-sm btn-ghost no-print" data-del="${esc(i.name)}" aria-label="Remove ${esc(i.name)}">✕</button>
        </li>`).join("")}</ul>
        <div class="shop-total"><span>Estimated total</span><span>${money(list.total)}</span></div>`;
    }
    $("#shop-summary").innerHTML = `
      <p><strong>${list.items.length}</strong> items · <strong>${bought}</strong> bought</p>
      <p>Still to buy: <strong>${money(list.remaining)}</strong></p>
      <div class="btn-row" style="flex-direction:column">
        <button class="btn btn-primary" id="to-pantry" ${bought ? "" : "disabled"}>🧺 Move bought items to pantry</button>
        <button class="btn" id="clear-bought" ${bought ? "" : "disabled"}>Remove bought items</button>
        <button class="btn btn-ghost btn-danger" id="clear-all" ${list.items.length ? "" : "disabled"}>Clear whole list</button>
      </div>
      <p class="hint" style="margin-top:12px">Prices are rough Tashkent supermarket prices for a typical pack.</p>`;
    $("#to-pantry").onclick = () => action("moveToPantry");
    $("#clear-bought").onclick = () => action("clearChecked");
    $("#clear-all").onclick = () => openModal(`<h2>Clear the whole list?</h2><p class="muted">All ${list.items.length} items will be removed.</p>
      <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">Clear list</button></div>`, (m) => {
      $("#m-cancel", m).onclick = closeModal;
      $("#m-ok", m).onclick = () => { closeModal(); action("clear"); };
    });
  }

  async function action(name, data = {}) {
    try {
      const res = await api.post(`/api/shopping/${name}`, data);
      list = res.list;
      draw();
      if (res.message) toast(res.message, name === "moveToPantry" ? "success" : "");
      if (name === "moveToPantry") refreshBadges();
    } catch (err) { showError(err); }
  }

  attachAutocomplete($("#shop-name"));
  $("#shop-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const name = $("#shop-name").value.trim();
    if (!name) return;
    await action("add", { name });
    $("#shop-name").value = "";
  });
  $("#shop-items").addEventListener("change", (e) => {
    const cb = e.target.closest("[data-toggle]");
    if (cb) action("toggle", { name: cb.dataset.toggle });
  });
  $("#shop-items").addEventListener("click", (e) => {
    const b = e.target.closest("[data-del]");
    if (b) action("remove", { name: b.dataset.del });
  });
  $("#print-list").addEventListener("click", () => window.print());
  $("#copy").addEventListener("click", async () => {
    const text = `PantryPal shopping list\n\n${list.items.map((i) => `${i.checked ? "[x]" : "[ ]"} ${i.label || i.name}`).join("\n")}\n\nEstimated total: ${money(list.total)}`;
    try { await navigator.clipboard.writeText(text); toast("Copied to clipboard", "success"); }
    catch { toast("Could not copy. Try Print instead.", "error"); }
  });
  draw();
}

// ======================================================================
// Page: Favorites
// ======================================================================
async function pageFavorites() {
  const data = await api.get("/api/favorites");
  main.innerHTML = `
    <div class="page-head"><div><h1>Favorites</h1><p>Recipes you saved. They stay here between sessions (saved in <code>data/favorites.txt</code>).</p></div></div>
    ${data.recipes.length ? `<div class="grid">${data.recipes.map(recipeCard).join("")}</div>`
      : emptyState("♡", "No favorites yet", "Tap the heart on any recipe to keep it here.", `<a class="btn btn-primary" href="#/recipes">Find recipes</a>`)}`;
}

// ======================================================================
// Page: My kitchen (stats + history)
// ======================================================================
async function pageStats() {
  const data = await api.get("/api/history");
  const s = data.stats;
  const max = Math.max(1, ...s.last7Days.map((d) => d.count));
  const dayName = (date) => new Date(`${date}T12:00:00`).toLocaleDateString(LANG === "en" ? "en-US" : LANG, { weekday: "short" });

  main.innerHTML = `
    <div class="page-head"><div><h1>My kitchen</h1><p>Your cooking history and what it adds up to.</p></div></div>
    <div class="stat-cards" style="margin-top:0">
      <div class="stat-card"><div class="num">${s.totalCooked}</div><div class="label">meals cooked (${s.cookedThisWeek} this week)</div></div>
      <div class="stat-card"><div class="num" style="color:var(--green)">${money(s.estimatedSavings).replace(" so'm", "")}</div><div class="label">so'm saved vs. delivery (est.)</div></div>
      <div class="stat-card"><div class="num" style="color:var(--amber)">${s.rescuedItems}</div><div class="label">items rescued before expiring</div></div>
      <div class="stat-card"><div class="num">🔥 ${s.streakDays}</div><div class="label">day cooking streak</div></div>
    </div>
    <div class="two-col section" style="grid-template-columns:minmax(0,1fr) minmax(0,1fr)">
      <section class="card">
        <h3>Last 7 days</h3>
        <div class="bars" role="img" aria-label="Meals cooked per day over the last 7 days">
          ${s.last7Days.map((d) => `<div class="bar"><span class="val">${d.count || ""}</span><span class="fill ${d.count ? "" : "zero"}" style="height:${(d.count / max) * 120}px"></span><span class="lbl">${dayName(d.date)}</span></div>`).join("")}
        </div>
        <p class="muted small" style="margin-top:14px">${s.topRecipe ? `Most cooked: <strong>${esc(s.topRecipe)}</strong> (${s.topRecipeCount}×). ` : ""}${s.distinctRecipes} different recipes tried.
        Savings assume about 35,000 so'm difference between a delivery meal and a home-cooked portion.</p>
      </section>
      <section class="card">
        <h3>History</h3>
        ${data.entries.length ? `<ul class="history-list">${data.entries.slice(0, 30).map((e) => `
          <li><span class="ic">${esc(e.icon)}</span>
            <div style="flex:1">${e.exists ? `<a href="#/recipe/${encodeURIComponent(e.recipeId)}">${esc(e.name)}</a>` : esc(e.name)}
            <div class="small muted">${esc(e.date)}${e.rescued ? ` · rescued ${plural(e.rescued, "item")}` : ""}</div></div></li>`).join("")}</ul>`
          : `<p class="muted">Nothing yet. After cooking, tap “I cooked this” on the recipe page.</p>`}
      </section>
    </div>`;
}

// ======================================================================
// Page: Add your own recipe
// ======================================================================
const ICON_CHOICES = ["🍽️", "🍳", "🥗", "🍲", "🍝", "🍜", "🍛", "🥘", "🍚", "🥪", "🌯", "🍔", "🥞", "🍰", "🥤", "🍗", "🥔", "🥕"];

// Used for new recipes (#/new) and for editing (#/edit/<id>): authors edit their own recipes,
// staff with "edit recipes" edit every recipe, staff with "edit media" also upload photos and step videos.
async function pageNewRecipe(editId) {
  let data = null;
  if (editId) {
    data = await api.get("/api/recipe", { id: editId, lang: "en" });
    if (!data.canEdit && !data.canEditMedia) {
      main.innerHTML = emptyState("🔒", "You cannot edit this recipe", "Only its author and the site staff can change it.", `<a class="btn" href="#/recipe/${encodeURIComponent(editId)}">Back to the recipe</a>`);
      return;
    }
  }
  const r = data ? data.recipe : null;
  const textOnly = data && !data.canEdit; // media rights only
  let icon = r ? r.icon : ICON_CHOICES[0];
  const icons = ICON_CHOICES.includes(icon) ? ICON_CHOICES : [icon, ...ICON_CHOICES];
  const equipment = r ? r.equipment : ["stove"];

  main.innerHTML = `
    ${r ? `<p><a href="#/recipe/${encodeURIComponent(r.id)}">← Back to the recipe</a>${state.me.staffMode ? ` · <a href="#/admin/recipes">All recipes</a>` : ""}</p>` : ""}
    <div class="page-head"><div><h1>${r ? `Edit “${esc(r.name)}”` : "Add your own recipe"}</h1>
      <p>${r ? (r.userCreated ? `Shared by ${r.mine ? "you" : `@${esc(r.author)}`}.` : "Built-in recipe: your changes are saved in <code>recipe_edits.txt</code>, <code>recipes.txt</code> stays as shipped.") + (data.edited ? " This recipe was edited before." : "")
        : "Your recipe is checked by the C++ program and shared with everyone. It then appears in matching like every other recipe."}</p></div></div>
    ${textOnly ? "" : `<form id="recipe-form" class="two-col" novalidate>
      <div>
        <div id="form-errors"></div>
        <section class="card">
          <label class="field"><span>Recipe name *</span><input type="text" name="name" maxlength="80" required placeholder="e.g. Grandma's Potato Soup" value="${esc(r ? r.name : "")}"></label>
          <label class="field"><span>Short description</span><input type="text" name="description" maxlength="300" placeholder="One sentence that makes people want to cook it" value="${esc(r ? r.description : "")}"></label>
          <div class="form-row">
            <label class="field"><span>Time (minutes) *</span><input type="number" name="minutes" min="1" max="1440" value="${r ? r.minutes : 20}" required></label>
            <label class="field"><span>Servings *</span><input type="number" name="servings" min="1" max="50" value="${r ? r.servings : 2}" required></label>
            <label class="field"><span>Difficulty</span><select name="difficulty">${["Easy", "Medium", "Hard"].map((d) => `<option ${r && r.difficulty === d ? "selected" : ""}>${d}</option>`).join("")}</select></label>
          </div>
          <label class="field"><span>YouTube video of the whole dish (optional)</span><input type="text" inputmode="url" name="video" maxlength="200" placeholder="https://www.youtube.com/watch?v=…" value="${esc(r ? r.video : "")}"></label>
        </section>
        <section class="card" style="margin-top:16px">
          <h3>Ingredients *</h3>
          <div class="row-editor" id="ing-rows"></div>
          <button type="button" class="btn btn-sm" id="add-ing" style="margin-top:10px">＋ Ingredient</button>
          <p class="hint">Use names from the ingredient list (autocomplete helps). Tick “optional” for nice-to-have items.</p>
        </section>
        <section class="card" style="margin-top:16px">
          <h3>Steps *</h3>
          <div class="row-editor" id="step-rows"></div>
          <button type="button" class="btn btn-sm" id="add-step" style="margin-top:10px">＋ Step</button>
          <p class="hint">Keep each step short. Add a timer for steps that need waiting: 5 = 5 minutes, 45s = 45 seconds, 1:30 = 1 min 30 s. The timer must match the step text.</p>
        </section>
      </div>
      <aside class="card sticky">
        <h3>Details</h3>
        <div class="field"><span style="display:block;font-weight:600;font-size:.9rem;margin-bottom:6px">Icon</span><div class="icon-pick" id="icon-pick">
          ${icons.map((i) => `<button type="button" data-icon="${esc(i)}" class="${i === icon ? "on" : ""}" aria-label="Icon ${esc(i)}">${esc(i)}</button>`).join("")}</div></div>
        <label class="field"><span>Cuisine</span><input type="text" name="cuisine" maxlength="30" placeholder="Uzbek, Italian, Homemade…" value="${esc(r ? r.cuisine : "")}"></label>
        <label class="field"><span>Tags</span><input type="text" name="tags" maxlength="120" placeholder="breakfast, quick, cheap" value="${esc(r ? r.tags.join(", ") : "")}"></label>
        <div class="field"><span style="display:block;font-weight:600;font-size:.9rem;margin-bottom:6px">Equipment needed</span>
          ${EQUIPMENT.map((e) => `<label class="checkline"><input type="checkbox" name="equipment" value="${e.id}" ${equipment.includes(e.id) ? "checked" : ""}> ${e.icon} ${e.label}</label>`).join("")}
          <label class="checkline"><input type="checkbox" name="equipment" value="none" ${equipment.includes("none") ? "checked" : ""}> 🥣 No cooking</label>
        </div>
        <button class="btn btn-primary btn-lg" type="submit" style="width:100%">${r ? "Save changes" : "Save recipe"}</button>
      </aside>
    </form>`}
    ${data && data.canEditMedia ? mediaManager(data) : ""}`;

  if (data && data.canEditMedia) attachMediaManager($("#media-card"), r.id, () => render());
  if (textOnly) return;

  const ingRows = $("#ing-rows");
  const stepRows = $("#step-rows");

  function addIngRow(name = "", amount = "", optional = false) {
    const row = document.createElement("div");
    row.className = "row";
    row.innerHTML = `
      <div class="add-box"><input type="text" class="ing-name-in" placeholder="Ingredient" value="${esc(name)}" aria-label="Ingredient name" maxlength="60"></div>
      <input type="text" class="ing-amount-in" placeholder="Amount" value="${esc(amount)}" aria-label="Amount" maxlength="40">
      <label class="checkline small opt-label"><input type="checkbox" class="ing-opt-in" ${optional ? "checked" : ""}> optional</label>
      <button type="button" class="btn btn-sm btn-ghost" aria-label="Remove ingredient">✕</button>`;
    $("button", row).onclick = () => row.remove();
    ingRows.appendChild(row);
    attachAutocomplete($(".ing-name-in", row));
  }
  function renumber() { $$(".row.step .n", stepRows).forEach((n, i) => { n.textContent = i + 1; }); }
  function addStepRow(text = "", timer = "") {
    const row = document.createElement("div");
    row.className = "row step";
    row.innerHTML = `
      <span class="n"></span>
      <textarea class="step-text-in" rows="2" placeholder="Describe this step" aria-label="Step text" maxlength="400">${esc(text)}</textarea>
      <input type="text" class="step-timer-in timer-in" maxlength="6" placeholder="⏱ 5 / 45s" value="${esc(timer)}" aria-label="Timer: minutes (5), seconds (45s) or m:ss">
      <button type="button" class="btn btn-sm btn-ghost" aria-label="Remove step">✕</button>`;
    $("button", row).onclick = () => { row.remove(); renumber(); };
    stepRows.appendChild(row);
    renumber();
  }
  if (data) {
    data.ingredients.forEach((i) => addIngRow(i.name, i.amount, i.optional));
    data.steps.forEach((s) => addStepRow(s.text, timerField(s.timerSeconds)));
  } else {
    addIngRow(); addIngRow(); addIngRow();
    addStepRow(); addStepRow();
  }
  $("#add-ing").onclick = () => addIngRow();
  $("#add-step").onclick = () => addStepRow();
  $("#icon-pick").addEventListener("click", (e) => {
    const b = e.target.closest("[data-icon]");
    if (!b) return;
    icon = b.dataset.icon;
    $$("[data-icon]").forEach((x) => x.classList.toggle("on", x === b));
  });

  $("#recipe-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const f = e.target;
    const ingredients = $$(".row", ingRows).map((row) => {
      const name = $(".ing-name-in", row).value.trim().replace(/\|/g, " ");
      if (!name) return "";
      const amount = $(".ing-amount-in", row).value.trim().replace(/\|/g, "/");
      return `${$(".ing-opt-in", row).checked ? "?" : ""}${name}${amount ? ` | ${amount}` : ""}`;
    }).filter(Boolean);
    const steps = $$(".row.step", stepRows).map((row) => {
      const text = $(".step-text-in", row).value.trim().replace(/\s*\n\s*/g, " ").replace(/\|/g, "/");
      if (!text) return "";
      const timer = $(".step-timer-in", row).value.trim();
      return timer && timer !== "0" ? `${text} | ${timer}` : text;
    }).filter(Boolean);

    // Quick checks in the browser; the C++ server checks everything again.
    const problems = [];
    if (!f.name.value.trim()) problems.push("Give your recipe a name.");
    if (!ingredients.length) problems.push("Add at least one ingredient.");
    if (!steps.length) problems.push("Add at least one step.");
    const equipmentChosen = $$('input[name="equipment"]:checked', f).map((c) => c.value);
    if (!equipmentChosen.length) problems.push("Choose the equipment needed (or “No cooking”).");
    if (problems.length) return showFormErrors(problems);

    const fields = {
      name: f.name.value, description: f.description.value, minutes: f.minutes.value, servings: f.servings.value,
      difficulty: f.difficulty.value, cuisine: f.cuisine.value, tags: f.tags.value, icon, video: f.video.value,
      equipment: equipmentChosen.join(","), ingredients: ingredients.join("\n"), steps: steps.join("\n"),
    };
    try {
      const res = r ? await api.post("/api/recipes/update", { ...fields, id: r.id }) : await api.post("/api/recipes/create", fields);
      toast(r ? "Changes saved" : "Recipe saved! 🎉", "success");
      location.hash = `#/recipe/${encodeURIComponent(res.id)}`;
    } catch (err) {
      showFormErrors(err.data && err.data.errors ? err.data.errors : [err.message]);
    }
  });

  function showFormErrors(list) {
    $("#form-errors").innerHTML = `<div class="errors" role="alert"><strong>Please fix the following:</strong><ul>${list.map((p) => `<li>${esc(p)}</li>`).join("")}</ul></div>`;
    $("#form-errors").scrollIntoView({ behavior: "smooth", block: "center" });
  }
}

// ======================================================================
// Accounts: log in, sign up, user / staff mode.
// The C++ server checks every permission; this code only hides what the person cannot use.
// ======================================================================
const ROLE_LABEL = { owner: "👑 Owner", moderator: "🛡️ Moderator", user: "👤 User" };
const can = (perm) => !!(state.me && state.me.staffMode && state.me.permissions.includes(perm));
const isOwner = () => !!(state.me && state.me.role === "owner");

function applyMe(me) {
  state.me = me && me.loggedIn ? me.user : null;
  if (me && me.site) state.site = me.site;
  document.body.classList.toggle("logged-out", !state.me);
  document.body.classList.toggle("staff-mode", !!(state.me && state.me.staffMode));
  const adminLink = $("#nav-admin");
  if (adminLink) adminLink.hidden = !(state.me && state.me.staffMode);
  renderUserArea();
  renderAnnouncement();
}

function renderAnnouncement() {
  const bar = $("#announcement");
  const text = state.site && state.site.announcement;
  let dismissed = "";
  try { dismissed = sessionStorage.getItem("pp-ann-closed") || ""; } catch { /* ignore */ }
  bar.hidden = !text || !state.me || dismissed === text;
  bar.innerHTML = text ? `<span aria-hidden="true">📣</span><span class="ann-text">${esc(text)}</span>
    <button class="btn btn-sm btn-ghost" id="ann-close" aria-label="Hide announcement">✕</button>` : "";
  const close = $("#ann-close");
  if (close) close.onclick = () => {
    try { sessionStorage.setItem("pp-ann-closed", text); } catch { /* ignore */ }
    bar.hidden = true;
  };
}

// True when the account page should show a red dot: no email yet, or the link in the email was not clicked.
const needsEmailAction = (me) => !!me && !!me.email && !me.emailVerified;

function renderUserArea() {
  const area = $("#user-area");
  const me = state.me;
  if (!me) {
    area.innerHTML = currentRoute.name === "login" ? "" : `<a class="btn btn-sm btn-primary" href="#/login">${t("Log in")}</a>`;
    return;
  }
  const staffWord = me.role === "owner" ? t("Owner") : t("Moderator");
  const dot = needsEmailAction(me) ? `<span class="alert-dot" aria-hidden="true"></span>` : "";
  area.innerHTML = `
    <div class="user-menu">
      <button type="button" class="avatar" id="avatar-btn" aria-haspopup="true" aria-expanded="false" title="${esc(me.displayName)}">${esc((me.displayName || me.username).charAt(0).toUpperCase())}${dot}</button>
      <div class="menu" id="user-menu" hidden>
        <div class="menu-head"><strong>${esc(me.displayName)}</strong><span class="muted small">@${esc(me.username)} · ${ROLE_LABEL[me.role]}</span></div>
        ${me.isStaff ? `<div class="mode-switch" role="group" aria-label="Choose mode">
            <button type="button" data-mode="0" class="${me.staffMode ? "" : "on"}" title="Use PantryPal like a normal user">👤 ${t("User")}</button>
            <button type="button" data-mode="1" class="${me.staffMode ? "on" : ""}" title="Show the admin tools">${me.role === "owner" ? "👑" : "🛡️"} ${staffWord}</button>
          </div>` : ""}
        <a href="#/account">⚙️ ${t("My account")}${needsEmailAction(me) ? ` <span class="pill red">${t(me.email ? "Verify email" : "Add email")}</span>` : ""}</a>
        <a href="#/stats">📊 ${t("My kitchen")}</a>
        <a href="#/new">＋ ${t("Add a recipe")}</a>
        ${me.staffMode ? `<a href="#/admin">🛠 ${t("Admin panel")}</a>` : ""}
        <button type="button" id="logout-btn">↩ ${t("Log out")}</button>
      </div>
    </div>`;
  $$("[data-mode]", area).forEach((b) => b.addEventListener("click", () => setStaffMode(b.dataset.mode === "1")));
  const btn = $("#avatar-btn"), menu = $("#user-menu");
  btn.addEventListener("click", (e) => {
    e.stopPropagation();
    menu.hidden = !menu.hidden;
    btn.setAttribute("aria-expanded", String(!menu.hidden));
  });
  menu.addEventListener("click", (e) => { if (e.target.closest("a")) menu.hidden = true; });
  $("#logout-btn").addEventListener("click", logout);
}
document.addEventListener("click", (e) => {
  const menu = $("#user-menu");
  if (menu && !menu.hidden && !e.target.closest(".user-menu")) menu.hidden = true;
});

async function setStaffMode(on) {
  try {
    applyMe(await api.post("/api/auth/mode", { staff: on ? "1" : "0" }));
    toast(on ? `${state.me.role === "owner" ? "Owner" : "Moderator"} mode: admin tools are on` : "User mode: PantryPal looks like it does for everyone");
    if (!on && ["admin", "adminuser"].includes(currentRoute.name)) location.hash = "#/";
    else render();
  } catch (err) { showError(err); }
}

async function logout() {
  try { await api.post("/api/auth/logout"); } catch { /* ignore */ }
  applyMe(null);
  toast("You are logged out.");
  location.hash = "#/login";
  render();
}

// After logging in: load the shared data, then show the page the person wanted.
async function afterLogin(me, message) {
  applyMe(me);
  if (message) toast(message, "success");
  if (state.me.mustChangePassword) { location.hash = "#/password"; return render(); }
  // If the visitor clicked elsewhere meanwhile, the next page draw loads the shared data instead.
  try { await loadBootstrap(); } catch (err) { if (!(err instanceof StaleError)) throw err; }
  refreshBadges();
  const wanted = state.afterLogin || "#/";
  state.afterLogin = null;
  if (location.hash === wanted) render(); else location.hash = wanted;
}

// A password box with a "Show" button, so people can check what they typed.
const pwInput = (name, autocomplete) => `<span class="pw-wrap"><input type="password" name="${name}" maxlength="128" autocomplete="${autocomplete}" required><button type="button" class="pw-toggle" aria-label="${t("Show password")}" aria-pressed="false">${t("Show")}</button></span>`;
// One click handler for every Show/Hide button on every page (pages are re-rendered often).
document.addEventListener("click", (e) => {
  const b = e.target.closest(".pw-toggle");
  if (!b) return;
  const input = b.previousElementSibling;
  const show = input.type === "password";
  input.type = show ? "text" : "password";
  b.textContent = t(show ? "Hide" : "Show");
  b.setAttribute("aria-pressed", String(show));
  b.setAttribute("aria-label", t(show ? "Hide password" : "Show password"));
});

function authFormErrors(box, err) {
  box.innerHTML = `<div class="errors" role="alert">${esc(err.message)}</div>`;
}

async function pageLogin(mode) {
  if (state.me) { location.hash = "#/"; return; }
  const signup = mode === "signup";
  main.innerHTML = `
    <div class="auth-wrap">
      <section class="auth-intro">
        <div class="eyebrow">Cook with what you have</div>
        <h1>Your pantry, <span>your recipes,</span> your account.</h1>
        <p class="lead">Sign up to keep your own pantry, favorites, shopping list and cooking history. Rate recipes and share your own with everyone.</p>
        <ul class="auth-points">
          <li>🧺 Matches meals to the food you already have</li>
          <li>⏱ Step-by-step cooking with timers and videos</li>
          <li>🌍 English, Русский, O'zbekcha</li>
        </ul>
        <div class="guest-browse">
          <span class="muted">${t("Just looking?")}</span>
          <a class="btn btn-primary" href="#/recipes">${t("Browse recipes without an account")} →</a>
        </div>
      </section>
      <section class="card auth-card">
        <div class="segmented auth-tabs" role="tablist">
          <button type="button" role="tab" class="${signup ? "" : "on"}" data-go="#/login" aria-selected="${!signup}">Log in</button>
          <button type="button" role="tab" class="${signup ? "on" : ""}" data-go="#/login/signup" aria-selected="${signup}">Sign up</button>
        </div>
        <div id="auth-errors"></div>
        ${signup && state.site && !state.site.signupsOpen ? `<div class="errors">New sign-ups are closed at the moment.</div>` : ""}
        ${state.site && state.site.googleClientId ? `<a class="btn btn-lg google-btn" href="/api/auth/google/start">${GOOGLE_LOGO}<span>${t("Continue with Google")}</span></a><div class="or-line"><span>${t("or")}</span></div>` : ""}
        <form id="auth-form" novalidate>
          <label class="field"><span>${signup ? t("Username") : t("Username or email")}</span><input type="text" name="username" maxlength="${signup ? 20 : 100}" autocomplete="username" required autocapitalize="none" spellcheck="false" placeholder="${signup ? "letters, digits and _" : ""}"></label>
          <label class="field"><span>Password</span>${pwInput("password", signup ? "new-password" : "current-password")}</label>
          ${signup ? `<label class="field"><span>Repeat password</span>${pwInput("password2", "new-password")}</label>
            <p class="hint" style="margin-top:-6px;margin-bottom:12px">At least 8 characters with a letter and a digit.</p>` : ""}
          <label class="checkline small"><input type="checkbox" name="remember" checked> Keep me logged in for 30 days</label>
          <button class="btn btn-primary btn-lg" type="submit" style="width:100%;margin-top:12px">${signup ? "Create account" : "Log in"}</button>
        </form>
        <p class="small muted" style="margin:14px 0 0;text-align:center">${signup
          ? `Already have an account? <a href="#/login">Log in</a>`
          : `${t("New here?")} <a href="#/login/signup">${t("Create an account")}</a> · <a href="#/login" id="forgot-link">${t("Forgot your password?")}</a>`}</p>
      </section>
    </div>`;
  $$("[data-go]").forEach((b) => b.addEventListener("click", () => { location.hash = b.dataset.go; }));
  const form = $("#auth-form");
  form.username.focus();
  const forgot = $("#forgot-link");
  if (forgot) forgot.addEventListener("click", (e) => { e.preventDefault(); openForgotModal(form.username.value.trim()); });
  form.addEventListener("submit", async (e) => {
    e.preventDefault();
    const box = $("#auth-errors");
    const data = { username: form.username.value.trim(), password: form.password.value, remember: form.remember.checked ? "1" : "0" };
    if (!data.username || !data.password) return authFormErrors(box, new Error("Please fill in your username and password."));
    if (signup) {
      data.password2 = form.password2.value;
      if (data.password !== data.password2) return authFormErrors(box, new Error("The two passwords are not the same."));
    }
    const button = $("button[type=submit]", form);
    button.disabled = true;
    try {
      const res = await api.post(signup ? "/api/auth/signup" : "/api/auth/login", data);
      await afterLogin(res.me, res.message);
    } catch (err) {
      authFormErrors(box, err);
      button.disabled = false;
    }
  });
}

// "Continue with Google" is a normal link to /api/auth/google/start: the C++ server sends the browser to
// Google and checks the signed ticket Google sends back, so the button can look like the rest of the site.
const GOOGLE_LOGO = `<svg viewBox="0 0 48 48" aria-hidden="true"><path fill="#FFC107" d="M43.6 20.5H42V20H24v8h11.3C33.7 32.7 29.2 36 24 36c-6.6 0-12-5.4-12-12s5.4-12 12-12c3.1 0 5.8 1.2 7.9 3.1l5.7-5.7C34 6.1 29.3 4 24 4 12.9 4 4 12.9 4 24s8.9 20 20 20 20-8.9 20-20c0-1.3-.1-2.4-.4-3.5z"/><path fill="#FF3D00" d="M6.3 14.7l6.6 4.8C14.7 15.1 19 12 24 12c3.1 0 5.8 1.2 7.9 3.1l5.7-5.7C34 6.1 29.3 4 24 4 16.3 4 9.7 8.3 6.3 14.7z"/><path fill="#4CAF50" d="M24 44c5.2 0 9.9-2 13.4-5.2l-6.2-5.2C29.2 35.1 26.7 36 24 36c-5.2 0-9.6-3.3-11.3-8l-6.5 5C9.5 39.6 16.2 44 24 44z"/><path fill="#1976D2" d="M43.6 20.5H42V20H24v8h11.3c-.8 2.2-2.2 4.2-4.1 5.6l6.2 5.2C37 39.2 44 34 44 24c0-1.3-.1-2.4-.4-3.5z"/></svg>`;

// ======================================================================
// Page: Community recipes (ranked by the C++ server, see src/core/Community.cpp)
// ======================================================================
const COMMUNITY_SORTS = [
  ["foryou", "For you", "For you: well-liked recipes first, new recipes get a boost for about two weeks, and recipes you can already cook from your pantry move up."],
  ["top", "Top rated", "Top rated: likes, dislikes and star reviews together, counted so that 40 likes out of 45 beats 1 like out of 1."],
  ["new", "Newest", "Newest: the most recently shared recipes first."],
  ["discussed", "Most discussed", "Most discussed: recipes with the most comments first."],
];

async function pageCommunity(sortArg) {
  const sortInfo = COMMUNITY_SORTS.find(([key]) => key === sortArg) || COMMUNITY_SORTS[0];
  const sort = sortInfo[0];
  const data = await api.get("/api/community", { sort });
  main.innerHTML = `
    <div class="page-head community-hero"><div><h1>Community recipes</h1>
      <p>Recipes shared by PantryPal cooks. Like, review and comment to help the best ones rise.</p></div>
      ${state.me ? `<a class="btn btn-primary" href="#/new">＋ Share a recipe</a>` : `<a class="btn btn-primary" href="#/login/signup">Sign up to share a recipe</a>`}</div>
    <div class="segmented sort-tabs" role="tablist" aria-label="Order">
      ${COMMUNITY_SORTS.map(([key, label]) => `<button type="button" role="tab" class="${key === sort ? "on" : ""}" aria-selected="${key === sort}" data-sort="${key}">${label}</button>`).join("")}
    </div>
    <div class="toolbar"><input type="search" id="community-search" maxlength="60" placeholder="Search community recipes" aria-label="Search community recipes"></div>
    <p class="how-ranked">${sortInfo[2]}</p>
    <div id="community-grid"></div>`;
  const grid = $("#community-grid");
  const draw = (list) => {
    grid.innerHTML = list.recipes.length
      ? `<div class="grid">${list.recipes.map(recipeCard).join("")}</div>`
      : emptyState("👥", "No community recipes yet", "Be the first to share one! Your recipe appears here for everyone.",
        state.me ? `<a class="btn btn-primary" href="#/new">＋ Share a recipe</a>` : "");
  };
  draw(data);
  $$("[data-sort]").forEach((b) => b.addEventListener("click", () => { location.hash = `#/community/${b.dataset.sort}`; }));
  let timer = null;
  $("#community-search").addEventListener("input", (e) => {
    clearTimeout(timer);
    timer = setTimeout(async () => {
      try { draw(await api.get("/api/community", { sort, search: e.target.value })); }
      catch (err) { if (!(err instanceof StaleError)) showError(err); }
    }, 250);
  });
}

// "3 h ago" (the words come from i18n.js, so it works in all three languages).
function timeAgo(seconds) {
  const ago = Math.max(0, Math.round(Date.now() / 1000 - seconds));
  if (ago < 60) return t("just now");
  if (ago < 3600) return t("{0} min ago", Math.floor(ago / 60));
  if (ago < 86400) return t("{0} h ago", Math.floor(ago / 3600));
  if (ago < 30 * 86400) return t("{0} d ago", Math.floor(ago / 86400));
  return new Date(seconds * 1000).toISOString().slice(0, 10);
}

function commentHtml(c) {
  return `<li class="comment" data-comment="${c.id}">
    <div class="comment-head">
      <strong translate="no">${esc(c.authorName || c.author)}</strong>
      ${c.stars ? `<span class="stars-s" aria-label="${c.stars} stars">${"★".repeat(c.stars)}${"☆".repeat(5 - c.stars)}</span>` : ""}
      <span class="muted small">${esc(timeAgo(c.time))}</span>
      ${c.canDelete ? `<button type="button" class="btn btn-sm btn-ghost btn-danger del" data-del-comment="${c.id}" aria-label="Delete comment">🗑</button>` : ""}
    </div>
    <div class="comment-text" translate="no">${esc(c.text)}</div>
  </li>`;
}

// Likes, star reviews and comments under every recipe.
async function loadCommunityBox(r) {
  const box = $("#community-box");
  if (!box) return;
  let data;
  try {
    data = await api.get("/api/community/comments", { id: r.id });
  } catch (err) {
    if (!(err instanceof StaleError)) box.innerHTML = `<p class="muted">${esc(err.message)}</p>`;
    return;
  }
  let stars = 0;
  const draw = () => {
    box.innerHTML = `
      <h3>Likes and comments</h3>
      <div class="vote-row">
        <button type="button" class="btn vote-btn ${data.myVote === 1 ? "on" : ""}" data-vote="1" aria-pressed="${data.myVote === 1}" ${data.canVote ? "" : "disabled"} title="Like">👍 ${data.likes}</button>
        <button type="button" class="btn vote-btn down ${data.myVote === -1 ? "on" : ""}" data-vote="-1" aria-pressed="${data.myVote === -1}" ${data.canVote ? "" : "disabled"} title="Dislike">👎 ${data.dislikes}</button>
        ${!state.me ? `<span class="muted small"><a href="#/login">${t("Log in")}</a> · ${t("Log in to like, review and comment")}</span>`
          : !data.canVote ? `<span class="muted small">This is your recipe.</span>` : ""}
      </div>
      ${state.me ? `<form class="comment-form" id="comment-form" novalidate>
        <label class="field" style="margin:0"><span>Write a comment or review</span>
          <textarea name="text" maxlength="600" placeholder="How did it turn out? Any tips?"></textarea></label>
        <div class="row-end">
          ${data.canVote ? `<span class="star-pick" role="group" aria-label="Stars (optional)">${[1, 2, 3, 4, 5].map((n) =>
            `<button type="button" data-pick="${n}" class="${n <= stars ? "on" : ""}" aria-label="${n} star${n > 1 ? "s" : ""}">★</button>`).join("")}
            <span class="muted small" style="align-self:center;margin-left:6px">${stars ? "" : t("optional")}</span></span>` : "<span></span>"}
          <button class="btn btn-primary" type="submit">Post</button>
        </div>
      </form>` : ""}
      <ul class="comment-list">${data.comments.length ? data.comments.map(commentHtml).join("") : `<li class="muted">No comments yet. Be the first!</li>`}</ul>`;

    $$("[data-vote]", box).forEach((b) => b.addEventListener("click", async () => {
      const wanted = Number(b.dataset.vote);
      try {
        const res = await api.post("/api/community/vote", { id: r.id, value: data.myVote === wanted ? 0 : wanted });
        Object.assign(data, res);
        draw();
      } catch (err) { showError(err); }
    }));
    $$("[data-pick]", box).forEach((b) => b.addEventListener("click", () => {
      const n = Number(b.dataset.pick);
      stars = stars === n ? 0 : n; // clicking the same star again removes the stars
      const text = $("#comment-form textarea", box).value;
      draw();
      $("#comment-form textarea", box).value = text;
    }));
    const form = $("#comment-form", box);
    if (form) form.addEventListener("submit", async (e) => {
      e.preventDefault();
      const text = form.text.value.trim();
      if (!text) return toast(t("Please write a comment first."));
      const button = $("button[type=submit]", form);
      button.disabled = true;
      try {
        const res = await api.post("/api/community/comment", { id: r.id, text, stars });
        data.comments.unshift(res.comment);
        if (stars) {
          $$("#rate [data-stars]").forEach((x) => x.classList.toggle("on", Number(x.dataset.stars) <= res.myRating));
          const rateText = $("#rate-text");
          if (rateText) rateText.textContent = `${(res.ratingTenths / 10).toFixed(1)} from ${plural(res.ratingCount, "rating")} · you gave ${res.myRating}`;
        }
        stars = 0;
        draw();
        toast(t("Thanks for your comment!"), "success");
      } catch (err) {
        button.disabled = false;
        showError(err);
      }
    });
    $$("[data-del-comment]", box).forEach((b) => b.addEventListener("click", async () => {
      if (!confirm(t("Delete this comment?"))) return;
      try {
        await api.post("/api/community/comment/delete", { commentId: b.dataset.delComment });
        data.comments = data.comments.filter((c) => String(c.id) !== b.dataset.delComment);
        draw();
      } catch (err) { showError(err); }
    }));
  };
  draw();
}

function openForgotModal(prefill) {
  openModal(`<h2>${t("Forgot your password?")}</h2>
    <p class="muted">${t("Enter your email or username. If your email is verified, we send you a link to choose a new password.")}</p>
    <div id="fg-errors"></div>
    <label class="field"><span>${t("Username or email")}</span><input type="text" id="fg-who" maxlength="100" value="${esc(prefill || "")}" autocapitalize="none"></label>
    <p class="hint">${t("No verified email? Ask the site owner to reset your password.")}</p>
    <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">${t("Cancel")}</button><button class="btn btn-primary" id="m-ok">${t("Send link")}</button></div>`, (m) => {
    $("#m-cancel", m).onclick = closeModal;
    $("#m-ok", m).onclick = async () => {
      try {
        const res = await api.post("/api/auth/forgot", { who: $("#fg-who", m).value });
        closeModal();
        toast(res.message, "success");
      } catch (err) { authFormErrors($("#fg-errors", m), err); }
    };
  });
}

// The link from the "reset your password" email: #/reset/<username>.<expires>.<signature>
async function pageReset(arg) {
  const [u, x, tk] = String(arg || "").split(".");
  main.innerHTML = `
    <div class="auth-wrap single">
      <section class="card auth-card">
        <h2>${t("Choose a new password")}</h2>
        <p class="muted">${t("for")} <strong>@${esc(u || "")}</strong></p>
        <div id="pw-errors"></div>
        <form id="reset-form" novalidate>${passwordFields(false)}
          <button class="btn btn-primary btn-lg" type="submit" style="width:100%;margin-top:8px">${t("Save password")}</button></form>
      </section>
    </div>`;
  $("#reset-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const form = e.target;
    if (form.password.value !== form.password2.value) return authFormErrors($("#pw-errors"), new Error(t("The two new passwords are not the same.")));
    try {
      const res = await api.post("/api/auth/reset", { u, x, t: tk, password: form.password.value, password2: form.password2.value });
      history.replaceState(null, "", "#/");
      await afterLogin(res.me, res.message);
    } catch (err) { authFormErrors($("#pw-errors"), err); }
  });
}

// Pages the links in our emails lead to.
async function pageNotice(kind) {
  const notes = {
    "verified": ["✅", "Email address confirmed", "Thank you! We can now send you news about PantryPal."],
    "verify-failed": ["⚠️", "This link does not work", "It may be older than 3 days, or you changed your email since. Open My account to get a new link."],
    "unsubscribed": ["📭", "You are unsubscribed", "You will not get update emails anymore. You can turn them on again on the account page."],
    "unsubscribe-failed": ["⚠️", "This link does not work", "Log in and turn update emails off on the account page."],
    "google-failed": ["⚠️", "Google sign-in did not work", "Please try again, or log in with your username and password."],
  };
  const [icon, title, text] = notes[kind] || notes["verify-failed"];
  if (state.me && kind === "verified") { try { applyMe(await api.get("/api/auth/me")); } catch { /* ignore */ } }
  main.innerHTML = emptyState(icon, t(title), t(text),
    `<div class="btn-row" style="justify-content:center">${state.me ? `<a class="btn" href="#/account">${t("My account")}</a>` : `<a class="btn" href="#/login">${t("Log in")}</a>`}<a class="btn btn-primary" href="#/recipes">${t("Recipes")}</a></div>`);
}

function passwordFields(withCurrent) {
  return `${withCurrent ? `<label class="field"><span>Current password</span>${pwInput("current", "current-password")}</label>` : ""}
    <label class="field"><span>New password</span>${pwInput("password", "new-password")}</label>
    <label class="field"><span>Repeat new password</span>${pwInput("password2", "new-password")}</label>
    <p class="hint" style="margin-top:-6px">At least 8 characters with a letter and a digit.</p>`;
}

async function submitPassword(form, box) {
  if (form.password.value !== form.password2.value) return authFormErrors(box, new Error("The two new passwords are not the same."));
  try {
    const res = await api.post("/api/auth/password", { current: form.current ? form.current.value : "", password: form.password.value, password2: form.password2.value });
    form.reset();
    box.innerHTML = "";
    return res;
  } catch (err) { authFormErrors(box, err); return null; }
}

// Shown when the owner reset the password, or for the first owner login.
async function pagePassword() {
  if (!state.me) { location.hash = "#/login"; return; }
  main.innerHTML = `
    <div class="auth-wrap single">
      <section class="card auth-card">
        <h2>Choose a new password</h2>
        <p class="muted">${state.me.role === "owner" ? "This is the first login of the owner account." : "The site owner reset your password."} Please choose your own password to continue.</p>
        <div id="pw-errors"></div>
        <form id="pw-form" novalidate>${passwordFields(true)}
          <button class="btn btn-primary btn-lg" type="submit" style="width:100%;margin-top:8px">Save password</button></form>
      </section>
    </div>`;
  $("#pw-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const res = await submitPassword(e.target, $("#pw-errors"));
    if (res) await afterLogin(res.me, "Password saved.");
  });
}

async function pageAccount() {
  const me = state.me;
  main.innerHTML = `
    <div class="page-head"><div><h1>My account</h1><p>@${esc(me.username)} · ${t(ROLE_LABEL[me.role])} · ${t("member since")} ${esc(me.created)}</p></div></div>
    <div class="account-grid">
      <section class="card">
        <h3>Profile</h3>
        <form id="profile-form">
          <label class="field"><span>Full name (shown on the site)</span><input type="text" name="displayName" maxlength="40" value="${esc(me.displayName)}" required></label>
          <button class="btn btn-primary" type="submit">Save name</button>
        </form>
        ${me.isStaff ? `<h3 style="margin-top:24px">Your role</h3>
          <p class="muted small">${t("You are a {0}. Use the User / {1} switch in the menu behind your round picture (top right) to move between using PantryPal normally and the admin tools.", esc(t(me.role)), me.role === "owner" ? t("Owner") : t("Moderator"))}</p>
          <div class="chips">${me.permissions.map((p) => `<span class="pill primary">${esc(p.replace(/_/g, " "))}</span>`).join("")}</div>` : ""}
      </section>
      <section class="card ${needsEmailAction(me) ? "attention" : ""}" id="email-card">
        <h3>✉️ ${t("Email")} ${needsEmailAction(me) ? `<span class="alert-dot inline" aria-hidden="true"></span>` : ""}</h3>
        ${!me.email ? `<p class="small muted">${t("Optional. Add an email to get a password-reset link if you forget your password, and news about new recipes.")}</p>`
          : me.emailVerified ? `<p class="small">${esc(me.email)} <span class="pill green">✓ ${t("verified")}</span></p>`
          : `<p class="small">${esc(me.email)} <span class="pill red">${t("not verified")}</span></p>
             <p class="small muted">${t("We sent a link to this address. Open it to confirm the address (check the spam folder too).")}</p>
             <button class="btn btn-sm" id="resend">${t("Send the link again")}</button>`}
        <form id="email-form" class="form-row" style="margin-top:12px" novalidate>
          <input type="email" name="email" maxlength="100" placeholder="name@gmail.com" value="${esc(me.email)}" aria-label="Email address" autocapitalize="none">
          <button class="btn btn-primary shrink" type="submit">${me.email ? t("Change") : t("Save")}</button>
        </form>
        <label class="switch" style="margin-top:14px"><span>${t("Email me about new recipes and updates")}</span><input type="checkbox" id="newsletter" ${me.newsletter ? "checked" : ""}></label>
      </section>
      <section class="card">
        <h3>${me.hasPassword ? t("Change password") : t("Add a password")}</h3>
        ${me.hasPassword ? "" : `<p class="small muted">${t("You sign in with Google. Add a password to also log in with your username.")}</p>`}
        <div id="pw-errors"></div>
        <form id="pw-form" novalidate>${passwordFields(me.hasPassword)}<button class="btn btn-primary" type="submit">${me.hasPassword ? t("Change password") : t("Save password")}</button></form>
        <p class="hint">Changing your password logs you out on every other device.</p>
      </section>
      ${me.role !== "owner" ? `<section class="card danger-zone">
        <h3>Delete account</h3>
        <p class="muted small">Deletes your pantry, favorites, shopping list, history and ratings. Recipes you shared stay on the site. This cannot be undone.</p>
        <button class="btn btn-danger" id="delete-account">Delete my account…</button>
      </section>` : ""}
    </div>`;
  $("#profile-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    try { applyMe(await api.post("/api/auth/profile", { displayName: e.target.displayName.value })); toast("Name saved", "success"); }
    catch (err) { showError(err); }
  });
  $("#pw-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const res = await submitPassword(e.target, $("#pw-errors"));
    if (res) { applyMe(res.me); toast("Password changed", "success"); render(); }
  });
  $("#email-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    try {
      const res = await api.post("/api/auth/email", { email: e.target.email.value });
      applyMe(res.me);
      toast(res.message, "success");
      render();
    } catch (err) { showError(err); }
  });
  const resend = $("#resend");
  if (resend) resend.addEventListener("click", async () => {
    try { toast((await api.post("/api/auth/email/resend")).message, "success"); }
    catch (err) { showError(err); }
  });
  $("#newsletter").addEventListener("change", async (e) => {
    try {
      applyMe(await api.post("/api/auth/newsletter", { on: e.target.checked ? "1" : "0" }));
      toast(e.target.checked ? "You will get update emails." : "No more update emails.", "success");
    } catch (err) { showError(err); e.target.checked = !e.target.checked; }
  });
  const del = $("#delete-account");
  if (del) del.addEventListener("click", () => openModal(`
    <h2>Delete your account?</h2><p class="muted">${me.hasPassword ? t("Type your password to confirm. Everything you saved will be removed.") : t("Type your username to confirm. Everything you saved will be removed.")}</p>
    <div id="del-errors"></div>
    <label class="field"><span>${me.hasPassword ? t("Password") : t("Username")}</span><input type="${me.hasPassword ? "password" : "text"}" id="del-pw" autocomplete="off"></label>
    <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">Delete account</button></div>`, (m) => {
    $("#m-cancel", m).onclick = closeModal;
    $("#m-ok", m).onclick = async () => {
      try {
        await api.post("/api/auth/delete", { password: $("#del-pw", m).value });
        closeModal(); applyMe(null); toast("Your account was deleted."); location.hash = "#/login";
      } catch (err) { authFormErrors($("#del-errors", m), err); }
    };
  }));
}

// ======================================================================
// Admin panel (owner / moderators in staff mode)
// ======================================================================
const ADMIN_TABS = [
  { id: "overview", label: "📈 Overview", show: () => true },
  { id: "users", label: "👥 Users", show: () => can("view_users") },
  { id: "recipes", label: "🍳 Recipes & media", show: () => can("edit_recipes") || can("edit_media") || can("moderate_recipes") },
  { id: "ingredients", label: "🥕 Ingredients", show: () => can("edit_ingredients") },
  { id: "team", label: "🛡️ Moderators", show: () => isOwner() },
  { id: "site", label: "📣 Site", show: () => can("announce") || isOwner() },
  { id: "email", label: "✉️ Email users", show: () => can("send_email") },
  { id: "activity", label: "🧾 Activity log", show: () => isOwner() },
];

function adminShell(active, body) {
  return `
    <div class="page-head"><div><h1>${state.me.role === "owner" ? "Owner" : "Moderator"} panel</h1>
      <p>${t("Everything here is checked again by the C++ server. Switch to User mode in the menu behind your round picture to use PantryPal like everyone else.")}</p></div></div>
    <nav class="admin-tabs" aria-label="Admin sections">${ADMIN_TABS.filter((t) => t.show()).map((t) =>
      `<a href="#/admin/${t.id}" class="${t.id === active ? "on" : ""}">${t.label}</a>`).join("")}</nav>
    <div id="admin-body">${body}</div>`;
}

const stars = (tenths, count) => count
  ? `<span class="stars-static" title="${(tenths / 10).toFixed(1)} out of 5">★ ${(tenths / 10).toFixed(1)}</span> <span class="muted small">(${count})</span>`
  : `<span class="muted small">no ratings</span>`;

async function pageAdmin(tab) {
  if (!state.me || !state.me.staffMode) {
    main.innerHTML = emptyState("🔒", "Admin tools are off", "Switch to staff mode with the switch at the top of the page.");
    return;
  }
  const tabs = ADMIN_TABS.filter((t) => t.show());
  if (!tabs.find((t) => t.id === tab)) tab = "overview";
  main.innerHTML = adminShell(tab, `<div class="loading">Loading…</div>`);
  const body = $("#admin-body");
  const pages = { overview: adminOverview, users: adminUsers, recipes: adminRecipes, ingredients: adminIngredients, team: adminTeam, site: adminSite, email: adminEmail, activity: adminActivity };
  await pages[tab](body);
}

async function adminOverview(body) {
  const o = await api.get("/api/admin/overview");
  const card = (num, label, href) => `<a class="stat-card" ${href ? `href="${href}"` : ""}><div class="num">${num}</div><div class="label">${label}</div></a>`;
  body.innerHTML = `
    ${o.backup !== undefined ? `<section class="card ${o.backupOk ? "" : "attention"}" style="margin-bottom:18px">
      <h3>${o.backupOk ? "☁️ " + t("Cloud backup") : "⚠️ " + t("Cloud backup is not working")}</h3>
      <p class="small ${o.backupOk ? "muted" : ""}">${esc(o.backup)}</p>
      ${o.backupOk ? "" : `<p class="small">${t("Without the backup, accounts and pantries are lost whenever the free server restarts. Set PANTRYPAL_SYNC_REPO in Render (see README, section Deploy).")}</p>`}
      <p class="small muted" style="margin:0">✉️ ${esc(o.emailStatus)}</p>
    </section>` : ""}
    <div class="stat-cards">
      ${card(o.users, `accounts · ${o.newThisWeek} new this week`, can("view_users") ? "#/admin/users" : "")}
      ${card(o.activeThisWeek, "logged in this week")}
      ${card(o.recipes, `recipes · ${o.communityRecipes} from users, ${o.editedRecipes} edited`, "#/admin/recipes")}
      ${card(o.totalCooked, `meals cooked · ${o.ratings} ratings`)}
    </div>
    <div class="two-col even" style="margin-top:22px">
      <section class="card"><h3>⭐ Top rated</h3>${o.topRated.length ? `<ol class="rank">${o.topRated.map((r) =>
        `<li><a href="#/recipe/${encodeURIComponent(r.id)}">${esc(r.name)}</a> ${stars(r.ratingTenths, r.ratingCount)}</li>`).join("")}</ol>` : `<p class="muted">No ratings yet.</p>`}</section>
      <section class="card"><h3>🔥 Most cooked</h3>${o.mostCooked.length ? `<ol class="rank">${o.mostCooked.map((r) =>
        `<li><a href="#/recipe/${encodeURIComponent(r.id)}">${esc(r.name)}</a> <span class="muted small">${plural(r.count, "time")}</span></li>`).join("")}</ol>` : `<p class="muted">Nobody has cooked yet.</p>`}</section>
    </div>
    <section class="card" style="margin-top:22px">
      <h3>Your rights</h3>
      <div class="chips">${o.permissions.map((p) => `<span class="pill primary">${esc(p.replace(/_/g, " "))}</span>`).join("") || `<span class="muted">None. Ask the owner.</span>`}</div>
      <p class="small muted" style="margin:10px 0 0">${o.moderators} moderator(s) · ${o.banned} blocked account(s) · ${o.sessions} active login(s)</p>
    </section>`;
}

async function adminUsers(body) {
  const data = await api.get("/api/admin/users");
  let filter = "";
  function draw() {
    const q = filter.toLowerCase();
    const list = data.users.filter((u) => !q || u.username.includes(q) || u.displayName.toLowerCase().includes(q) || u.role.includes(q));
    $("#user-rows").innerHTML = list.map((u) => `
      <tr class="${u.banned ? "banned" : ""}">
        <td><a href="#/adminuser/${encodeURIComponent(u.username)}"><strong>${esc(u.displayName)}</strong></a><div class="muted small">@${esc(u.username)}</div></td>
        <td>${data.isOwner && u.role !== "owner"
          ? `<select data-role="${esc(u.username)}" aria-label="Role of ${esc(u.username)}"><option value="user" ${u.role === "user" ? "selected" : ""}>User</option><option value="moderator" ${u.role === "moderator" ? "selected" : ""}>Moderator</option></select>`
          : `<span class="pill ${u.role === "owner" ? "primary" : u.role === "moderator" ? "amber" : ""}">${ROLE_LABEL[u.role]}</span>`}
          ${u.banned ? ` <span class="pill red">blocked</span>` : ""}</td>
        <td class="small">${u.email ? `${esc(u.email)} ${u.emailVerified ? "✓" : `<span class="pill amber">${t("not verified")}</span>`}` : `<span class="muted">–</span>`}</td>
        <td class="nowrap">${esc(u.created)}</td><td class="nowrap">${esc(u.lastLogin || "–")}</td>
        <td>${u.pantry}</td><td>${u.favorites}</td><td>${u.cooked}</td><td>${u.recipes}</td>
        <td class="nowrap">${u.role !== "owner" && u.username !== state.me.username && data.canBan && (data.isOwner || u.role === "user")
          ? `<button class="btn btn-sm" data-ban="${esc(u.username)}" data-banned="${u.banned ? "0" : "1"}">${u.banned ? "Unblock" : "Block"}</button>` : ""}</td>
      </tr>`).join("") || `<tr><td colspan="10" class="muted">No users match.</td></tr>`;
  }
  body.innerHTML = `
    <div class="toolbar">
      <input type="search" id="user-search" placeholder="Search name, username or role…" aria-label="Search users">
      ${data.isOwner ? `<a class="btn" href="/api/admin/users.csv" download>⬇ Download CSV</a>` : ""}
    </div>
    <div class="card table-wrap" style="padding:6px 8px"><table class="table">
      <thead><tr><th>User</th><th>Role</th><th>Email</th><th>Joined</th><th>Last login</th><th>Pantry</th><th>Fav.</th><th>Cooked</th><th>Recipes</th><th></th></tr></thead>
      <tbody id="user-rows"></tbody></table></div>
    <p class="hint">${plural(data.users.length, "account")}. Click a name to see that person's pantry, favorites and history.</p>`;
  draw();
  $("#user-search").addEventListener("input", (e) => { filter = e.target.value.trim(); draw(); });
  body.addEventListener("change", async (e) => {
    const sel = e.target.closest("[data-role]");
    if (!sel) return;
    try { toast((await api.post("/api/admin/role", { username: sel.dataset.role, role: sel.value })).message, "success"); }
    catch (err) { showError(err); }
    render();
  });
  body.addEventListener("click", async (e) => {
    const b = e.target.closest("[data-ban]");
    if (!b) return;
    try { toast((await api.post("/api/admin/ban", { username: b.dataset.ban, banned: b.dataset.banned })).message, "success"); render(); }
    catch (err) { showError(err); }
  });
}

async function pageAdminUser(username) {
  if (!can("view_users")) { location.hash = "#/admin"; return; }
  const u = await api.get("/api/admin/user", { username });
  main.innerHTML = adminShell("users", `
    <p><a href="#/admin/users">← All users</a></p>
    <section class="card user-head">
      <div class="avatar big" aria-hidden="true">${esc(u.displayName.charAt(0).toUpperCase())}</div>
      <div style="flex:1;min-width:200px"><h2 style="margin:0">${esc(u.displayName)}</h2>
        <div class="muted">@${esc(u.username)} · ${ROLE_LABEL[u.role]} · joined ${esc(u.created)} · last login ${esc(u.lastLogin || "never")}
        ${u.banned ? ` · <span class="pill red">blocked</span>` : ""}${u.mustChangePassword ? ` · <span class="pill amber">must change password</span>` : ""}</div></div>
      ${isOwner() && u.role !== "owner" ? `<div class="btn-row">
        <button class="btn" id="reset-pw">🔑 Reset password</button>
        <button class="btn btn-danger" id="delete-user">🗑 Delete account</button></div>` : ""}
    </section>
    <div class="two-col even" style="margin-top:18px">
      <section class="card"><h3>🧺 Pantry (${u.pantry.length})</h3>${u.pantry.length ? `<div class="chips">${u.pantry.map((p) =>
        `<span class="chip">${esc(p.name)}${p.expiry ? ` <span class="muted small">until ${esc(p.expiry)}</span>` : ""}</span>`).join("")}</div>` : `<p class="muted">Empty.</p>`}
        <p class="small muted" style="margin:12px 0 0">${plural(u.shopping, "item")} on the shopping list.</p></section>
      <section class="card"><h3>♥ Favorites (${u.favorites.length})</h3>${u.favorites.length ? `<ul class="plain">${u.favorites.map((f) =>
        `<li><a href="#/recipe/${encodeURIComponent(f.id)}">${esc(f.name)}</a></li>`).join("")}</ul>` : `<p class="muted">None.</p>`}</section>
      <section class="card"><h3>👩‍🍳 Cooked (${u.cookedTotal})</h3>${u.history.length ? `<ul class="plain">${u.history.map((h) =>
        `<li>${esc(h.name)} <span class="muted small">${esc(h.date)}</span></li>`).join("")}</ul>` : `<p class="muted">Nothing yet.</p>`}</section>
      <section class="card"><h3>📝 Recipes shared (${u.recipes.length})</h3>${u.recipes.length ? `<ul class="plain">${u.recipes.map((r) =>
        `<li><a href="#/recipe/${encodeURIComponent(r.id)}">${esc(r.name)}</a></li>`).join("")}</ul>` : `<p class="muted">None.</p>`}</section>
    </div>`);
  const reset = $("#reset-pw");
  if (reset) reset.addEventListener("click", () => openModal(`
    <h2>Reset ${esc(u.displayName)}'s password?</h2><p class="muted">They are logged out and get a temporary password, which they must change at their next login.</p>
    <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">Reset password</button></div>`, (m) => {
    $("#m-cancel", m).onclick = closeModal;
    $("#m-ok", m).onclick = async () => {
      try {
        const res = await api.post("/api/admin/resetPassword", { username: u.username });
        m.innerHTML = `<h2>Temporary password</h2><p class="muted">${esc(res.message)}</p>
          <p class="temp-pw"><code>${esc(res.password)}</code></p>
          <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-copy">Copy</button><button class="btn btn-primary" id="m-done">Done</button></div>`;
        $("#m-copy", m).onclick = () => navigator.clipboard && navigator.clipboard.writeText(res.password).then(() => toast("Copied"));
        $("#m-done", m).onclick = () => { closeModal(); render(); };
      } catch (err) { showError(err); }
    };
  }));
  const del = $("#delete-user");
  if (del) del.addEventListener("click", () => openModal(`
    <h2>Delete @${esc(u.username)}?</h2><p class="muted">Their pantry, favorites, shopping list, history and ratings are removed for good. Recipes they shared stay.</p>
    <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">Delete account</button></div>`, (m) => {
    $("#m-cancel", m).onclick = closeModal;
    $("#m-ok", m).onclick = async () => {
      try { toast((await api.post("/api/admin/deleteUser", { username: u.username })).message); closeModal(); location.hash = "#/admin/users"; }
      catch (err) { showError(err); }
    };
  }));
}

async function adminRecipes(body) {
  const data = await api.get("/api/admin/recipes");
  let filter = "", only = "all";
  function draw() {
    const q = filter.toLowerCase();
    const list = data.recipes.filter((r) => (!q || r.name.toLowerCase().includes(q) || r.id.includes(q) || r.author.includes(q)) &&
      (only === "all" || (only === "community" && r.userCreated) || (only === "edited" && r.edited) ||
       (only === "public" && !r.hidden) || (only === "hidden" && r.hidden) ||
       (only === "nophoto" && !r.photo) || (only === "noyoutube" && !r.youtube)));
    $("#recipe-rows").innerHTML = list.map((r) => `
      <tr>
        <td class="thumb-cell">${r.photo ? `<img src="${esc(r.photo)}" alt="" loading="lazy">` : `<span class="thumb-icon">${esc(r.icon)}</span>`}</td>
        <td><a href="#/recipe/${encodeURIComponent(r.id)}"><strong>${esc(r.name)}</strong></a><div class="muted small">${esc(r.id)}</div></td>
        <td>${r.userCreated ? `<span class="pill">by @${esc(r.author || "?")}</span>` : `<span class="pill green">built-in</span>`}${r.edited ? ` <span class="pill amber">edited</span>` : ""}${r.hidden ? ` <span class="pill hidden-pill">🙈 ${t("Hidden")}</span>` : ""}</td>
        <td>${r.youtube ? `<a href="${esc(r.youtube)}" target="_blank" rel="noopener noreferrer">▶ YouTube</a>` : `<span class="muted small">none</span>`}</td>
        <td>${r.stepVideos}/${r.steps}</td>
        <td>${stars(r.ratingTenths, r.ratingCount)}</td>
        <td class="nowrap">${data.canEdit || data.canMedia ? `<a class="btn btn-sm" href="#/edit/${encodeURIComponent(r.id)}">✏️ Edit</a>` : ""}
          ${data.canDelete ? `<button class="btn btn-sm" data-hide="${esc(r.id)}" data-hidden="${r.hidden ? "0" : "1"}" title="${t(r.hidden ? "Show to everyone" : "Hide")}">${r.hidden ? `👁 ${t("Show")}` : `🙈 ${t("Hide")}`}</button>
          <button class="btn btn-sm btn-danger" data-del="${esc(r.id)}" data-name="${esc(r.name)}">🗑</button>` : ""}</td>
      </tr>`).join("") || `<tr><td colspan="7" class="muted">No recipes match.</td></tr>`;
  }
  body.innerHTML = `
    <div class="toolbar">
      <input type="search" id="recipe-search" placeholder="Search recipes…" aria-label="Search recipes">
      <select id="recipe-filter" aria-label="Filter recipes">
        <option value="all">All recipes</option><option value="public">Public</option><option value="hidden">Hidden</option><option value="community">Added by users</option><option value="edited">Edited</option>
        <option value="nophoto">Without photo</option><option value="noyoutube">Without YouTube link</option></select>
    </div>
    <div class="card table-wrap" style="padding:6px 8px"><table class="table">
      <thead><tr><th></th><th>Recipe</th><th>Source</th><th>Video</th><th>Step clips</th><th>Rating</th><th></th></tr></thead>
      <tbody id="recipe-rows"></tbody></table></div>
    <p class="hint">${t("{0} public, {1} hidden.", data.recipes.filter((r) => !r.hidden).length, data.recipes.filter((r) => r.hidden).length)} Edit a recipe to change its text, steps, timers and YouTube link${data.canMedia ? ", or to upload a dish photo and step videos" : ""}.${data.canDelete ? " " + t("Hidden recipes stay with all their ratings, edits and media; only staff can see them.") : ""}</p>
    ${data.deleted.length ? `<section class="card" style="margin-top:16px"><h2>${t("Deleted built-in recipes")}</h2>
      <p class="muted small">${t("Restoring brings the shipped recipe back with its photos and videos. Its old ratings and comments are gone")}.</p>
      <ul class="plain">${data.deleted.map((d) => `<li style="display:flex;gap:10px;align-items:center;margin:6px 0">
        <span style="flex:1"><strong>${esc(d.name || d.id)}</strong> <span class="muted small">${esc(d.id)}</span></span>
        <button class="btn btn-sm" data-restore="${esc(d.id)}">↩ ${t("Restore")}</button></li>`).join("")}</ul></section>` : ""}`;
  draw();
  $("#recipe-search").addEventListener("input", (e) => { filter = e.target.value.trim(); draw(); });
  $("#recipe-filter").addEventListener("change", (e) => { only = e.target.value; draw(); });
  body.addEventListener("click", (e) => {
    const b = e.target.closest("[data-del]");
    if (b) confirmDeleteRecipe(b.dataset.del, b.dataset.name, () => render());
    const h = e.target.closest("[data-hide]");
    if (h) setRecipeHidden(h.dataset.hide, h.dataset.hidden === "1", h, () => {
      const rec = data.recipes.find((x) => x.id === h.dataset.hide);
      if (rec) rec.hidden = h.dataset.hidden === "1";
      draw(); // redraw in place so the search and filter stay as they were
    });
    const restore = e.target.closest("[data-restore]");
    if (restore) {
      restore.disabled = true;
      api.post("/api/admin/recipes/restore", { id: restore.dataset.restore })
        .then(() => { toast(t("Recipe restored")); render(); })
        .catch((err) => { restore.disabled = false; showError(err); });
    }
  });
}

// Ingredient catalog: add, change and remove ingredients, their emoji and group, and the groups' emojis.
// ingredients.txt stays as shipped; the C++ server keeps the changes in the state folder and checks everything.
async function adminIngredients(body) {
  const data = await api.get("/api/admin/ingredients");
  let filter = "", group = "";
  const groupIcon = (g) => g.icon || DEFAULT_CATEGORY_ICONS[g.name] || "🛍️";
  async function changed(message) {
    toast(message, "success");
    await loadBootstrap(); // pantry, shopping list and autocomplete use the new catalog straight away
    render();
  }
  function draw() {
    const q = filter.toLowerCase();
    const list = data.ingredients.filter((i) => (!group || i.category === group) &&
      (!q || i.name.includes(q) || i.aliases.some((a) => a.includes(q))));
    $("#ing-rows").innerHTML = list.map((i) => `
      <tr>
        <td class="thumb-cell"><span class="thumb-icon">${esc(i.icon || CATEGORY_ICONS[i.category] || "🛍️")}</span></td>
        <td><strong>${esc(i.name)}</strong>${i.aliases.length ? `<div class="muted small">${esc(i.aliases.slice(0, 6).join(", "))}${i.aliases.length > 6 ? " …" : ""}</div>` : ""}</td>
        <td>${esc(t("cat:" + i.category))}${i.staple ? ` <span class="pill">${t("basic")}</span>` : ""}</td>
        <td class="nowrap">${money(i.price)}<div class="muted small">${esc(i.unit)}</div></td>
        <td>${i.shipped ? `<span class="pill green">built-in</span>` : `<span class="pill primary">${t("added")}</span>`}${i.shipped && i.edited ? ` <span class="pill amber">edited</span>` : ""}
          <div class="muted small">${t("{0} recipes", i.recipes)}</div></td>
        <td class="nowrap"><button class="btn btn-sm" data-edit="${esc(i.name)}">✏️ ${t("Edit")}</button>
          ${i.shipped && i.edited ? `<button class="btn btn-sm" data-reset="${esc(i.name)}" title="${t("Back to the shipped version")}">↩</button>` : ""}
          <button class="btn btn-sm btn-danger" data-delete="${esc(i.name)}" ${i.recipes ? `disabled title="${t("Used by recipes")}"` : ""}>🗑</button></td>
      </tr>`).join("") || `<tr><td colspan="6" class="muted">${t("No ingredient matches.")}</td></tr>`;
  }
  body.innerHTML = `
    <div class="toolbar">
      <input type="search" id="ing-search" placeholder="Search ingredients…" aria-label="Search ingredients">
      <select id="ing-group" aria-label="Group"><option value="">${t("All groups")}</option>${data.groups.map((g) =>
        `<option value="${esc(g.name)}">${groupIcon(g)} ${esc(t("cat:" + g.name))} (${g.count})</option>`).join("")}</select>
      <button class="btn btn-primary" id="ing-add">➕ ${t("Add ingredient")}</button>
    </div>
    <div class="card table-wrap" style="padding:6px 8px"><table class="table">
      <thead><tr><th></th><th>${t("Ingredient")}</th><th>${t("Group")}</th><th>${t("Price")}</th><th>${t("Source")}</th><th></th></tr></thead>
      <tbody id="ing-rows"></tbody></table></div>
    <p class="hint">${t("{0} ingredients. An ingredient that a recipe uses cannot be removed; change the recipe first.", data.ingredients.length)}</p>
    <section class="card" style="margin-top:16px"><h2>${t("Groups")}</h2>
      <p class="muted small">${t("A group's emoji is shown for its ingredients that have no emoji of their own. Meat, fish, dairy and egg decide the vegetarian and vegan labels, so they keep their names.")}</p>
      <ul class="plain">${data.groups.map((g) => `<li style="display:flex;gap:10px;align-items:center;margin:6px 0;flex-wrap:wrap">
        <span style="font-size:1.4rem;width:2rem;text-align:center">${esc(groupIcon(g))}</span>
        <span style="flex:1;min-width:140px"><strong>${esc(t("cat:" + g.name))}</strong> <span class="muted small">${esc(g.name)} · ${g.count}</span></span>
        <button class="btn btn-sm" data-gicon="${esc(g.name)}">😀 ${t("Emoji")}</button>
        ${["meat", "fish", "dairy", "egg"].includes(g.name) ? "" : `<button class="btn btn-sm" data-grename="${esc(g.name)}">✏️ ${t("Rename")}</button>`}</li>`).join("")}</ul></section>
    ${data.deleted.length ? `<section class="card" style="margin-top:16px"><h2>${t("Removed built-in ingredients")}</h2>
      <ul class="plain">${data.deleted.map((n) => `<li style="display:flex;gap:10px;align-items:center;margin:6px 0">
        <span style="flex:1"><strong>${esc(n)}</strong></span>
        <button class="btn btn-sm" data-reset="${esc(n)}">↩ ${t("Restore")}</button></li>`).join("")}</ul></section>` : ""}`;
  draw();
  $("#ing-search").addEventListener("input", (e) => { filter = e.target.value.trim().toLowerCase(); draw(); });
  $("#ing-group").addEventListener("change", (e) => { group = e.target.value; draw(); });
  $("#ing-add").onclick = () => ingredientForm(null, data, changed);
  body.addEventListener("click", async (e) => {
    const edit = e.target.closest("[data-edit]");
    if (edit) ingredientForm(data.ingredients.find((i) => i.name === edit.dataset.edit), data, changed);
    const del = e.target.closest("[data-delete]");
    if (del && !del.disabled) {
      openModal(`<h2>${t("Remove “{0}”?", esc(del.dataset.delete))}</h2>
        <p class="muted">${t("It disappears from the ingredient list and from pantries. A built-in ingredient can be restored later.")}</p>
        <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">${t("Remove")}</button></div>`, (m) => {
        $("#m-cancel", m).onclick = closeModal;
        $("#m-ok", m).onclick = async () => {
          try { const res = await api.post("/api/admin/ingredients/delete", { name: del.dataset.delete }); closeModal(); changed(res.message); }
          catch (err) { showError(err); }
        };
      });
    }
    const reset = e.target.closest("[data-reset]");
    if (reset) {
      reset.disabled = true;
      try { changed((await api.post("/api/admin/ingredients/reset", { name: reset.dataset.reset })).message); }
      catch (err) { reset.disabled = false; showError(err); }
    }
    const gicon = e.target.closest("[data-gicon]");
    if (gicon) {
      const g = data.groups.find((x) => x.name === gicon.dataset.gicon);
      textPrompt(t("Emoji for {0}", esc(t("cat:" + g.name))), g.icon, t("Leave it empty for the default emoji."), async (value) => {
        changed((await api.post("/api/admin/groups/icon", { group: g.name, icon: value })).message);
      });
    }
    const gren = e.target.closest("[data-grename]");
    if (gren) {
      const name = gren.dataset.grename;
      textPrompt(t("Rename group {0}", esc(name)), name, t("All its ingredients move to the new name. Use an existing name to merge two groups."), async (value) => {
        changed((await api.post("/api/admin/groups/rename", { group: name, to: value })).message);
      });
    }
  });
}

// A small dialog with one text field (a group's emoji or name).
function textPrompt(title, value, hint, save) {
  openModal(`<h2>${title}</h2><form id="tp-form"><div id="tp-errors"></div>
    <label class="field"><input type="text" id="tp-value" maxlength="20" value="${esc(value || "")}"></label>
    <p class="muted small">${hint}</p>
    <div class="btn-row" style="justify-content:flex-end"><button type="button" class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary">${t("Save")}</button></div></form>`, (m) => {
    $("#m-cancel", m).onclick = closeModal;
    $("#tp-value", m).focus();
    $("#tp-form", m).onsubmit = async (e) => {
      e.preventDefault();
      try { await save($("#tp-value", m).value.trim()); closeModal(); }
      catch (err) { authFormErrors($("#tp-errors", m), err); }
    };
  });
}

const INGREDIENT_EMOJIS = ["🍅", "🥔", "🥕", "🧅", "🧄", "🥒", "🫑", "🌶️", "🍆", "🥬", "🥦", "🌽", "🍄", "🍋", "🍎", "🍌", "🍇", "🍓", "🍉", "🥑",
  "🥚", "🥛", "🧀", "🧈", "🍗", "🥩", "🥓", "🐟", "🍤", "🍚", "🍝", "🍞", "🫘", "🥜", "🌰", "🍯", "🧂", "🫒", "🌿", "🫚"];

// Adds (item = null) or changes an ingredient. The name is the key that recipes and pantries use, so it stays.
function ingredientForm(item, data, changed) {
  const isNew = !item;
  const i = item || { name: "", category: "vegetable", icon: "", price: 0, unit: "1 kg", staple: false, aliases: [] };
  const field = (label, input) => `<label class="field"><span>${label}</span>${input}</label>`;
  openModal(`<h2>${isNew ? t("Add ingredient") : t("Change “{0}”", esc(i.name))}</h2>
    <form id="ing-form"><div id="ing-errors"></div>
      ${isNew ? field(t("Name (English, singular)"), `<input type="text" name="name" required maxlength="40" placeholder="kiwi">`) : ""}
      ${field(t("Emoji (empty = the group's emoji)"), `<input type="text" name="icon" maxlength="8" value="${esc(i.icon)}">`)}
      <div class="emoji-picks" id="emoji-picks">${INGREDIENT_EMOJIS.map((e) => `<button type="button" data-pick="${e}">${e}</button>`).join("")}</div>
      ${field(t("Group"), `<input type="text" name="category" required maxlength="20" list="ing-groups" value="${esc(i.category)}">
        <datalist id="ing-groups">${data.groups.map((g) => `<option value="${esc(g.name)}">`).join("")}</datalist>`)}
      <div class="two-fields">
        ${field(t("Price (so'm)"), `<input name="price" type="number" min="0" max="10000000" required value="${i.price}">`)}
        ${field(t("What the price buys"), `<input type="text" name="unit" required maxlength="20" value="${esc(i.unit)}" placeholder="1 kg">`)}
      </div>
      ${field(t("Other names, comma separated (plurals, Uzbek, Russian)"), `<textarea name="aliases" rows="2">${esc(i.aliases.join(", "))}</textarea>`)}
      <label style="display:flex;gap:8px;align-items:center;margin-bottom:14px"><input type="checkbox" name="staple" ${i.staple ? "checked" : ""}> ${t("Basic item most kitchens have (salt, oil…)")}</label>
      <div class="btn-row" style="justify-content:flex-end"><button type="button" class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary">${t("Save")}</button></div>
    </form>`, (m) => {
    const form = $("#ing-form", m);
    $("#m-cancel", m).onclick = closeModal;
    $("#emoji-picks", m).onclick = (e) => { const b = e.target.closest("[data-pick]"); if (b) form.elements.icon.value = b.dataset.pick; };
    form.onsubmit = async (e) => {
      e.preventDefault();
      const f = form.elements;
      try {
        const res = await api.post("/api/admin/ingredients/save", {
          isNew: isNew ? "1" : "0", name: isNew ? f.name.value : i.name, icon: f.icon.value, category: f.category.value,
          price: f.price.value, unit: f.unit.value, aliases: f.aliases.value, staple: f.staple.checked ? "1" : "0" });
        closeModal();
        changed(res.message);
      } catch (err) { authFormErrors($("#ing-errors", m), err); }
    };
  });
}

// Hides a recipe from normal users or shows it again (the C++ server checks the permission).
async function setRecipeHidden(id, hidden, button, done) {
  if (button) button.disabled = true;
  try {
    const res = await api.post("/api/admin/recipes/hide", { id, hidden: hidden ? "1" : "0" });
    toast(res.message, "success");
    done();
  } catch (err) {
    if (button) button.disabled = false;
    showError(err);
  }
}

function confirmDeleteRecipe(id, name, done) {
  openModal(`<h2>Delete “${esc(name)}”?</h2><p class="muted">The recipe and its ratings are removed for everyone. It cannot be undone.</p>
    <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">Delete</button></div>`, (m) => {
    $("#m-cancel", m).onclick = closeModal;
    $("#m-ok", m).onclick = async () => {
      try { await api.post("/api/recipes/delete", { id }); closeModal(); toast("Recipe deleted"); done(); }
      catch (err) { showError(err); }
    };
  });
}

async function adminTeam(body) {
  const [site, users] = await Promise.all([api.get("/api/admin/site"), api.get("/api/admin/users")]);
  const mods = users.users.filter((u) => u.role === "moderator");
  body.innerHTML = `
    <div class="two-col even">
      <section class="card">
        <h3>What moderators may do</h3>
        <p class="muted small">Tick the rights every moderator gets. Only you can change roles, reset passwords, delete accounts and see the activity log.</p>
        <form id="perm-form">${site.allPermissions.map((p) => `
          <label class="checkline"><input type="checkbox" value="${esc(p.id)}" ${site.moderatorPermissions.includes(p.id) ? "checked" : ""}> ${esc(p.label)}</label>`).join("")}
          <button class="btn btn-primary" type="submit" style="margin-top:12px">Save rights</button></form>
      </section>
      <section class="card">
        <h3>Moderators (${mods.length})</h3>
        ${mods.length ? `<ul class="plain">${mods.map((u) => `<li><a href="#/adminuser/${encodeURIComponent(u.username)}">${esc(u.displayName)}</a> <span class="muted small">@${esc(u.username)}</span></li>`).join("")}</ul>`
          : `<p class="muted">No moderators yet.</p>`}
        <p class="hint">To make someone a moderator, open <a href="#/admin/users">Users</a> and change their role.</p>
      </section>
    </div>`;
  $("#perm-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const chosen = $$("input:checked", e.target).map((c) => c.value).join(",");
    try { await api.post("/api/admin/site", { moderatorPermissions: chosen }); toast("Moderator rights saved", "success"); }
    catch (err) { showError(err); }
  });
}

async function adminSite(body) {
  const site = await api.get("/api/admin/site");
  body.innerHTML = `
    <div class="two-col even">
      ${site.canAnnounce ? `<section class="card">
        <h3>📣 Announcement banner</h3>
        <p class="muted small">Shown at the top of every page for all logged-in users. Leave empty to hide it.</p>
        <form id="ann-form"><label class="field"><span>Text</span><textarea name="announcement" maxlength="240" rows="3" placeholder="e.g. New: plov recipe with step videos!">${esc(site.announcement)}</textarea></label>
          <button class="btn btn-primary" type="submit">Save banner</button></form>
      </section>` : ""}
      ${site.isOwner ? `<section class="card">
        <h3>🚪 Registration</h3>
        <label class="switch"><span>Allow new people to sign up</span><input type="checkbox" id="signups" ${site.signupsOpen ? "checked" : ""}></label>
        <p class="hint">Turn this off to keep the site closed to new accounts. Existing users can still log in.</p>
      </section>` : ""}
    </div>`;
  const form = $("#ann-form");
  if (form) form.addEventListener("submit", async (e) => {
    e.preventDefault();
    try {
      const res = await api.post("/api/admin/site", { announcement: e.target.announcement.value });
      state.site.announcement = res.announcement;
      try { sessionStorage.removeItem("pp-ann-closed"); } catch { /* ignore */ }
      renderAnnouncement();
      toast("Banner saved", "success");
    } catch (err) { showError(err); }
  });
  const signups = $("#signups");
  if (signups) signups.addEventListener("change", async (e) => {
    try {
      const res = await api.post("/api/admin/site", { signupsOpen: e.target.checked ? "1" : "0" });
      state.site.signupsOpen = res.signupsOpen;
      toast(res.signupsOpen ? "Sign-ups are open" : "Sign-ups are closed", "success");
    } catch (err) { showError(err); e.target.checked = !e.target.checked; }
  });
}

async function adminEmail(body) {
  const info = await api.get("/api/admin/email");
  body.innerHTML = `
    <div class="two-col even">
      <section class="card">
        <h3>✉️ ${t("Send an email to users")}</h3>
        <form id="mail-form" novalidate>
          <label class="field"><span>${t("Subject")}</span><input type="text" name="subject" maxlength="150" required placeholder="${t("e.g. 5 new Uzbek recipes")}"></label>
          <label class="field"><span>${t("Message")}</span><textarea name="message" rows="9" maxlength="5000" required placeholder="${t("Write your news here. Links like https://... become clickable.")}"></textarea></label>
          <label class="field"><span>${t("Send to")}</span>
            <select name="audience">
              <option value="verified">${t("Users with a verified email")} (${info.verified})</option>
              <option value="all">${t("All users with an email")} (${info.all})</option>
              <option value="me">${t("Only me (test)")}${info.myEmail ? ` · ${esc(info.myEmail)}` : ""}</option>
            </select></label>
          <button class="btn btn-primary" type="submit">${t("Send email")}</button>
        </form>
      </section>
      <section class="card">
        <h3>${t("How it works")}</h3>
        <p class="small ${info.configured ? "muted" : "text-red"}">${esc(info.status)}</p>
        <ul class="small muted">
          <li>${t("Every email starts with the person's name and ends with an unsubscribe link.")}</li>
          <li>${t("People who unsubscribed or are blocked never get it.")} (${t("unsubscribed")}: ${info.unsubscribed}, ${t("no email")}: ${info.noEmail})</li>
          <li>${t("Emails are sent one by one in the background; the free Brevo plan allows 300 per day.")}</li>
        </ul>
      </section>
    </div>`;
  $("#mail-form").addEventListener("submit", (e) => {
    e.preventDefault();
    const form = e.target;
    const data = { subject: form.subject.value.trim(), message: form.message.value.trim(), audience: form.audience.value };
    if (!data.subject || !data.message) { toast(t("Please write a subject and a message."), "error"); return; }
    const count = data.audience === "verified" ? info.verified : data.audience === "all" ? info.all : 1;
    openModal(`<h2>${t("Send this email?")}</h2><p class="muted">“${esc(data.subject)}” → ${count} ${t("recipient(s)")}. ${t("Emails cannot be taken back once sent.")}</p>
      <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">${t("Cancel")}</button><button class="btn btn-primary" id="m-ok">${t("Send email")}</button></div>`, (m) => {
      $("#m-cancel", m).onclick = closeModal;
      $("#m-ok", m).onclick = async () => {
        try {
          const res = await api.post("/api/admin/email/send", data);
          closeModal();
          toast(res.message, "success");
          if (data.audience !== "me") form.reset();
        } catch (err) { closeModal(); showError(err); }
      };
    });
  });
}

async function adminActivity(body) {
  const data = await api.get("/api/admin/audit");
  body.innerHTML = `<div class="card table-wrap" style="padding:6px 8px"><table class="table">
    <thead><tr><th>When</th><th>Who</th><th>What</th><th>Details</th></tr></thead>
    <tbody>${data.entries.map((e) => `<tr><td class="nowrap">${esc(e.when)}</td><td>@${esc(e.who)}</td><td><span class="pill">${esc(e.action)}</span></td><td>${esc(e.detail)}</td></tr>`).join("")
      || `<tr><td colspan="4" class="muted">Nothing has happened yet.</td></tr>`}</tbody></table></div>
    <p class="hint">Sign-ups, role changes, blocks, password resets, recipe edits and uploads are recorded here (newest first).</p>`;
}

// ======================================================================
// Photo and step-video uploads (recipe editor). The file is sent as the request body;
// the C++ server checks its first bytes, its size and the user's rights.
// ======================================================================
function uploadFile(params, file, onProgress) {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open("POST", `/api/admin/upload?${new URLSearchParams(params)}`);
    xhr.setRequestHeader("Content-Type", file.type || "application/octet-stream");
    xhr.upload.onprogress = (e) => { if (e.lengthComputable && onProgress) onProgress(Math.round((e.loaded / e.total) * 100)); };
    xhr.onload = () => {
      let data = null;
      try { data = JSON.parse(xhr.responseText); } catch { /* not JSON */ }
      if (xhr.status >= 200 && xhr.status < 300) resolve(data);
      else reject(new Error((data && data.error) || (xhr.status === 413 ? "The file is too big (max 40 MB)." : `Upload failed (${xhr.status})`)));
    };
    xhr.onerror = () => reject(new Error("Upload failed: no connection to the server."));
    xhr.send(file);
  });
}

function mediaManager(data) {
  const r = data.recipe;
  return `
    <section class="card" style="margin-top:16px" id="media-card">
      <h3>📷 Photo and step videos</h3>
      <div class="media-row">
        <div class="media-preview">${r.photo ? `<img src="${esc(r.photo)}" alt="Dish photo">` : `<span>${esc(r.icon)}</span>`}</div>
        <div style="flex:1;min-width:220px">
          <strong>Dish photo</strong><p class="hint" style="margin:2px 0 8px">JPEG or PNG, at most 8 MB. Use only photos you may share (your own, Wikimedia, Pexels).</p>
          <div class="btn-row"><label class="btn btn-sm file-btn">⬆ ${r.photo ? "Replace" : "Upload"} photo<input type="file" accept="image/jpeg,image/png" data-upload="photo" hidden></label>
          ${r.photo ? `<button type="button" class="btn btn-sm btn-ghost btn-danger" data-remove="photo">Remove</button>` : ""}
          <span class="upload-progress small muted" data-progress="photo"></span></div>
        </div>
      </div>
      <h4 style="margin:18px 0 8px">Step videos</h4>
      <p class="hint" style="margin-top:0">Short MP4 clips (max 40 MB) that play in the step instead of the drawn animation. Each clip must show exactly what its step says. A bad clip or animation can be removed, so the step shows no picture at all.</p>
      <ol class="media-steps">${data.steps.map((s, i) => `
        <li><span class="step-num">${i + 1}</span>
          <div class="media-step-text">${esc(s.text)}</div>
          <div class="btn-row">
            ${s.video ? `<a class="btn btn-sm btn-ghost" href="${esc(s.video)}" target="_blank" rel="noopener">▶ View</a>` : `<span class="pill">${s.animations.length ? "animation" : "no picture"}</span>`}
            <label class="btn btn-sm file-btn">⬆ ${s.video ? "Replace" : "Upload"}<input type="file" accept="video/mp4,video/webm,video/quicktime,video/x-matroska,video/x-ms-wmv,.mp4,.webm,.mov,.mkv,.wmv" data-upload="video" data-step="${i + 1}" hidden></label>
            ${s.video ? `<button type="button" class="btn btn-sm btn-ghost btn-danger" data-remove="video" data-step="${i + 1}">Remove video</button>` : ""}
            ${!s.video && s.videoHidden ? `<button type="button" class="btn btn-sm btn-ghost" data-restore="video" data-step="${i + 1}">↺ Bring back video</button>` : ""}
            ${s.animations.length ? `<button type="button" class="btn btn-sm btn-ghost btn-danger" data-remove="animation" data-step="${i + 1}">Remove animation</button>` : ""}
            ${s.animationOff && s.animationsAvailable ? `<button type="button" class="btn btn-sm btn-ghost" data-restore="animation" data-step="${i + 1}">↺ Bring back animation</button>` : ""}
            <span class="upload-progress small muted" data-progress="video-${i + 1}"></span>
          </div></li>`).join("")}</ol>
      <p class="hint">Step videos belong to the step <em>number</em>: if you add or remove steps above, save first and check the clips again.</p>
    </section>`;
}

function attachMediaManager(root, recipeId, reload) {
  root.addEventListener("change", async (e) => {
    const input = e.target.closest("[data-upload]");
    if (!input || !input.files.length) return;
    const kind = input.dataset.upload, step = input.dataset.step || "";
    const progress = $(`[data-progress="${kind === "photo" ? "photo" : `video-${step}`}"]`, root);
    const file = input.files[0];
    const limit = kind === "photo" ? 8 : 40;
    if (file.size > limit * 1024 * 1024) { showError(new Error(`That file is ${(file.size / 1048576).toFixed(1)} MB; the limit is ${limit} MB.`)); return; }
    try {
      const result = await uploadFile({ id: recipeId, kind, step }, file, (p) => { progress.textContent = `${p}%`; });
      toast(kind === "photo" ? "Photo uploaded" : `Video for step ${step} uploaded`, "success");
      // The C++ server says when it converted the clip to MP4 (or could not); show that too.
      if (result && result.message && result.message !== "Uploaded.") toast(result.message);
      reload();
    } catch (err) { progress.textContent = ""; showError(err); }
  });
  root.addEventListener("click", async (e) => {
    const back = e.target.closest("[data-restore]");
    if (back) {
      try { toast((await api.post("/api/admin/media/restore", { id: recipeId, kind: back.dataset.restore, step: back.dataset.step || "" })).message, "success"); reload(); }
      catch (err) { showError(err); }
      return;
    }
    const b = e.target.closest("[data-remove]");
    if (!b) return;
    const kind = b.dataset.remove, step = b.dataset.step || "";
    const title = kind === "photo" ? "this photo" : kind === "animation" ? `the step ${step} animation` : `this step ${step} video`;
    const effect = kind === "photo" ? "The recipe will show its emoji instead. An uploaded file is deleted; a built-in file is only hidden."
      : kind === "animation" ? "The step will show no drawn animation. You can bring it back later."
      : "The step will show its drawn animation (if it has one; remove that too for no picture). An uploaded file is deleted; a built-in file is only hidden and can be brought back.";
    openModal(`<h2>Remove ${title}?</h2>
      <p class="muted">${effect}</p>
      <div class="btn-row" style="justify-content:flex-end"><button class="btn" id="m-cancel">Cancel</button><button class="btn btn-primary" id="m-ok">Remove</button></div>`, (m) => {
      $("#m-cancel", m).onclick = closeModal;
      $("#m-ok", m).onclick = async () => {
        try { toast((await api.post("/api/admin/media/remove", { id: recipeId, kind, step })).message); closeModal(); reload(); }
        catch (err) { showError(err); }
      };
    });
  });
}

// "300" seconds -> "5", 45 -> "45s", 90 -> "1:30" (the same format the C++ parser reads).
function timerField(seconds) {
  if (!seconds) return "";
  if (seconds % 60 === 0) return String(seconds / 60);
  if (seconds < 60) return `${seconds}s`;
  return `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, "0")}`;
}

// ======================================================================
// Page: About the project
// ======================================================================
async function pageAbout() {
  main.innerHTML = `
    <div class="page-head"><div><h1>About PantryPal</h1><p>A Computer Programming (4-CPR-10-386) group project by Team Byte Bites, Central Asian University, Fall 2026.</p></div></div>

    <section class="card">
      <h3>The problem</h3>
      <p>Recipes start from a dish, but students start from a half-empty fridge. Ingredients go unused, money goes to delivery,
      and first-time cooks get lost in long blog posts. PantryPal starts from what you <em>have</em>.</p>
      <h3 style="margin-top:18px">Who it is for</h3>
      <p class="muted">University students who cook for themselves in dorms and shared flats: tight budget, little time, few ingredients and few tools.</p>
    </section>

    <section class="section">
      <h2>Team Byte Bites</h2>
      <div class="table-wrap card" style="padding:6px 8px"><table class="table">
        <thead><tr><th>Member</th><th>Student ID</th><th>Role</th><th>Leads</th></tr></thead>
        <tbody>
          <tr><td><strong>Muxtorjon</strong></td><td>260384</td><td>Lead Programmer</td><td>Smart Matcher, main menu, C++ core and web server</td></tr>
          <tr><td><strong>Shohjahon</strong></td><td>260455</td><td>Data and Testing</td><td>Recipe and ingredient files, save/load, automated tests</td></tr>
          <tr><td><strong>Husayn</strong></td><td>260445</td><td>Interface and Documentation</td><td>Web interface, README and report</td></tr>
        </tbody></table></div>
    </section>

    <section class="section">
      <h2>How it is built</h2>
      <div class="arch">
        <div class="box"><strong>🖥 Browser interface</strong><span class="muted small">HTML, CSS and JavaScript in <code>web/</code>. It only displays data and sends what you click.</span></div>
        <div class="box"><strong>⚙️ C++17 program</strong><span class="muted small">Our own HTTP server (<code>src/web</code>) calls the C++ core (<code>src/core</code>): matcher, typo fixer, filters, shopping list, history. A console version uses the same core.</span></div>
        <div class="box"><strong>📄 Text files</strong><span class="muted small"><code>data/</code> holds ${state.recipeCount} recipes, ${state.catalog.length} ingredients and your pantry, favorites, shopping list, history and settings.</span></div>
      </div>
    </section>

    <section class="section">
      <h2>C++ concepts used</h2>
      <div class="table-wrap card" style="padding:6px 8px"><table class="table">
        <thead><tr><th>Feature</th><th>C++ concepts</th><th>Where</th></tr></thead>
        <tbody>
          <tr><td>Main menu and validation</td><td>Loops, switch, functions, input checks (re-ask until valid)</td><td><code>console/main_console.cpp</code>, <code>parseInt</code>, <code>isValidDate</code></td></tr>
          <tr><td>Ingredient Picker</td><td>Strings, vectors, loops, edit distance (2-D dynamic programming) for typos</td><td><code>core/Ingredient.cpp</code>, <code>core/StringUtils.cpp</code></td></tr>
          <tr><td>Smart Matcher</td><td>Structures, nested loops, sorting with a comparison function</td><td><code>core/Matcher.cpp</code></td></tr>
          <tr><td>Step-by-step cooking</td><td>Arrays (vectors) of structures, strings</td><td><code>core/Recipe.h</code> (<code>Recipe</code>, <code>Step</code>)</td></tr>
          <tr><td>Save and load data</td><td>File handling with <code>ifstream</code> / <code>ofstream</code>, parsing, error reporting</td><td><code>core/UserData.cpp</code>, <code>core/Recipe.cpp</code></td></tr>
          <tr><td>Student Mode</td><td>Conditionals, vectors, functions, enums</td><td><code>passesFilters()</code> in <code>core/Matcher.cpp</code></td></tr>
          <tr><td>Website</td><td>Classes, sockets, threads with a mutex, maps, JSON output</td><td><code>web/Http.cpp</code>, <code>web/Api.cpp</code>, <code>web/Json.cpp</code></td></tr>
          <tr><td>Step videos</td><td>Structures, vectors, string searching, sorting (picks the clip for each step from its words)</td><td><code>core/Techniques.cpp</code>, <code>data/techniques.txt</code></td></tr>
          <tr><td>Accounts and security</td><td>Password hashing (salted PBKDF2-SHA256, written from scratch), HMAC-signed email links, sessions</td><td><code>core/Security.cpp</code>, <code>core/Accounts.cpp</code></td></tr>
          <tr><td>Emails and Google sign-in</td><td>Running another program (curl), temporary files, a queue with a background thread</td><td><code>web/Outbound.cpp</code></td></tr>
          <tr><td>Community and ranking</td><td>Structures, maps, sorting with a comparison function, math (Wilson score, exponential decay)</td><td><code>core/Community.cpp</code></td></tr>
          <tr><td>Three languages</td><td>Text files read into maps, word-by-word replacement</td><td><code>core/Translations.cpp</code></td></tr>
          <tr><td>Testing</td><td>Macros, functions, assertions (708 automatic checks)</td><td><code>tests/tests.cpp</code></td></tr>
        </tbody></table></div>
    </section>

    <section class="section">
      <h2>Photo and video credits</h2>
      <div class="card">
        <p><strong>Cooking videos:</strong> real stock footage from <a href="https://mixkit.co" target="_blank" rel="noopener">Mixkit</a>
        (Mixkit Stock Video licenses, educational use) and <a href="https://www.pexels.com" target="_blank" rel="noopener">Pexels</a>
        (Pexels License). The C++ program only shows a clip when its equipment matches the recipe, so a microwave recipe never shows a frying pan.</p>
        <p><strong>Dish photos:</strong> from <a href="https://commons.wikimedia.org" target="_blank" rel="noopener">Wikimedia Commons</a>, under the licenses below.
        Photos show a typical version of each dish.</p>
        <div class="table-wrap"><table class="table" id="credits"><tbody><tr><td class="muted">Loading credits…</td></tr></tbody></table></div>
      </div>
    </section>`;

  try {
    const credits = await (await fetch("/media/credits.json")).json();
    const names = Object.fromEntries((await api.get("/api/recipes", { browse: "1" })).recipes.map((r) => [r.id, r.name]));
    $("#credits").innerHTML = `<thead><tr><th>Dish</th><th>Photo</th><th>Author</th><th>License</th></tr></thead><tbody>${
      credits.dishes.map((c) => `<tr><td>${esc(names[c.recipe] || c.recipe)}</td>
        <td><a href="${esc(c.page)}" target="_blank" rel="noopener">${esc(c.file)}</a></td>
        <td>${esc(c.author)}</td><td>${esc(c.license)}</td></tr>`).join("")}</tbody>`;
  } catch {
    $("#credits").innerHTML = `<tbody><tr><td class="muted">Credits file not found (web/media/credits.json).</td></tr></tbody>`;
  }
}

// ======================================================================
// Router
// ======================================================================
const routes = {
  home: pageHome, pantry: pagePantry, recipes: pageRecipes, recipe: pageRecipe, cook: pageCook,
  shopping: pageShopping, favorites: pageFavorites, stats: pageStats, new: () => pageNewRecipe(null), about: pageAbout,
  edit: pageNewRecipe, login: pageLogin, password: pagePassword, account: pageAccount, admin: pageAdmin, adminuser: pageAdminUser,
  reset: pageReset, notice: pageNotice, community: pageCommunity,
};
// Pages guests may open without an account (the C++ server also allows only these for guests).
const PUBLIC_ROUTES = ["login", "about", "recipes", "recipe", "cook", "reset", "notice", "community"];
const TITLES = { home: "PantryPal", pantry: "My pantry", recipes: "Recipes", recipe: "Recipe", cook: "Cooking",
  shopping: "Shopping list", favorites: "Favorites", stats: "My kitchen", new: "Add a recipe", about: "About",
  edit: "Edit recipe", login: "Log in", password: "New password", account: "My account", admin: "Admin", adminuser: "User",
  reset: "New password", notice: "Email", community: "Community" };
let currentRoute = { name: "home", arg: null };

function parseHash() {
  const parts = location.hash.replace(/^#\/?/, "").split("/");
  const name = parts[0] || "home";
  return routes[name] ? { name, arg: parts[1] ? decodeURIComponent(parts[1]) : null } : { name: "home", arg: null };
}

async function render() {
  const myNumber = ++renderNumber;
  if (cookCleanup) { cookCleanup(); cookCleanup = null; }
  currentRoute = parseHash();
  // Nothing but the login page (and About) without an account; a reset password must be changed first.
  if (!state.me && !PUBLIC_ROUTES.includes(currentRoute.name)) {
    state.afterLogin = location.hash && !location.hash.startsWith("#/login") ? location.hash : null;
    currentRoute = { name: "login", arg: null };
  } else if (state.me && state.me.mustChangePassword && currentRoute.name !== "password") {
    currentRoute = { name: "password", arg: null };
  } else if (!state.booted && currentRoute.name !== "password") {
    try { await loadBootstrap(); } catch (err) { if (err instanceof StaleError) return; }
  }
  if (myNumber !== renderNumber) return; // the visitor already clicked somewhere else
  renderUserArea();
  $$(".nav a").forEach((a) => a.classList.toggle("active", a.dataset.route === currentRoute.name ||
    (a.dataset.route === "recipes" && ["recipe", "cook", "edit"].includes(currentRoute.name)) ||
    (a.dataset.route === "admin" && currentRoute.name === "adminuser")));
  document.title = currentRoute.name === "home" ? "PantryPal" : `${t(TITLES[currentRoute.name])} · PantryPal`;
  try {
    await routes[currentRoute.name](currentRoute.arg);
  } catch (err) {
    if (err instanceof StaleError || myNumber !== renderNumber) return;
    main.innerHTML = emptyState("😕", t("Something went wrong"), esc(t(err.message || "Could not load this page.")) +
      "<br>" + t("Please try again in a moment."), `<a class="btn" href="#/">${t("Go home")}</a>`);
  }
}

window.addEventListener("hashchange", () => {
  window.scrollTo(0, 0);
  render();
});

// Ingredient catalog and the user's filters (needs a logged-in user).
async function loadBootstrap() {
  const boot = await api.get("/api/bootstrap");
  state.catalog = boot.catalog;
  for (const key of Object.keys(CATEGORY_ICONS)) delete CATEGORY_ICONS[key];
  Object.assign(CATEGORY_ICONS, DEFAULT_CATEGORY_ICONS, boot.groupIcons || {});
  state.categories = boot.categories;
  state.settings = boot.settings;
  state.today = boot.today;
  state.recipeCount = boot.recipeCount;
  state.booted = true;
}

// The free server sleeps after 15 quiet minutes; the first visit then waits up to a minute.
// Instead of an error we show "waking up" and try again every few seconds.
const WAKE_RETRY_MS = 3000;
const WAKE_MAX_TRIES = 30; // about 90 seconds
async function start() {
  for (let attempt = 1; ; attempt++) {
    try {
      applyMe(await api.get("/api/auth/me"));
      break;
    } catch (err) {
      if (attempt >= WAKE_MAX_TRIES) {
        main.innerHTML = emptyState("🔌", t("Cannot reach the PantryPal server"), t("Please check your internet connection and reload this page."),
          `<button class="btn btn-primary" id="reload-btn">${t("Reload")}</button>`);
        const reload = $("#reload-btn");
        if (reload) reload.addEventListener("click", () => location.reload());
        return;
      }
      main.innerHTML = emptyState("☕", t("Waking up the server…"), t("The free server sleeps when nobody uses it. This can take up to a minute."),
        `<div class="loading-bar"><span></span></div>`);
      await new Promise((resolve) => setTimeout(resolve, WAKE_RETRY_MS));
    }
  }
  if (state.me && !state.me.mustChangePassword) refreshBadges();
  render();
}
start();
