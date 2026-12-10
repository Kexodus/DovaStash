// Writes dist/Data/Interface/DovaStash/mark-<kind>.dds: the icon "Mark in the world" floats over a display (UI/Overlay.cpp,
// icons::ForDisplayMark), one per display kind. The art is the page's own: KIND_ICONS in app.js, the icon the Mark switch
// shows beside it, so the page and the world never differ. Drawn white (lines 2 on the 32 grid, solid parts filled) over a
// soft dark edge so it reads on dark and bright walls alike, no plate; 64 px with mips, like logo-icon.dds
// (tools/logo_icon_dds.py), as Scaleform aliases a big image shrunk to an icon.
//
//   node tools/prisma-preview/mark-icons.js [--preview <folder>]
//
// --preview also writes sheets of every mark at the sizes the HUD draws it (40 px at 1280x720, 60 px at 1920x1080) and
// 2x crops, over an in-game shot and flat dark and bright grounds. Needs the council kit's playwright-core (`npm install`
// in council/) and Edge or Playwright's Chromium.
const path = require("path");
const fs = require("fs");
const { chromium } = require(require.resolve("playwright-core", { paths: [path.join(__dirname, "council")] }));

const ROOT = path.resolve(__dirname, "..", "..");
const APP = path.join(ROOT, "dist/Data/PrismaUI/views/DovaStash/app.js");
const OUT = path.join(ROOT, "dist/Data/Interface/DovaStash");
const HEADER = path.join(OUT, "logo-icon.dds");  // a known-good 64 px BGRA header to copy
const KINDS = ["rack", "mannequin", "item", "case", "bookshelf"];  // core::DisplayKindName; icons::ForDisplayMark
const SIZE = 64, DRAW = 256;

// KIND_ICONS' markup, straight from app.js (one copy of the art).
function kindArt() {
	const src = fs.readFileSync(APP, "utf8");
	const start = src.indexOf("const KIND_ICONS = {");
	const end = src.indexOf("\n};", start);
	if (start < 0 || end < 0) throw new Error("KIND_ICONS not found in app.js");
	const art = {};
	for (const m of src.slice(start, end).matchAll(/(\w+): html`([\s\S]*?)`/g)) art[m[1]] = m[2].replace(/\s+/g, " ").trim();
	for (const k of KINDS) if (!art[k]) throw new Error(`KIND_ICONS has no ${k}`);
	return art;
}

const svgOf = (art) => `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32" width="${DRAW}" height="${DRAW}">`
	+ "<style>g{fill:none;stroke-linecap:square;stroke-linejoin:miter;stroke-miterlimit:10}"
	+ ".edge{stroke:#000;stroke-width:4.5;opacity:.85}.edge .k{fill:#000}.line{stroke:#fff;stroke-width:2}.line .k{fill:#000}</style>"
	+ `<g class="edge">${art}</g><g class="line">${art}</g></svg>`;

// Area average over f x f blocks, colour weighted by alpha (no dark fringes): logo_icon_dds.py's shrink.
function shrink(px, w, f) {
	const n = w / f, out = new Uint8ClampedArray(n * n * 4);
	for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) {
		let r = 0, g = 0, b = 0, a = 0;
		for (let dy = 0; dy < f; dy++) for (let dx = 0; dx < f; dx++) {
			const i = ((y * f + dy) * w + x * f + dx) * 4, al = px[i + 3];
			r += px[i] * al; g += px[i + 1] * al; b += px[i + 2] * al; a += al;
		}
		const o = (y * n + x) * 4;
		if (a) { out[o] = r / a; out[o + 1] = g / a; out[o + 2] = b / a; out[o + 3] = a / (f * f); }
	}
	return out;
}

function dds(levels) {
	const head = Buffer.from(fs.readFileSync(HEADER).subarray(0, 128));
	head.writeUInt32LE(SIZE, 12); head.writeUInt32LE(SIZE, 16); head.writeUInt32LE(SIZE * 4, 20);
	head.writeUInt32LE(levels.length, 28);
	head.writeUInt32LE(head.readUInt32LE(8) | 0x20000, 8);  // DDSD_MIPMAPCOUNT
	if (head.readUInt32LE(88) !== 32) throw new Error("logo-icon.dds is not 32-bit BGRA");
	const body = levels.map((l) => { const b = Buffer.alloc(l.length); for (let i = 0; i < l.length; i += 4) { b[i] = l[i + 2]; b[i + 1] = l[i + 1]; b[i + 2] = l[i]; b[i + 3] = l[i + 3]; } return b; });
	return Buffer.concat([head, ...body]);
}

async function launch() {
	try { return await chromium.launch({ channel: "msedge" }); } catch { return chromium.launch(); }
}

