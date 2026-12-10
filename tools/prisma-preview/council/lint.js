// UI lint: the programmatic half of the UI council (docs/UI-COUNCIL.md). It opens every card and the states a
// player reaches first, at 1920x1080 and 1280x720, and at a card's 18rem minimum, then counts what a script can
// prove without taste:
//   clip      text cut off by its box with no ellipsis (or cut vertically)
//   spill     content past its window's edge
//   scroll    a sideways scrollbar, or the risk of one: the window, an open list or a scrolling box wider inside than
//             out, or a box that scrolls up and down (or an open list) left free to scroll sideways too. Ultralight
//             draws a bar wherever x overflows, and measures some skins' fonts a pixel wider than Chromium does
//   overlap   two runs of visible text on top of each other
//   offscreen a window not wholly on screen
//   contrast  text below WCAG AA over its real background (4.5:1, or 3:1 at 24px / 18.7px bold)
//   target    a control smaller than 24x24 px (WCAG 2.2 AA target size)
//   stretch   a control (a button, a dropdown, a switch) over 2.5x the width of what it holds: stretched by its pane
//   overflow  a control whose content runs past its own box (a trigger too narrow for its words and icons)
//   tip       a hover tip (data-tip) that would show past the screen's edge or past its window's sides, or past its
//             window's top or bottom when it had room on the other side: every tip in the state is shown in turn
//   focus     no focus on open, or Tab lands on a control with no visible focus change
//   error     a console error or page error
// Usage: node lint.js [outDir]   prints the table and the score (weighted count; 0 is clean), writes lint.json,
// exits 1 when the score is above 0. A hill climb drives the score to 0 before any judge round.
const path = require("path");
const fs = require("fs");
const kit = require("./kit.js");

const WEIGHT = { clip: 3, spill: 3, scroll: 3, overlap: 3, offscreen: 3, error: 5, focus: 2, contrast: 1, target: 1, stretch: 3, overflow: 3, tip: 3 };
const out = process.argv[2] ?? path.join(__dirname, "..", "..", "..", "build", "council", "lint");

