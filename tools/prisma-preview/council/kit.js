// Council kit: drive the Dova Stash Prisma page in a real Chromium, with the preview's mock Controller behind it.
// Judges and lint.js use it; docs/UI-COUNCIL.md has the method.
//
//   const kit = require("E:/AI Projects/dovastash-prisma/tools/prisma-preview/council/kit.js");
//   (async () => {
//     const s = await kit.start({ out: "<your folder>", width: 1920, height: 1080 });
//     await s.open("container");                 // container|unmanaged|unavailable|home|setup|display|plaque|bookshelf|
//                                                // mannequin|door|doorPlain|area|partOf|manager|settings|
//                                                // spotlight|spotlightOutside|ask
//     await s.page.click('[aria-label="Add category"]');   // any Playwright call on s.page
//     await s.page.keyboard.press("2");          // number keys run verbs; arrows move focus; Esc backs out a layer
//     await s.shot("picker-open");               // full-page PNG in `out`; s.shot(name, ".win") crops to the window
//     await s.narrow();                          // drag the card's corner grip to its smallest size (18rem)
//     console.log(s.acts());                     // the actions the page sent to the (mock) Controller so far
//     console.log(s.errors());                   // console and page errors
//     await s.close();
//   })();
//
// The mock applies actions (role, categories, rename, deposit, sell, displays, mannequin, settings, keep rules) and
// pushes fresh snapshots back, so the page reacts as it would in game. s.page.setViewportSize({width, height})
// tries other screen sizes; drag a window by its head (.card-head / .manager-head), resize by its corner grip.
//
// Setup once: `npm install` in this folder (playwright-core only). Chromium: set DOVA_CHROME, or the newest
// %LOCALAPPDATA%\ms-playwright\chromium-*\chrome-win64\chrome.exe is used (`npx playwright-core install chromium`).
const { chromium } = require("playwright-core");
const path = require("path");
const fs = require("fs");
const { pathToFileURL } = require("url");

const CARDS = ["container", "unmanaged", "unavailable", "home", "setup", "display", "plaque", "bookshelf", "mannequin",
	"door", "doorPlain", "area", "partOf", "manager", "settings", "spotlight", "ask"];
const BASE = pathToFileURL(path.join(__dirname, "..", "index.html")).href + "?card=";

function chrome() {
	if (process.env.DOVA_CHROME) return process.env.DOVA_CHROME;
	const root = path.join(process.env.LOCALAPPDATA ?? "", "ms-playwright");
	const dirs = fs.existsSync(root) ? fs.readdirSync(root).filter((d) => /^chromium-\d+$/.test(d)) : [];
	dirs.sort((a, b) => Number(b.split("-")[1]) - Number(a.split("-")[1]));
	for (const d of dirs) {
		const exe = path.join(root, d, "chrome-win64", "chrome.exe");
		if (fs.existsSync(exe)) return exe;
	}
	throw new Error("No Chromium: set DOVA_CHROME or run `npx playwright-core install chromium`");
}

async function start({ out, width = 1920, height = 1080, headless = true } = {}) {
	if (out) fs.mkdirSync(out, { recursive: true });
	const browser = await chromium.launch({ executablePath: chrome(), headless });
	const page = await browser.newPage({ viewport: { width, height } });
	const errs = [];
	const sent = [];
	page.on("pageerror", (e) => errs.push("pageerror: " + e.message));
	page.on("console", (m) => { if (m.type() === "error" || m.type() === "warning") errs.push(m.type() + ": " + m.text()); });
	await page.exposeFunction("__judgeSent", (s) => sent.push(s));
	await page.addInitScript(() => {
		const hook = () => {
			const orig = window.dovaSend;
			if (!orig || orig.__judged) return false;
			const wrapped = (json) => { try { window.__judgeSent(typeof json === "string" ? json : JSON.stringify(json)); } catch {} return orig(json); };
			wrapped.__judged = true;
			window.dovaSend = wrapped;
			return true;
		};
		const t = setInterval(() => { if (hook()) clearInterval(t); }, 20);
	});
	let n = 0;
	return {
		page,
		browser,
		async open(card) { await page.goto(BASE + card); await page.waitForTimeout(700); },
		async shot(name, selector) {
			await page.waitForTimeout(350);
			const file = path.join(out ?? ".", `${String(++n).padStart(2, "0")}-${name}.png`);
			if (selector) await page.locator(selector).last().screenshot({ path: file });
			else await page.screenshot({ path: file });
			return file;
		},
		// Drags the top window's corner grip up and left as far as it goes: the window's own minimum (18rem for a card).
		async narrow() {
			const grip = page.locator(".win .grip").last();
			const b = await grip.boundingBox();
			if (!b) return false;
			await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2);
			await page.mouse.down();
			await page.mouse.move(b.x - 2000, b.y - 2000, { steps: 12 });
			await page.mouse.up();
			await page.waitForTimeout(300);
			return true;
		},
		acts: () => sent.slice(),
		errors: () => errs.slice(),
		async close() { await browser.close(); },
	};
}

module.exports = { start, CARDS, BASE };