(async () => {
	const art = kindArt();
	const browser = await launch();
	const page = await browser.newPage();
	const tops = {};
	for (const kind of KINDS) {
		const rgba = await page.evaluate(async ({ svg, draw }) => {
			const img = new Image();
			img.src = "data:image/svg+xml;base64," + btoa(svg);
			await img.decode();
			const c = document.createElement("canvas");
			c.width = c.height = draw;
			const g = c.getContext("2d");
			g.drawImage(img, 0, 0, draw, draw);
			return Array.from(g.getImageData(0, 0, draw, draw).data);
		}, { svg: svgOf(art[kind]), draw: DRAW });
		let level = shrink(Uint8ClampedArray.from(rgba), DRAW, DRAW / SIZE), w = SIZE;
		const levels = [level];
		while (w > 1) { level = shrink(level, w, 2); w /= 2; levels.push(level); }
		const file = path.join(OUT, `mark-${kind}.dds`);
		fs.writeFileSync(file, dds(levels));
		tops[kind] = levels[0];
		console.log(`${path.relative(ROOT, file)}: ${SIZE}x${SIZE}, ${levels.length} mips`);
	}

	const at = process.argv.indexOf("--preview");
	if (at > 0) {
		const dir = path.resolve(process.argv[at + 1] ?? ".");
		fs.mkdirSync(dir, { recursive: true });
		const shot = path.join(ROOT, "..", "Dovastash", "build", "autotest", "20261127-135858", "shots", "shot-icons.png");
		const ground = fs.existsSync(shot) ? "data:image/png;base64," + fs.readFileSync(shot).toString("base64") : "";
		await page.setViewportSize({ width: 1400, height: 900 });
		await page.setContent(`<body style="margin:0;background:#222;font:13px sans-serif;color:#ccc"><div id="out"></div></body>`);
		await page.evaluate(({ tops, kinds, size, ground }) => {
			const url = (px) => { const c = document.createElement("canvas"); c.width = c.height = size; c.getContext("2d").putImageData(new ImageData(Uint8ClampedArray.from(px), size, size), 0, 0); return c.toDataURL(); };
			// Grounds: the in-game shot's dark wall, its lit plaster, and flat night, wood and snow.
			const grounds = [["shot dark", ground, "8% 40%"], ["shot lit", ground, "46% 34%"], ["night", "#0c0d10"], ["wood", "#5a4030"], ["snow", "#e4e2dc"]];
			const out = document.getElementById("out");
			for (const scale of [1]) {
				const sheet = document.createElement("div");
				sheet.id = "sheet" + scale;
				sheet.style.cssText = "display:inline-block;padding:8px";
				for (const [name, bg, pos] of grounds) {
					const row = document.createElement("div");
					row.style.cssText = `display:flex;gap:${12 * scale}px;align-items:center;padding:${10 * scale}px;margin:4px 0;`
						+ (bg.startsWith("data:") ? `background:url(${bg}) ${pos} / 1296px auto` : `background:${bg}`);
					for (const k of kinds) for (const s of [40, 60]) {
						const img = document.createElement("img");
						img.src = url(tops[k]);
						img.title = `${k} ${s}px`;
						img.style.cssText = `width:${s}px;height:${s}px;` + (scale > 1 ? `transform:scale(${scale});transform-origin:0 50%;margin-right:${s * (scale - 1)}px;image-rendering:pixelated` : "");
						row.append(img);
					}
					const label = document.createElement("span");
					label.textContent = name;
					label.style.cssText = "color:#fff;background:#000a;padding:2px 4px";
					row.append(label);
					sheet.append(row);
				}
				out.append(sheet, document.createElement("br"));
			}
		}, { tops: Object.fromEntries(Object.entries(tops).map(([k, v]) => [k, Array.from(v)])), kinds: KINDS, size: SIZE, ground });
		await page.waitForTimeout(200);
		const real = path.join(dir, "marks-real-size.png");
		await page.locator("#sheet1").screenshot({ path: real });
		// The 2x crop: the real-size sheet, each pixel drawn as 2 x 2 (what Scaleform's own scaling made, magnified).
		const box = await page.locator("#sheet1").boundingBox();
		await page.setViewportSize({ width: Math.ceil(box.width * 2), height: Math.ceil(box.height * 2) });
		await page.setContent(`<body style="margin:0"><img id="x" style="display:block;width:${Math.round(box.width * 2)}px;image-rendering:pixelated" src="data:image/png;base64,${fs.readFileSync(real).toString("base64")}"></body>`);
		await page.waitForTimeout(200);
		await page.locator("#x").screenshot({ path: path.join(dir, "marks-2x.png") });
		console.log(`preview: ${dir}`);
	}
	await browser.close();
})().catch((e) => { console.error(e); process.exit(1); });