// Runs inside the page: returns the findings for what is on screen now.
function audit() {
	const found = [];
	const vw = innerWidth, vh = innerHeight;
	const shown = (el) => {
		for (let e = el; e && e !== document.body; e = e.parentElement) {
			const cs = getComputedStyle(e);
			if (cs.display === "none" || cs.visibility === "hidden" || Number(cs.opacity) < 0.05) return false;
		}
		const r = el.getBoundingClientRect();
		return r.width > 0.5 && r.height > 0.5;
	};
	const name = (el) => {
		const cls = typeof el.className === "string" && el.className.trim() ? "." + el.className.trim().split(/\s+/).slice(0, 2).join(".") : "";
		const t = (el.innerText ?? el.value ?? "").trim().replace(/\s+/g, " ").slice(0, 40);
		return el.tagName.toLowerCase() + cls + (t ? ` "${t}"` : "");
	};
	const add = (type, el, detail) => found.push({ type, el: name(el), detail });
	const wins = [...document.querySelectorAll(".win")].filter((w) => !w.classList.contains("leaving") && shown(w));
	const scroller = (el) => {
		for (let e = el.parentElement; e; e = e.parentElement) {
			const cs = getComputedStyle(e);
			if (/(auto|scroll|hidden|clip)/.test(cs.overflowX + cs.overflowY)) return e;
		}
		return null;
	};
	const sticky = (el) => { for (let e = el; e; e = e.parentElement) if (getComputedStyle(e).position === "sticky") return true; return false; };
	const parse = (c) => { const m = c.match(/[\d.]+/g)?.map(Number) ?? [0, 0, 0, 0]; return { r: m[0], g: m[1], b: m[2], a: m.length > 3 ? m[3] : 1 }; };
	const over = (top, under) => ({ r: top.r * top.a + under.r * (1 - top.a), g: top.g * top.a + under.g * (1 - top.a), b: top.b * top.a + under.b * (1 - top.a), a: 1 });
	const lum = (c) => { const f = (v) => { v /= 255; return v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; }; return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b); };
	const GAME = { r: 128, g: 128, b: 128, a: 1 }; // a mid-grey scene behind the page's translucent panels
	const backdrop = (el) => {
		const layers = [];
		for (let e = el; e; e = e.parentElement) { const c = parse(getComputedStyle(e).backgroundColor); if (c.a > 0) { layers.push(c); if (c.a >= 1) break; } }
		let c = GAME;
		for (let i = layers.length - 1; i >= 0; i--) c = over(layers[i], c);
		return c;
	};
	const opacity = (el) => { let o = 1; for (let e = el; e; e = e.parentElement) o *= Number(getComputedStyle(e).opacity); return o; };
	// A row the manager's search dims (.gs-dim, docs/PRISMA-UI.md §4.5) is greyed out on purpose, as a disabled one is.
	// [inert]: what waits, dimmed, while a question or a name edit is open in place (WCAG's inactive components).
	const inactive = (el) => !!el.closest("[disabled], [aria-disabled='true'], .disabled, .gs-dim, [inert]");

	for (const w of wins) {
		const wr = w.getBoundingClientRect();
		if (wr.left < -1 || wr.top < -1 || wr.right > vw + 1 || wr.bottom > vh + 1)
			add("offscreen", w, `${Math.round(wr.left)},${Math.round(wr.top)} ${Math.round(wr.width)}x${Math.round(wr.height)} in ${vw}x${vh}`);
		// scroll: only the tab bar scrolls sideways on purpose
		for (const e of [w, ...w.querySelectorAll("*")]) {
			const cs = getComputedStyle(e);
			const list = e.classList.contains("dropdown-list");
			const freeX = /(auto|scroll)/.test(cs.overflowX), freeY = /(auto|scroll)/.test(cs.overflowY);
			if (!(e === w || list || freeX) || e.matches(".tabs") || !shown(e)) continue;
			if (e.scrollWidth > e.clientWidth + 1) add("scroll", e, `${e.scrollWidth}px wide in ${e.clientWidth}px`);
			else if (freeX && (freeY || list)) add("scroll", e, "scrolls up and down but not clipped sideways (overflow-x: hidden)");
		}
		const texts = [];
		const walker = document.createTreeWalker(w, NodeFilter.SHOW_TEXT, { acceptNode: (n) => n.textContent.trim() ? NodeFilter.FILTER_ACCEPT : NodeFilter.FILTER_REJECT });
		const seen = new Set();
		for (let n; (n = walker.nextNode());) {
			const el = n.parentElement;
			if (!el || !shown(el) || el.closest(".brand")) continue;
			// clip: the text's own box is narrower than its content and hides the rest without an ellipsis
			if (!seen.has(el)) {
				seen.add(el);
				const cs = getComputedStyle(el);
				if (el.scrollWidth > el.clientWidth + 1 && /(hidden|clip)/.test(cs.overflowX) && cs.textOverflow !== "ellipsis" && el.tagName !== "INPUT")
					add("clip", el, `${el.scrollWidth}px in ${el.clientWidth}px`);
				if (el.scrollHeight > el.clientHeight + 2 && /(hidden|clip)/.test(cs.overflowY) && !/(auto|scroll)/.test(cs.overflowY) && !(cs.webkitLineClamp && cs.webkitLineClamp !== "none"))
					add("clip", el, `height ${el.scrollHeight}px in ${el.clientHeight}px`);
				// contrast
				if (!inactive(el)) {
					const fg = parse(cs.color);
					fg.a *= opacity(el);
					const bg = backdrop(el);
					const c = over(fg, bg);
					const L1 = lum(c), L2 = lum(bg);
					const ratio = (Math.max(L1, L2) + 0.05) / (Math.min(L1, L2) + 0.05);
					const px = parseFloat(cs.fontSize), bold = Number(cs.fontWeight) >= 700;
					const need = px >= 24 || (bold && px >= 18.66) ? 3 : 4.5;
					if (ratio < need) add("contrast", el, `${ratio.toFixed(2)}:1 < ${need} at ${px.toFixed(1)}px, ${cs.color}`);
				}
			}
			const range = document.createRange();
			range.selectNodeContents(n);
			const box = scroller(el)?.getBoundingClientRect();
			for (const r of range.getClientRects()) {
				if (r.width < 1 || r.height < 1) continue;
				let x1 = r.left, y1 = r.top, x2 = r.right, y2 = r.bottom;
				if (box) { x1 = Math.max(x1, box.left); y1 = Math.max(y1, box.top); x2 = Math.min(x2, box.right); y2 = Math.min(y2, box.bottom); }
				if (x2 - x1 < 1 || y2 - y1 < 1) continue; // scrolled out of view
				// text an open list covers is under it, not overlapping it
				const top = document.elementFromPoint((x1 + x2) / 2, (y1 + y2) / 2);
				if (!top || el.contains(top) || top.contains(el)) texts.push({ el, x1, y1, x2, y2, sticky: sticky(el) });
				// spill: visible text past the window's edge (in a list that scrolls up and down and sits inside the window, what
				// is scrolled out of view is clipped by the list, as above: a long result list or an opened rail is no spill)
				let list = el.parentElement;
				while (list && !/(auto|scroll)/.test(getComputedStyle(list).overflowY)) list = list.parentElement;
				const lb = list && w.contains(list) ? list.getBoundingClientRect() : null;
				const clipped = lb && lb.bottom <= wr.bottom + 1 && lb.top >= wr.top - 1 && lb.right <= wr.right + 1 && lb.left >= wr.left - 1
					&& (r.bottom > lb.bottom + 1 || r.top < lb.top - 1);
				if (!clipped && (r.right > wr.right + 1 || r.left < wr.left - 1 || r.bottom > wr.bottom + 1))
					add("spill", el, `text past the window by ${Math.round(Math.max(r.right - wr.right, wr.left - r.left, r.bottom - wr.bottom))}px`);
			}
		}
		for (let i = 0; i < texts.length; i++) for (let j = i + 1; j < texts.length; j++) {
			const a = texts[i], b = texts[j];
			if (a.el === b.el || a.sticky || b.sticky || a.el.contains(b.el) || b.el.contains(a.el)) continue;
			const ix = Math.min(a.x2, b.x2) - Math.max(a.x1, b.x1), iy = Math.min(a.y2, b.y2) - Math.max(a.y1, b.y1);
			if (ix > 2 && iy > 2) found.push({ type: "overlap", el: name(a.el) + " × " + name(b.el), detail: `${Math.round(ix)}x${Math.round(iy)}px` });
		}
		// target size
		for (const c of w.querySelectorAll("button, input, select, a[href], [role=button], [role=switch], [role=tab], [role=option]")) {
			if (!shown(c) || inactive(c) || c.closest(".brand")) continue;
			const r = c.getBoundingClientRect();
			if (r.width < 24 || r.height < 24) add("target", c, `${Math.round(r.width)}x${Math.round(r.height)}px`);
		}
		// stretch: a control far wider than what it holds, stretched by a wide pane (the old role switch's two half-pane
		// buttons). Rows span their list on purpose (list and rail rows, verb rows, disclosures, a list's options, tabs).
		const ROWLIKE = ".item, .opt, .tab, .chip, .list-row, .btn.disclosure, .verb-list, .setup-ways, .btn.sale, .opt-foot, .tree-row, .group, .dropdown-list, [role=option]";
		for (const c of w.querySelectorAll("button, .seg, [role=switch]")) {
			if (!shown(c) || c.closest(ROWLIKE)) continue;
			const r = c.getBoundingClientRect();
			const was = c.style.cssText;
			c.style.cssText += ";width:max-content!important;max-width:none!important;flex:none!important";  // its own min-width stays: a field's set width (a key binding's) is no stretch
			const natural = c.getBoundingClientRect().width;
			c.style.cssText = was;
			if (r.width > 2.5 * natural && r.width - natural > 48) add("stretch", c, `${Math.round(r.width)}px wide for ${Math.round(natural)}px of content`);
		}
		// overflow: what a control holds (its icons, words, chevron) past its border box. What a box inside it clips
		// (an ellipsis, a scrolled list) is clip's, not this.
		for (const c of w.querySelectorAll("button, .dropdown-trigger, [role=switch]")) {
			if (!shown(c)) continue;
			const r = c.getBoundingClientRect();
			const cs = getComputedStyle(c);
			const inner = { l: r.left + parseFloat(cs.borderLeftWidth), r: r.right - parseFloat(cs.borderRightWidth),
				t: r.top + parseFloat(cs.borderTopWidth), b: r.bottom - parseFloat(cs.borderBottomWidth) };
			let past = 0;
			for (const e of c.querySelectorAll("*")) {
				if (!shown(e) || /(absolute|fixed)/.test(getComputedStyle(e).position)) continue;
				let held = false;
				for (let a = e.parentElement; a && a !== c; a = a.parentElement) if (getComputedStyle(a).overflowX !== "visible") { held = true; break; }
				if (held) continue;
				const er = e.getBoundingClientRect();
				past = Math.max(past, inner.l - er.left, er.right - inner.r, inner.t - er.top, er.bottom - inner.b);
			}
			if (past > 1) add("overflow", c, `content ${Math.round(past)}px past its box`);
		}
	}
	return found;
}

