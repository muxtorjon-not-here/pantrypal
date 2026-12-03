// Assembles the three study guides (cover + shared chapter 0 + personal body) and prints them to PDF with Edge.
// Usage: node build.js [name ...]     (no names = all guides and the slides)
const fs = require("fs");
const path = require("path");
const { execFileSync } = require("child_process");

const dir = __dirname;
const out = path.join(dir, "..");
const edge = "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe";

const guides = {
  muxtorjon: {
    name: "Muxtorjon", id: "260384", role: "Lead Programmer",
    title: "Slides 3, 4, 5 and Demo 1",
    sub: "Program design, program flow and C++ concepts, then the ingredient and recipe demo.",
  },
  shohjahon: {
    name: "Shohjahon", id: "260455", role: "Data and Testing",
    title: "Slides 6, 7 and Demo 2",
    sub: "Development timeline and challenges, then cooking, shopping, invalid input and saved files.",
  },
  husayn: {
    name: "Husayn", id: "260445", role: "Interface and Documentation",
    title: "Slides 1, 2, 8 and Demo 3",
    sub: "Title, problem and goals, future work and conclusion, then accounts and languages.",
  },
};

function cover(g) {
  return `<section class="cover">
  <div class="kicker">TEAM BYTE BITES · PANTRYPAL · PRESENTATION GUIDE</div>
  <h1>${g.title}</h1>
  <div class="sub">${g.sub}</div>
  <ul class="how">
    <li><b>Chapter 1</b>: the 10-minute plan (same in all three guides).</li>
    <li><b>Chapter 2</b>: <b>your</b> slides: what to say, what it means, and your demo steps.</li>
    <li><b>Chapters 3–4</b>: the slide 5 drill: where each C++ concept is used (same in all three guides; everyone must know it).</li>
  </ul>
  <div class="who"><div class="card">
    <div class="name">${g.name} · ID ${g.id}</div>
    <span class="role">${g.role}</span>
  </div></div>
</section>`;
}

function printPdf(htmlFile, pdfFile) {
  execFileSync(edge, ["--headless=new", "--disable-gpu", "--no-pdf-header-footer",
    "--run-all-compositor-stages-before-draw", "--virtual-time-budget=4000",
    `--print-to-pdf=${pdfFile}`, "file:///" + htmlFile.replace(/\\/g, "/")], { stdio: "pipe" });
  console.log("wrote", pdfFile);
}

const wanted = process.argv.slice(2);
const plan = fs.readFileSync(path.join(dir, "shared_plan.html"), "utf8");
const drill = fs.readFileSync(path.join(dir, "shared_cpp.html"), "utf8");
for (const [key, g] of Object.entries(guides)) {
  if (wanted.length && !wanted.includes(key)) continue;
  const bodyFile = path.join(dir, `body_${key}.html`);
  if (!fs.existsSync(bodyFile)) { console.log("skip", key); continue; }
  const html = `<!doctype html><html lang="en"><head><meta charset="utf-8">
<title>PantryPal study guide: ${g.name}</title><link rel="stylesheet" href="guide.css"></head><body>
${cover(g)}
${plan}
${fs.readFileSync(bodyFile, "utf8")}
${drill}
</body></html>`;
  const htmlFile = path.join(dir, `guide_${key}.html`);
  fs.writeFileSync(htmlFile, html);
  printPdf(htmlFile, path.join(out, `PantryPal_StudyGuide_${g.name}.pdf`));
}
if (!wanted.length || wanted.includes("slides")) {
  const slides = path.join(dir, "slides.html");
  if (fs.existsSync(slides)) printPdf(slides, path.join(out, "ByteBites_Slides.pdf"));
}