// tip: shows every data-tip in the windows in turn, as a hover does (the page's 350 ms rest made instant), and checks the
// tip's box: inside the screen, inside its window's sides, and inside its window's top and bottom unless neither side of
// its control had the room.
async function tipAudit() {
	const found = [];
	const name = (el) => {
		const cls = typeof el.className === "string" && el.className.trim() ? "." + el.className.trim().split(/\s+/).slice(0, 2).join(".") : "";
		const t = (el.getAttribute("aria-label") ?? el.innerText ?? "").trim().replace(/\s+/g, " ").slice(0, 30);
		return el.tagName.toLowerCase() + cls + (t ? ` "${t}"` : "");
	};
	const real = window.setTimeout;
	window.setTimeout = (fn, ms, ...a) => real(fn, 0, ...a);
	const tick = () => new Promise((res) => real(res, 0));
	try {
		const seen = new Set();
		for (const el of document.querySelectorAll(".win [data-tip]")) {
			const tip = el.dataset.tip;
			const r = el.getBoundingClientRect();
			if (!tip || r.width < 1 || r.height < 1 || el.closest(".leaving") || !el.checkVisibility?.({ visibilityProperty: true })) continue;
			// Only what a pointer can reach: not scrolled out of its list, not under an open list or off the screen.
			const top = document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2);
			if (!top || !(el === top || el.contains(top))) continue;
			const key = tip + "|" + Math.round(r.left) + "," + Math.round(r.top);
			if (seen.has(key)) continue;
			seen.add(key);
			el.dispatchEvent(new MouseEvent("mousemove", { bubbles: true }));
			el.dispatchEvent(new MouseEvent("mouseover", { bubbles: true }));
			await tick();
			await tick();
			const box = [...document.querySelectorAll(".hover-tip")].find((b) => !b.classList.contains("leaving"));
			if (box && getComputedStyle(box).display !== "none") {
				const b = box.getBoundingClientRect();
				const wr = el.closest(".win").getBoundingClientRect();
				const off = Math.max(-b.left, -b.top, b.right - innerWidth, b.bottom - innerHeight);
				const side = Math.max(wr.left - b.left, b.right - wr.right);
				const roomy = r.bottom + 6 + b.height <= wr.bottom - 8 || r.top - 6 - b.height >= wr.top + 8;
				const end = roomy ? Math.max(wr.top - b.top, b.bottom - wr.bottom) : 0;
				const worst = Math.max(off, side, end);
				if (worst > 1) found.push({ type: "tip", el: name(el), detail: `tip ${Math.round(worst)}px past the ${off > 1 ? "screen" : "window"} (${Math.round(b.width)}x${Math.round(b.height)})` });
			}
			document.body.dispatchEvent(new MouseEvent("mouseover", { bubbles: true }));
			await tick();
		}
	} finally {
		window.setTimeout = real;
		document.body.dispatchEvent(new MouseEvent("mouseover", { bubbles: true }));
		document.querySelectorAll(".hover-tip").forEach((b) => b.remove());
	}
	return found;
}

// Tab through the top window and check each stop shows a visible change; plus focus must start inside a window.
async function focusCheck(page) {
	const found = [];
	const start = await page.evaluate(() => { const a = document.activeElement; return !!a && a !== document.body && !!a.closest(".win"); });
	if (!start) found.push({ type: "focus", el: "(page)", detail: "nothing focused inside a window on open" });
	// The page refocuses on blur, so compare pixels instead: the focused control's box, then the same box once Tab
	// has moved on. Identical pixels (and an unmoved box) mean the focus showed nothing.
	await page.mouse.move(0, 0);
	const info = () => page.evaluate(() => {
		const a = document.activeElement;
		if (!a || a === document.body) return { none: true };
		if (!a.closest(".win")) return { outside: a.tagName };
		const r = a.getBoundingClientRect();
		const t = (a.innerText ?? a.value ?? a.getAttribute("aria-label") ?? "").trim().replace(/\s+/g, " ").slice(0, 30);
		return { x: r.left, y: r.top, w: r.width, h: r.height, el: a.tagName.toLowerCase() + (a.className ? "." + String(a.className).split(/\s+/)[0] : "") + (t ? ` "${t}"` : "") };
	});
	const grab = (c) => page.screenshot({ clip: c, animations: "disabled" });
	await page.keyboard.press("Tab");
	await page.waitForTimeout(120);
	let cur = await info();
	for (let i = 0; i < 24 && !cur.none; i++) {
		if (cur.outside) { found.push({ type: "focus", el: cur.outside, detail: "Tab left the windows" }); break; }
		const clip = { x: Math.max(0, cur.x - 3), y: Math.max(0, cur.y - 3), width: cur.w + 6, height: cur.h + 6 };
		const on = await grab(clip);
		await page.keyboard.press("Tab");
		await page.waitForTimeout(120);
		const next = await info();
		const off = await grab(clip);
		if (on.equals(off) && next.el !== cur.el) found.push({ type: "focus", el: cur.el, detail: "focused with no visible change" });
		if (next.el === cur.el && next.x === cur.x && next.y === cur.y) break; // Tab stays put: one stop
		cur = next;
	}
	return found;
}

(async () => {
	fs.mkdirSync(out, { recursive: true });
	const all = [];
	const states = [];
	for (const [w, h] of [[1920, 1080], [1280, 720]]) {
		const s = await kit.start({ out, width: w, height: h });
		const p = s.page;
		const run = async (label, fn, { focus = false } = {}) => {
			const before = s.errors().length;
			try { await fn(); } catch (e) { all.push({ state: `${w}x${h} ${label}`, type: "error", el: "(step)", detail: e.message.split("\n")[0] }); return; }
			await p.waitForTimeout(250);
			const f = await p.evaluate(audit);
			f.push(...await p.evaluate(tipAudit));
			if (focus) f.push(...await focusCheck(p));
			for (const e of s.errors().slice(before)) f.push({ type: "error", el: "(console)", detail: e.slice(0, 160) });
			for (const x of f) all.push({ state: `${w}x${h} ${label}`, ...x });
			states.push(`${w}x${h} ${label}`);
		};
		for (const c of kit.CARDS) {
			await run(c, () => s.open(c));
			if (w === 1920) await run(c + " keys", () => s.open(c), { focus: true });
			if (!["manager", "settings", "spotlight", "ask"].includes(c)) await run(c + " 18rem", async () => { await s.open(c); await s.narrow(); });
		}
		await run("container picker", async () => { await s.open("container"); await p.click(".category-trigger"); });
		await run("container picker 18rem", async () => { await s.open("container"); await s.narrow(); await p.click(".category-trigger"); });
		// A question in place at its verb and a name edited in place (docs/PRISMA-UI.md §4.4): on the card, at its minimum, in the manager.
		const removeAsk = async () => { await p.click(".win [role=switch]"); await p.locator(".win button", { hasText: "Remove from setup" }).first().click(); };
		await run("container remove ask", async () => { await s.open("container"); await removeAsk(); });
		await run("container remove ask 18rem", async () => { await s.open("container"); await s.narrow(); await removeAsk(); });
		await run("container clear ask", async () => { await s.open("container"); await p.click(".win .clear-categories"); });
		await run("container rename", async () => { await s.open("container"); await p.click(".win .name-edit[data-rename]"); });
		await run("container rename 18rem", async () => { await s.open("container"); await s.narrow(); await p.click(".win .name-edit[data-rename]"); });
		await run("home sell ask", async () => { await s.open("home"); await p.locator(".win .verb-list button", { hasText: "Sell" }).first().click(); });
		await run("manager remove ask", async () => { await s.open("manager"); await p.locator(".rail-list button", { hasText: "End Table" }).first().click();
			await p.locator(".win button", { hasText: "Remove from setup" }).first().click(); });
		await run("manager rename", async () => { await s.open("manager"); await p.locator(".rail-list button", { hasText: "End Table" }).first().click();
			await p.click(".win .detail .name-edit[data-rename]"); });
		// Retrieve lives on the master's card in Manage home, not on the home card.
		await run("master retrieve", async () => { await s.open("manager"); await p.locator("nav.tabs button", { hasText: "Containers" }).first().click();
			await p.locator(".rail-list button", { hasText: /^\s*Chest\b/ }).first().click(); await p.click(".retrieve .disclosure"); });
		await run("mannequin sets", async () => { await s.open("mannequin"); await p.click('.card .dropdown-trigger[aria-label="Dressing"]');
			await p.click(".card .dropdown-list [aria-selected='true']"); });  // Set again opens the set picker
		// A door marked from its card, then the Home tab's Doors (shown only with a marked door).
		await run("manager Home doors", async () => { await s.open("door"); await p.click('.card .dropdown-trigger[aria-label="Restock"]');
			await p.click(".card .dropdown-list [role='option']:nth-child(2)"); await p.locator("button", { hasText: "Manage home" }).first().click();
			await p.click('[data-fold="doors"]'); });
		for (const t of ["Containers", "Displays", "Learned", "Home", "Settings"])
			await run("manager " + t, async () => { await s.open("manager"); await p.locator("nav.tabs button", { hasText: t }).first().click(); });
		// Global search (docs/PRISMA-UI.md §4.5): the manager's search typed (its suggestions open), with no match, on the
		// Settings tab, and a suggestion taken; the spotlight empty, typed, with many results, none, and outside a home.
		const managerSearch = async (q, tab) => { await s.open("manager");
			if (tab) await p.locator("nav.tabs button", { hasText: tab }).first().click();
			await p.click(".tab-search"); await p.keyboard.type(q); };
		await run("manager search res", () => managerSearch("res"));
		await run("manager search none", () => managerSearch("zzzq"));
		await run("manager search Settings restock", () => managerSearch("restock", "Settings"));
		await run("manager search Displays ebony", () => managerSearch("ebony", "Displays"));
		await run("manager search picked potion", async () => { await managerSearch("potion"); await p.keyboard.press("Enter"); });
		await run("spotlight res", async () => { await s.open("spotlight"); await p.keyboard.type("res"); });
		await run("spotlight many", async () => { await s.open("spotlight"); await p.keyboard.type("e"); });
		await run("spotlight none", async () => { await s.open("spotlight"); await p.keyboard.type("zzzq"); });
		await run("spotlight outside", () => s.open("spotlightOutside"));
		await run("spotlight outside sell", async () => { await s.open("spotlightOutside"); await p.keyboard.type("sell"); });
		// The manager dragged as wide as the screen (a player's own size): nothing may stretch with it.
		for (const t of ["Containers", "Displays"])
			await run("manager wide " + t, async () => { await s.open("manager"); await p.locator("nav.tabs button", { hasText: t }).first().click();
				const b = await p.locator(".win .grip").last().boundingBox();
				await p.mouse.move(b.x + b.width / 2, b.y + b.height / 2); await p.mouse.down(); await p.mouse.move(b.x + 3000, b.y + 3000, { steps: 12 }); await p.mouse.up(); });
		// Every dropdown and filter list, open, in the states that have them (and at a card's minimum width), for layout:
		// list rows are 2rem, under 24px at 720p, which the target count leaves to a design pass of its own.
		const TRIGGERS = ".win [aria-haspopup='listbox']";
		const dropdowns = async (label, setup) => {
			try { await setup(); } catch (e) { all.push({ state: `${w}x${h} ${label}`, type: "error", el: "(step)", detail: e.message.split("\n")[0] }); return; }
			const n = await p.locator(TRIGGERS).count();
			for (let i = 0; i < n; i++) {
				const t = p.locator(TRIGGERS).nth(i);
				if (!(await t.isVisible())) continue;
				const tag = ((await t.getAttribute("aria-label")) ?? (await t.innerText())).trim().replace(/\s+/g, " ").slice(0, 30);
				await run(`${label} open ${tag}`, () => t.click());
				if (await t.getAttribute("aria-expanded") === "true") await p.evaluate(() => window.dovaReceive({ t: "escape" }));
				await p.waitForTimeout(200);
			}
		};
		await dropdowns("container", () => s.open("container"));
		await dropdowns("container 18rem", async () => { await s.open("container"); await s.narrow(); });
		await dropdowns("settings", () => s.open("settings"));
		for (const t of ["Containers", "Displays", "Learned", "Home", "Settings"])
			await dropdowns("manager " + t, async () => { await s.open("manager"); await p.locator("nav.tabs button", { hasText: t }).first().click(); });
		await s.close();
	}
	// One finding per (type, element, detail) across states: the same cause found in ten states counts once.
	const uniq = new Map();
	for (const f of all) {
		const k = `${f.type}|${f.el}|${f.detail}`;
		if (!uniq.has(k)) uniq.set(k, { ...f, states: [] });
		uniq.get(k).states.push(f.state);
	}
	const list = [...uniq.values()].sort((a, b) => (WEIGHT[b.type] ?? 1) - (WEIGHT[a.type] ?? 1) || a.type.localeCompare(b.type));
	const byType = {};
	for (const f of list) byType[f.type] = (byType[f.type] ?? 0) + 1;
	const score = list.reduce((t, f) => t + (WEIGHT[f.type] ?? 1), 0);
	fs.writeFileSync(path.join(out, "lint.json"), JSON.stringify({ score, byType, states: states.length, findings: list }, null, 1));
	for (const f of list) console.log(`${f.type.padEnd(9)} ${f.el}  ${f.detail}  [${f.states[0]}${f.states.length > 1 ? ` +${f.states.length - 1}` : ""}]`);
	console.log(`\n${states.length} states. ${Object.entries(byType).map(([k, v]) => `${k} ${v}`).join(", ") || "no findings"}.`);
	console.log(`LINT SCORE ${score} (0 is clean). ${path.join(out, "lint.json")}`);
	process.exit(score > 0 ? 1 : 0);
})();
