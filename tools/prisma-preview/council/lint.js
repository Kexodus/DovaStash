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
// and the design rules (docs/DESIGN-RULES.md): twice, echo, tipsays, noicon, mute, collide, tile, gap, twochoice, mixed,
// count, toast, keys, slow, gutter (rules() below) and inplace, draft, carry, esc, gutter, keep, steady (flows, done step by step). Every state runs again in the
// Nordic UI theme (window.previewTheme('nordic'), the game's look) at 1920x1080.
// Usage: node lint.js [outDir] (--selftest: plant one fault per design rule and check each fires)
// node lint.js [outDir]   prints the table and the score (weighted count; 0 is clean), writes lint.json,
// exits 1 when the score is above 0. A hill climb drives the score to 0 before any judge round.
// --pass=1920x1080 | 1280x720 | nordic: one pass only (about a third of the time; the three together are the gate).
const path = require("path");
const fs = require("fs");
const kit = require("./kit.js");

const WEIGHT = { clip: 3, spill: 3, scroll: 3, overlap: 3, offscreen: 3, error: 5, focus: 2, contrast: 1, target: 1, stretch: 3, overflow: 3, tip: 3,
	twice: 3, echo: 3, tipsays: 1, noicon: 2, mute: 3, collide: 3, tile: 2, gap: 2, twochoice: 3, mixed: 2, count: 1, toast: 2, keys: 3, slow: 2, inplace: 3, draft: 5, carry: 3, esc: 3, back: 3, gutter: 3, steady: 3, resume: 5, keep: 5 };
const SELFTEST = process.argv.includes("--selftest");
const PASS = process.argv.find((a) => a.startsWith("--pass="))?.slice(7);
const out = process.argv.slice(2).find((a) => !a.startsWith("--")) ?? path.join(__dirname, "..", "..", "..", "build", "council", "lint");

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
			// A highlighted fragment can sit inside a clipped pill, a capped preview and a scrolling rail.
			// Its visible rectangle must fit all three, including when the rail is scrolled off screen.
			const clips = [];
			for (let clip = scroller(el); clip; clip = scroller(clip)) clips.push(clip.getBoundingClientRect());
			for (const r of range.getClientRects()) {
				if (r.width < 1 || r.height < 1) continue;
				let x1 = r.left, y1 = r.top, x2 = r.right, y2 = r.bottom;
				for (const box of clips) { x1 = Math.max(x1, box.left); y1 = Math.max(y1, box.top); x2 = Math.min(x2, box.right); y2 = Math.min(y2, box.bottom); }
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
			if (ix <= 2 || iy <= 2) continue;
			// Text behind an opaque popup list can still have its centre uncovered, so check the
			// intersection itself. Two labels inside the same list still need checking.
			const listA = a.el.closest(".gs-list, .dropdown-list"), listB = b.el.closest(".gs-list, .dropdown-list");
			if (listA !== listB) {
				const top = document.elementFromPoint(Math.max(a.x1, b.x1) + ix / 2, Math.max(a.y1, b.y1) + iy / 2);
				if ((listA ?? listB).contains(top)) continue;
			}
			found.push({ type: "overlap", el: name(a.el) + " × " + name(b.el), detail: `${Math.round(ix)}x${Math.round(iy)}px` });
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

// Design rules (docs/DESIGN-RULES.md): the user's standing objections a script can measure. Runs inside the page, on
// what is on screen now, with the pointer parked off the windows (a hover's fill is no tile).
//   twice     the same words twice in one row or head (a name in its pill and again in its sub-line)
//   echo      a row's words that its own icon's tooltip already says (Master or Sell beside the role's mark)
//   tipsays   a tooltip that only repeats its control's own words
//   noicon    a verb button with words but no icon (every verb shows its icon before its word)
//   mute      a dimmed control with no reason: disabled, or aria-disabled, and no tooltip
//   collide   one icon on two different verbs in one window (Clear categories and Remove from setup both a minus), or
//             one mark on two states (a display's used and unused as the same grey dot)
//   tile      an icon on a filled or framed tile of its own
//   gap       an empty band inside a window: no content across its whole width for over 2.5 rem
//   twochoice an open dropdown with one choice, or two that come down to on and off (that is a switch)
//   mixed     verbs side by side, or one under another, at different heights or type sizes
//   count     a count of 1,000 or more without its thousands grouped
//   toast     a notification with no icon
//   keys      number keys out of reading order, missing one, or twice ("1 2 4 what does 3 do?")
//   slow      a transition or animation over half a second
//   back      a Back that is a cross, or whose tooltip doesn't say where it goes ("Back to categories · Esc")
function rules() {
	const found = [];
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
		const t = (el.getAttribute?.("aria-label") || el.innerText || "").trim().replace(/\s+/g, " ").slice(0, 40);
		return el.tagName.toLowerCase() + cls + (t ? ` "${t}"` : "");
	};
	const add = (type, el, detail) => found.push({ type, el: name(el), detail });
	const norm = (s) => (s ?? "").replace(/[ \s]+/g, " ").replace(/[·…]+$/g, "").trim().toLowerCase();
	// What a tooltip names: the part before " · " (a key hint: "Rename · F2").
	const tipName = (t) => norm(String(t ?? "").split(" · ")[0]);
	// The visible words of an element: its text, without key hints (kbd), icons or what is hidden.
	const SKIP = "kbd, .key, svg, .name-mirror, [aria-hidden='true']:not(.ui-icon)";
	const leaves = (root) => {
		const out = [];
		const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT, { acceptNode: (n) => n.textContent.trim() ? NodeFilter.FILTER_ACCEPT : NodeFilter.FILTER_REJECT });
		for (let n; (n = walker.nextNode());) {
			const el = n.parentElement;
			if (!el || el.closest(SKIP) || !shown(el)) continue;
			const last = out[out.length - 1];
			if (last && last.el === el) last.text += " " + n.textContent; else out.push({ el, text: n.textContent });
		}
		return out.map((l) => ({ el: l.el, text: norm(l.text) })).filter((l) => l.text);
	};
	const words = (el) => leaves(el).map((l) => l.text).join(" ").trim();
	const icon = (el) => el.querySelector(":scope svg.ui-icon, :scope img, :scope svg:not(.ui-icon)");
	const dimmed = (el) => !!el.closest("[inert], .ask-dim, .gs-dim");
	const wins = [...document.querySelectorAll(".win")].filter((w) => !w.classList.contains("leaving") && shown(w));
	const ROW = "button, [role=option], .line, .list-row, .tree-row, .title-row, .item, .chip, .opt, .spot-result, .result";
	const DISMISS = new Set(["cancel", "no", "close", "discard", "back"]);
	// Words for one action: opening a container is Open or Look inside.
	const SAME = { look: "open", reapply: "use" };
	const isVerb = (b) => b.matches(".btn") && !b.matches(".disclosure, .setting, .dropdown-trigger, .close-x, .icon, .category-trigger, .opt-foot, .sale, .quota-name, [role=switch], [role=tab], [role=option]")
		&& !b.closest(".keybind, .stepper, .dropdown-list, .tabs, nav");

	// A row's parts: its words by the element that says them, a search's highlight (mark.hit, .typed) counted in its word's.
	const units = (row) => {
		const out = new Map();
		const walker = document.createTreeWalker(row, NodeFilter.SHOW_TEXT, { acceptNode: (n) => n.textContent.trim() ? NodeFilter.FILTER_ACCEPT : NodeFilter.FILTER_REJECT });
		for (let n; (n = walker.nextNode());) {
			let el = n.parentElement;
			if (!el || el.closest(SKIP) || el.closest(".hover-tip") || !shown(el)) continue;
			while (el !== row && el.matches("mark.hit, .typed")) el = el.parentElement;
			out.set(el, (out.get(el) ?? "") + n.textContent);
		}
		return [...out].map(([el, text]) => ({ el, text }));
	};
	const twice = new Set();
	for (const w of wins) {
		// twice: one row (or a head) says the same words twice, in two places.
		for (const row of w.querySelectorAll(ROW)) {
			if (!shown(row)) continue;
			const seen = new Map();
			for (const l of leaves(row)) {
				if (l.text.length < 3 || /^[\d\s,.:·%+\-×/]+$/.test(l.text) || l.el.closest(".hover-tip, .dropdown-list, mark.hit, .typed")) continue;  // a search's highlight is part of a word
				// Compare the complete highlighted names in units() below. Two instances of "Steel Pl"
				// around a highlighted "a" need not name the same piece.
				if (l.el.querySelector(":scope > mark.hit, :scope > .typed")) continue;
				const prev = seen.get(l.text);
				if (prev && prev !== l.el && !prev.contains(l.el) && !l.el.contains(prev)) { add("twice", row, `"${l.text}" shown twice`); twice.add(row); break; }
				seen.set(l.text, l.el);
			}
		}
		// twice, in pieces: a part's words with a search's highlight joined back in ("Dragonfly in a <mark>Jar</mark>"), each
		// " · " piece apart, so a sub line that repeats the name ("Plaque · Dragonfly in a Jar") counts (a search result's).
		for (const row of w.querySelectorAll(ROW)) {
			if (twice.has(row) || !shown(row)) continue;
			const seen = new Map();
			for (const u of units(row)) {
				for (const piece of u.text.split("·").map(norm)) {
					if (piece.length < 3 || /^[\d\s,.:%+\-×/]+$/.test(piece)) continue;
					const prev = seen.get(piece);
					if (prev && prev !== u.el && !prev.contains(u.el) && !u.el.contains(prev)) { add("twice", row, `"${piece}" shown twice`); break; }
					seen.set(piece, u.el);
				}
			}
		}
		// onesearch: a search field of its own (a tab's, a card's list): the manager's bar is the one search (DESIGN-RULES
		// 35). A picker's search (a sub-task), the filter builder's name and the spotlight's field are not one.
		for (const el of w.querySelectorAll(".search-box")) {
			if (!shown(el) || el.closest(".gs-field, .picker, .filter-builder, .spot-field")) continue;
			add("onesearch", el, "a search field of its own: the manager's search bar is the one search");
		}
		// echo: an icon whose tooltip names it, and beside it in the same row the same name in words.
		for (const el of w.querySelectorAll("[data-tip]")) {
			if (!shown(el) || words(el)) continue;
			const tip = tipName(el.dataset.tip);
			if (tip.length < 3) continue;
			const row = el.parentElement?.closest(ROW) ?? el.parentElement;
			if (!row) continue;
			for (const l of leaves(row)) {
				if (el.contains(l.el) || l.text.length < 3) continue;
				if (l.text === tip || tip.startsWith(l.text + " ")) { add("echo", row, `"${l.text}" in words beside an icon whose tip says "${el.dataset.tip}"`); break; }
			}
		}
		// tipsays: a tooltip that only repeats what its control already shows.
		for (const el of w.querySelectorAll("[data-tip]")) {
			if (!shown(el)) continue;
			const own = words(el);
			if (own && tipName(el.dataset.tip) === own) add("tipsays", el, `tip "${el.dataset.tip}" repeats its own words`);
		}
		for (const b of w.querySelectorAll("button")) {
			if (!shown(b) || dimmed(b)) continue;
			// noicon: a verb with words and no icon.
			if (isVerb(b) && words(b) && !icon(b)) add("noicon", b, "a verb with words but no icon");
			// mute: dimmed with no reason given.
			const off = b.disabled || b.getAttribute("aria-disabled") === "true";
			if (off && !b.dataset.tip && !b.closest("[data-tip]") && !b.closest(".stepper")) add("mute", b, "dimmed with no tooltip saying why");
		}
		// collide: the same icon on two verbs that are not the same action, in one window. Answers that only dismiss
		// (Cancel, No, Close, Discard) share the cross.
		const byIcon = new Map();
		for (const b of w.querySelectorAll("button")) {
			const svg = b.querySelector(":scope > svg.ui-icon, :scope > .trigger-icon > svg.ui-icon");
			if (!svg || !shown(b) || b.matches("[role=option], [role=tab]") || b.closest(".dropdown-list, .search-filters")) continue;
			const label = norm(words(b) || b.getAttribute("aria-label") || tipName(b.dataset.tip));
			// Recovery shortcuts start with a container name. They all perform the same action.
			const verb = b.matches(".recovery-notice") ? "recover" : SAME[label.split(" ")[0]] ?? label.split(" ")[0];
			if (!verb || DISMISS.has(verb)) continue;
			const key = svg.innerHTML.replace(/\s+/g, " ");
			if (!byIcon.has(key)) byIcon.set(key, new Map());
			byIcon.get(key).set(verb, b);
		}
		for (const verbs of byIcon.values()) if (verbs.size > 1) {
			const [first, second] = [...verbs.values()];
			add("collide", second, `same icon as "${norm(words(first) || first.getAttribute("aria-label"))}"`);
		}
		// ... and one mark on two states: an icon alone that a tooltip names (a display's state, a rail row's role).
		const byMark = new Map();
		for (const el of w.querySelectorAll("[data-tip]:not(button)")) {
			const svg = el.querySelector(":scope > svg.ui-icon, :scope > * > svg.ui-icon");
			if (!svg || words(el) || !shown(el) || el.querySelector("input")) continue;  // a search field's glass is no state
			let state = tipName(el.dataset.tip);
			// Item hits reuse the rail's three fill marks. Only the matching item tooltip is
			// equivalent for each mark. A missing item shown with a full ring must still collide.
			if (el.matches(".row-status")) {
				// Hover can give just the location. The accessible name always names the state.
				state = tipName(el.getAttribute("aria-label") || el.dataset.tip);
				const piece = svg.matches(".mark-full") ? "on it" : svg.matches(".mark-partial") ? "available" : svg.matches(".mark-empty") ? "missing" : null;
				if (piece && (state === "used by uniques" || (state === piece && el.closest(".gs-list, .spot-row, .pill")))) state = "used";
			}
			const key = svg.innerHTML.replace(/\s+/g, " ") + "|" + svg.getAttribute("class");
			if (!byMark.has(key)) byMark.set(key, new Map());
			byMark.get(key).set(state, el);
		}
		for (const states of byMark.values()) if (states.size > 1) {
			const [[a], [b, el]] = [...states];
			add("collide", el, `one mark for two states: "${a}" and "${b}"`);
		}
		// keys: the number keys read 1, 2, 3 ... top to bottom, left to right, with none missing or twice.
		const keys = [...w.querySelectorAll("kbd.key")].filter(shown)
			.map((k) => ({ k, r: k.getBoundingClientRect() }))
			.sort((a, b) => (Math.abs(a.r.top - b.r.top) > a.r.height ? a.r.top - b.r.top : a.r.left - b.r.left))
			.map(({ k }) => (k.textContent.trim() === "0" ? 10 : Number(k.textContent.trim())));
		// The home card follows the configured quick keys (PRISMA-UI §4). A disabled master loses
		// Open without shifting Sell onto its key. Still check the full sequence and reject duplicates.
		let expected = keys.map((_, i) => i + 1);
		if (w.matches(".card-win") && w.querySelector(".home-verbs")) {
			const bindings = homeKeys(store.home, store.home.containers[store.home.masterRow]);
			// Inline confirmation takes the place of the triggering verb, including its key.
			const asked = w.querySelector(".home-verbs .asked[data-key]")?.dataset.key;
			const hidden = asked === "0" ? 10 : Number(asked);
			expected = Object.values(bindings).filter((n) => Number.isInteger(n) && n !== hidden).sort((a, b) => a - b);
		} else if (w.querySelector(".inline-ask")) {
			// The same on any other card: one key may be gone with its verb, the rest keep theirs.
			const gone = expected.find((n) => !keys.includes(n)) ?? keys.length + 1;
			expected = [...expected, keys.length + 1].filter((n) => n !== gone);
		}
		if (keys.length !== expected.length || keys.some((n, i) => n !== expected[i] || n === keys[i - 1])) {
			add("keys", w, `keys read ${keys.join(" ")} in reading order, expected ${expected.join(" ")} without duplicates`);
		}
		// slow: a fade or a move longer than half a second.
		for (const e of w.querySelectorAll("*")) {
			const cs = getComputedStyle(e);
			const secs = (v) => Math.max(0, ...v.split(",").map((t) => (t.trim().endsWith("ms") ? parseFloat(t) / 1000 : parseFloat(t) || 0)));
			const longest = Math.max(secs(cs.transitionDuration) + secs(cs.transitionDelay), cs.animationIterationCount === "infinite" ? 0 : secs(cs.animationDuration) + secs(cs.animationDelay));
			if (longest > 0.5) { add("slow", e, `${Math.round(longest * 1000)} ms: half a second at most`); break; }
		}
		// tile: an icon drawn on a box of its own (a fill or a frame around the icon alone).
		for (const ic of w.querySelectorAll("svg.ui-icon, svg.kind-icon, .kind-tile, .icon-slot, img:not(.brand)")) {
			if (!shown(ic)) continue;
			for (const e of [ic, ic.parentElement]) {
				if (!e || e.matches("button, .btn, .chip, .item, .opt, .field, .search, .dropdown-trigger, .win, .toast") || (e !== ic && (e.childElementCount !== 1 || words(e)))) continue;
				const cs = getComputedStyle(e);
				const bg = cs.backgroundColor.match(/[\d.]+/g)?.map(Number) ?? [0, 0, 0, 0];
				const filled = (bg.length > 3 ? bg[3] : 1) > 0.02;
				const framed = parseFloat(cs.borderTopWidth) > 0 && !/transparent|rgba\(\d+, \d+, \d+, 0\)/.test(cs.borderTopColor) && cs.borderTopStyle !== "none";
				if (filled || framed) { add("tile", e, `an icon on a ${filled ? "filled" : "framed"} tile`); break; }
			}
		}
		// twochoice: an open single-choice list with one choice, or two where one is the "off" of the other.
		// A combobox can legitimately have a single match. Its results never set a preference.
		for (const list of w.querySelectorAll(".dropdown-list:not(.filter-list):not(.gs-list)")) {
			if (!shown(list)) continue;
			const opts = [...list.querySelectorAll("[role=option]")].map((o) => words(o));
			if (opts.length === 1 || (opts.length === 2 && opts.some((o) => /^(off|on|none|no|yes|never|always|disabled|enabled|hide|show)\b/.test(o))))
				add("twochoice", list, `${opts.length} choice${opts.length > 1 ? "s" : ""} (${opts.join(" / ")}): a switch, not a dropdown`);
		}
		// mixed: verbs in one group (siblings) at different heights or type sizes.
		const groups = new Set();
		for (const b of w.querySelectorAll("button.btn")) if (isVerb(b) && shown(b) && !b.matches(".wrap")) groups.add(b.parentElement);
		for (const g of groups) {
			const verbs = [...g.children].filter((b) => b.matches("button.btn") && isVerb(b) && shown(b) && !b.matches(".wrap"));
			if (verbs.length < 2) continue;
			const h = verbs.map((b) => b.getBoundingClientRect().height), f = verbs.map((b) => parseFloat(getComputedStyle(b).fontSize));
			if (Math.max(...h) - Math.min(...h) > 2.5 || Math.max(...f) - Math.min(...f) > 0.5)
				add("mixed", g, `verbs at ${[...new Set(h.map(Math.round))].join("/")} px tall, ${[...new Set(f.map((x) => x.toFixed(1)))].join("/")} px type`);
		}
		// count: a number of 1,000 or more shown without its grouping (not a year, a date, a time, a form id or a key).
		for (const l of leaves(w)) {
			if (l.el.closest("input, kbd, .diag, code, .keybind") || /\d{4}-\d\d-\d\d/.test(l.text)) continue;
			const big = (l.text.match(/(?<![\w.,:#\-\/|])\d{4,}(?![\w,.:\-])/g) ?? []).filter((t) => !(t.length === 4 && +t >= 1900 && +t <= 2100));
			if (big.length) add("count", l.el, `"${big[0]}": group thousands ("10,005")`);
		}
		// gap: an empty band across the whole window. Content: text, icons, images, fields, switches, framed controls.
		const rem = parseFloat(getComputedStyle(document.documentElement).fontSize) || 16;
		const wr = w.getBoundingClientRect();
		const bands = [];
		const clipTo = (r, el) => {
			let y1 = r.top, y2 = r.bottom;
			for (let e = el.parentElement; e && e !== w.parentElement; e = e.parentElement) {
				if (!/(auto|scroll|hidden|clip)/.test(getComputedStyle(e).overflowY)) continue;
				const b = e.getBoundingClientRect();
				y1 = Math.max(y1, b.top); y2 = Math.min(y2, b.bottom);
			}
			return [Math.max(y1, wr.top), Math.min(y2, wr.bottom)];
		};
		const walker = document.createTreeWalker(w, NodeFilter.SHOW_TEXT, { acceptNode: (n) => n.textContent.trim() ? NodeFilter.FILTER_ACCEPT : NodeFilter.FILTER_REJECT });
		for (let n; (n = walker.nextNode());) {
			const el = n.parentElement;
			if (!el || !shown(el) || el.closest(".hover-tip")) continue;
			const range = document.createRange();
			range.selectNodeContents(n);
			for (const r of range.getClientRects()) if (r.height >= 1) { const [a, b] = clipTo(r, el); if (b - a >= 1) bands.push([a, b]); }
		}
		for (const el of w.querySelectorAll("svg, img, input, [role=switch], .dropdown-trigger, .field, .search, .chip, .switch, .keybind .btn")) {
			if (!shown(el) || el.closest(".grip")) continue;
			const [a, b] = clipTo(el.getBoundingClientRect(), el);
			if (b - a >= 1) bands.push([a, b]);
		}
		bands.sort((a, b) => a[0] - b[0]);
		let end = null;
		for (const [a, b] of bands) {
			if (end != null && a - end > 2.5 * rem) {
				add("gap", w, `${Math.round(a - end)} px (${((a - end) / rem).toFixed(1)} rem) empty across the window at y ${Math.round(end - wr.top)}`);
			}
			end = end == null ? b : Math.max(end, b);
		}
	}
	// gutter: no invisible padding at a window's sides ("there's invisible padding on the sides of the main menu, why").
	// The frame (.win) is its window's box, so no transparent margin takes clicks, and the corner grip is inside it; in the
	// manager the head, the tabs' words, the rail's rows and the pane share one side inset (--inset).
	for (const w of wins) {
		const win = [...w.children].find((c) => !c.matches(".grip, .ghosts"));
		if (!win) continue;
		const wr = w.getBoundingClientRect(), r = win.getBoundingClientRect();
		const margin = Math.max(r.left - wr.left, wr.right - r.right, r.top - wr.top, wr.bottom - r.bottom);
		if (margin > 1) add("gutter", w, `the frame is ${Math.round(margin)}px bigger than its window: an invisible margin that takes clicks`);
		const grip = w.querySelector(":scope > .grip");
		if (grip && shown(grip)) {
			const g = grip.getBoundingClientRect();
			if (g.left < r.left - 1 || g.top < r.top - 1 || g.right > r.right + 1 || g.bottom > r.bottom + 1) add("gutter", grip, "the corner grip reaches past its window's edge");
		}
		const m = w.querySelector(":scope > .manager");
		if (!m) continue;
		const pad = (el, side) => (el && shown(el) ? parseFloat(getComputedStyle(el)["padding" + side]) : null);
		const head = m.querySelector(".manager-head");
		const inset = pad(head, "Left");
		if (inset == null) continue;
		const tab = m.querySelector(".tabs > .tab");
		const sides = [[head, "the head's right", pad(head, "Right")], [tab, "the tabs' words", tab && shown(tab) ? pad(m.querySelector(".tabs"), "Left") + pad(tab, "Left") : null],
			[m.querySelector(".rail .item"), "the rail's rows", pad(m.querySelector(".rail .item"), "Left")],
			[m.querySelector(".detail"), "the pane's left", pad(m.querySelector(".detail"), "Left")], [m.querySelector(".detail"), "the pane's right", pad(m.querySelector(".detail"), "Right")]];
		for (const [el, what, v] of sides) if (v != null && Math.abs(v - inset) > 1) add("gutter", el, `${what} inset ${Math.round(v)}px, the head's left ${Math.round(inset)}px: one side inset`);
	}
	// back: Back is the arrow, never the cross (that is Cancel), and its tip names where it goes (BackBtn).
	for (const w of wins) for (const b of w.querySelectorAll("button")) {
		if (!shown(b) || dimmed(b)) continue;
		const named = norm(words(b) || b.getAttribute("aria-label")) === "back";
		if (!named) continue;
		if (!b.querySelector('svg.ui-icon path[d^="M6 16 H26"]')) add("back", b, "a Back without the back arrow (a cross is Cancel)");
		if (!/^back to \S/.test(tipName(b.dataset.tip))) add("back", b, `tip "${b.dataset.tip ?? ""}" doesn't say where Back goes`);
	}
	// toast: every notification carries an icon (§4.3).
	for (const t of document.querySelectorAll(".toast")) if (shown(t) && !t.classList.contains("leaving") && !t.querySelector("svg")) add("toast", t, "a notification with no icon");
	// toast: and none covers a window (the stack stands in a free corner, §4.3).
	const winBoxes = wins.map((w) => w.getBoundingClientRect());
	for (const t of document.querySelectorAll(".toast")) {
		if (!shown(t) || t.classList.contains("leaving")) continue;
		const r = t.getBoundingClientRect();
		if (winBoxes.some((b) => r.left < b.right - 1 && r.right > b.left + 1 && r.top < b.bottom - 1 && r.bottom > b.top + 1)) add("toast", t, "a notification over a window");
	}
	return found;
}

// Flows: rules that only show over a step, checked by doing the step (docs/DESIGN-RULES.md).
//   inplace   a question or a name edit swaps the window's content or moves it, instead of opening at its verb with the
//             rest dimmed where it stood ("transitions to different menus kept to a minimum")
//   draft     a category ticked in the picker is sent before ✓ (Apply)
//   carry     categories ticked in the picker are not in the Advanced builder it opens
//   esc       Esc does not close the open sub-task first (a picker, a question, a name edit), or then the menu
//   back      Back from a view that replaced another (the filter builder) doesn't bring that view back as it was left:
//             its draft ticks, focus on what opened it, and the builder's edits waiting for the next Advanced
//   keep      a keep rule's count edited, then another fold clicked: more than one save, or a save that drops rules
//             the player didn't remove or is sent as clearing them
// What a window shows: its visible words (dimmed counts as shown), and where it stands.
function windowWords() {
	const w = [...document.querySelectorAll(".win:not(.leaving)")].pop();
	if (!w) return null;
	const r = w.getBoundingClientRect();
	const words = [];
	const walker = document.createTreeWalker(w, NodeFilter.SHOW_TEXT, { acceptNode: (n) => n.textContent.trim() ? NodeFilter.FILTER_ACCEPT : NodeFilter.FILTER_REJECT });
	for (let n; (n = walker.nextNode());) {
		let ok = !!n.parentElement && !n.parentElement.closest("kbd, .hover-tip, .name-mirror, [data-lint-row], .inline-ask, .ask-row");
		for (let e = n.parentElement; ok && e && e !== document.body; e = e.parentElement) {
			const cs = getComputedStyle(e);
			if (cs.display === "none" || cs.visibility === "hidden") ok = false;
		}
		if (ok && n.parentElement.getClientRects().length) words.push(n.textContent.trim().replace(/\s+/g, " "));
	}
	return { x: r.left, y: r.top, w: r.width, h: r.height, words };
}

// `trigger`: the verb's selector. Its row (the foot, the chip row, a line, its own verb row) may turn into the question;
// everything else must stay, dimmed where it stood.
async function inPlace(p, label, open, trigger) {
	await open();
	await p.mouse.move(0, 0);
	await p.waitForTimeout(300);
	const t = (typeof trigger === "string" ? p.locator(trigger) : trigger).first();
	await t.evaluate((el) => (el.closest(".card-foot, .category-control, .line, .title-row, .save-row, .retrieve, .confirm-row, .named") ?? el).setAttribute("data-lint-row", ""));
	const before = await p.evaluate(windowWords);
	await t.click();
	await p.waitForTimeout(450);
	const after = await p.evaluate(windowWords);
	const found = [];
	if (!before || !after) return [{ type: "inplace", el: label, detail: "the window went away" }];
	const left = new Map();
	for (const t of after.words) left.set(t, (left.get(t) ?? 0) + 1);
	let kept = 0;
	for (const t of before.words) if (left.get(t)) { kept++; left.set(t, left.get(t) - 1); }
	if (kept < 0.6 * before.words.length) found.push({ type: "inplace", el: label, detail: `${before.words.length - kept} of ${before.words.length} runs of words gone: the window's content was swapped` });
	if (Math.abs(after.x - before.x) > 4 || Math.abs(after.y - before.y) > 4) found.push({ type: "inplace", el: label, detail: `the window moved ${Math.round(after.x - before.x)},${Math.round(after.y - before.y)} px` });
	if (Math.abs(after.h - before.h) > 0.6 * before.h) found.push({ type: "inplace", el: label, detail: `the window's height went ${Math.round(before.h)} → ${Math.round(after.h)} px` });
	await p.evaluate(() => document.querySelectorAll("[data-lint-row]").forEach((e) => e.removeAttribute("data-lint-row")));
	return found;
}

const CATEGORY_ACTS = /"a":"(changeCategories|toggleCategory|changeDisplayCategories|toggleDisplayCategory)"/;
async function draftCheck(s, p) {
	const found = [];
	await s.open("container");
	await p.click(".win .category-trigger");
	const sent = s.acts().length;
	const box = p.locator(".win .picker .opt[role=checkbox][aria-checked='false']").first();
	await box.click();
	await p.waitForTimeout(250);
	if (s.acts().slice(sent).some((a) => CATEGORY_ACTS.test(a))) found.push({ type: "draft", el: "category picker", detail: "a tick was sent before ✓" });
	const apply = p.locator(".win .picker-exit.apply");
	if (!(await apply.count())) found.push({ type: "draft", el: "category picker", detail: "no lit ✓ (Apply) after a tick" });
	else {
		await apply.first().click();
		await p.waitForTimeout(250);
		if (!s.acts().slice(sent).some((a) => CATEGORY_ACTS.test(a))) found.push({ type: "draft", el: "category picker", detail: "✓ sent nothing" });
	}
	return found;
}

// Ticks `tick` (a root category's name) in the picker and opens Advanced: the builder must show it.
async function carryCheck(s, p, tick = "Books", expect = tick) {
	await s.open("container");
	await p.click(".win .category-trigger");
	await p.locator(".win .picker .opt[role=checkbox]", { hasText: new RegExp(`^\\s*${tick}\\s*$`) }).first().click();
	await p.click('.win .search-filter[aria-label="Advanced"]');
	await p.waitForTimeout(300);
	const shown = await p.evaluate((w) => {
		const b = document.querySelector(".win .picker");
		const values = [...(b?.querySelectorAll("input, button, .chip, .filter-value") ?? [])].map((e) => (e.value ?? "") + " " + (e.innerText ?? "")).join(" ");
		return new RegExp(`\\b${w}\\b`, "i").test(values);
	}, expect);
	return shown ? [] : [{ type: "carry", el: "category picker → Advanced", detail: `"${expect}" ticked, but the builder doesn't show it` }];
}

// Back: the picker's tick, then Advanced, a name typed, then Back. The tree comes back with the tick still waiting
// (Apply lit), focus on Advanced, and Advanced again shows the name typed.
async function backCheck(s, p) {
	await s.open("container");
	await p.click(".win .category-trigger");
	await p.locator(".win .picker .opt[role=checkbox][aria-checked='false']").first().click();
	await p.click('.win .search-filter[aria-label="Advanced"]');
	await p.waitForTimeout(250);
	const name = p.locator(".win .filter-builder .search-box input");
	if (!(await name.count())) return [{ type: "back", el: "filter builder", detail: "Advanced opened no builder" }];
	await name.fill("Lint draft");
	const back = p.locator(".win .filter-builder .btn.back");
	if (!(await back.count())) return [{ type: "back", el: "filter builder", detail: "no Back on a view that replaced the picker" }];
	await back.first().click();
	await p.waitForTimeout(350);
	const found = [];
	const state = await p.evaluate(() => ({ tree: !!document.querySelector(".win .picker .options"), apply: !!document.querySelector(".win .picker-exit.apply"),
		focus: document.activeElement?.getAttribute("aria-label") ?? "" }));
	if (!state.tree) return [{ type: "back", el: "filter builder", detail: "Back didn't bring the category tree back" }];
	if (!state.apply) found.push({ type: "back", el: "filter builder", detail: "Back lost the picker's ticks" });
	if (state.focus !== "Advanced") found.push({ type: "back", el: "filter builder", detail: `focus after Back on "${state.focus}", not Advanced` });
	await p.click('.win .search-filter[aria-label="Advanced"]');
	await p.waitForTimeout(250);
	if ((await name.inputValue().catch(() => "")) !== "Lint draft") found.push({ type: "back", el: "filter builder", detail: "Back threw away the builder's edits" });
	return found;
}

// Resume (the user's rule, 2026-12-10: "when exiting menu and going back in, PUT ME BACK WHERE I LEFT OFF"): Dress by hand
// from the manager's Displays tab hands over to the game; the menu opened again, after a changed snapshot (the rows in
// another order), is on the same tab and row with focus on the verb that left. Esc, then the hotkey's long press: the
// same row. A hand-off, then a card asked for on another thing: that card opens, not the hand-off.
async function resumeCheck(s, p) {
	const el = "manager Displays";
	const state = () => p.evaluate(() => {
		const on = document.querySelector(".win .rail-list .item.on");
		return { open: !!document.querySelector(".win:not(.leaving)"), tab: document.querySelector(".win nav.tabs .tab.on")?.textContent.trim() ?? "",
			row: (on?.querySelector(".row-name") ?? on?.querySelector(".name"))?.textContent.trim() ?? "", focus: document.activeElement?.textContent?.trim() ?? "",
			title: document.querySelector(".win .card-head")?.textContent.trim() ?? "" };
	});
	const dressByHand = async () => {
		await p.locator(".win button", { hasText: "Dress by hand" }).first().click();
		await p.waitForTimeout(300);
		return !(await state()).open;
	};
	const reopen = async (fixture) => { await p.evaluate((f) => window.previewOpen(f), fixture); await p.waitForTimeout(450); return state(); };
	await s.open("manager");
	await p.locator(".win nav.tabs button", { hasText: "Displays" }).first().click();
	await p.waitForTimeout(350);
	const group = p.locator(".win .rail-list .group", { hasText: "Mannequins" }).first();
	if (await group.getAttribute("aria-expanded") === "false") await group.click();
	await p.locator(".win .rail-list .item", { hasText: "Mannequin 1" }).first().click();
	await p.waitForTimeout(300);
	if (!(await dressByHand())) return [{ type: "resume", el, detail: "Dress by hand didn't hand over to the game (the menu stayed open)" }];
	// The game changed things while its menu was up: the next snapshot lists the rows in another order.
	await p.evaluate(() => { const r = window.dovaReceive; window.dovaReceive = (m) => { const o = typeof m === "string" ? JSON.parse(m) : m;
		if (o?.t === "displays" && o.data?.rows) o.data = { ...o.data, rows: [...o.data.rows].reverse() }; return r(JSON.stringify(o)); }; });
	const found = [];
	const back = await reopen("manager");
	if (back.tab !== "Displays") found.push({ type: "resume", el, detail: `reopened on the ${back.tab || "(no)"} tab, not Displays` });
	if (back.row !== "Mannequin 1") found.push({ type: "resume", el, detail: `reopened on "${back.row || "(nothing)"}", not Mannequin 1` });
	if (!back.focus.includes("Dress by hand")) found.push({ type: "resume", el, detail: `focus on "${back.focus.slice(0, 40)}" after the hand-off, not Dress by hand` });
	for (let k = 0; k < 3 && (await state()).open; k++) { await p.evaluate(() => window.dovaReceive({ t: "escape" })); await p.waitForTimeout(300); }
	const again = await reopen("manager");
	if (again.row !== "Mannequin 1") found.push({ type: "resume", el, detail: `Esc, then the long press: on "${again.row || "(nothing)"}", not Mannequin 1` });
	if (await dressByHand()) {
		const other = await reopen("mannequinOff");
		if (!other.title.includes("Mannequin 2")) found.push({ type: "resume", el, detail: "a card asked for on Mannequin 2 after a hand-off opened the hand-off instead" });
	}
	return found;
}

// Gutter, by dragging: a window dragged into a screen corner touches both of that corner's edges, and the manager sized
// as far as it goes fills the screen (1px for the saved size's quarter-rem rounding). No room is kept round a window.
// Its edges size it from inside its border: the edge pulled moves, the opposite one stays (a card and a question: their
// sides; the manager: every edge, here the left and the top). With the window in a corner, no notification covers it.
async function edgeCheck(s, p, card, head, frame) {
	await p.evaluate(() => { try { localStorage.removeItem("dovaLayout"); } catch {} });  // from the default place, not a size an earlier state saved
	await s.open(card);
	const found = [];
	const box = () => p.evaluate((sel) => { const r = [...document.querySelectorAll(sel)].find((e) => !e.closest(".ghosts")).getBoundingClientRect();
		return { l: r.left, t: r.top, r: r.right, b: r.bottom }; }, `.win > ${frame}`);
	const gaps = async () => { const r = await box(); return { left: r.l, top: r.t, right: s.page.viewportSize().width - r.r, bottom: s.page.viewportSize().height - r.b }; };
	const pull = async (x, y, dx, dy) => { await p.mouse.move(x, y); await p.mouse.down(); await p.mouse.move(x + dx, y + dy, { steps: 6 }); await p.mouse.up(); await p.waitForTimeout(200); };
	for (const side of card === "manager" ? ["left", "top"] : ["left"]) {
		const a = await box();
		if (side === "left") await pull(a.l + 2, (a.t + a.b) / 2 + 3, -40, 0); else await pull((a.l + a.r) / 2 + 37, a.t + 2, 0, -40);
		const b = await box();
		const moved = side === "left" ? a.l - b.l : a.t - b.t, kept = side === "left" ? Math.abs(b.r - a.r) : Math.abs(b.b - a.b);
		if (moved < 36 || kept > 2) found.push({ type: "gutter", el: `${card} window`, detail: `its ${side} edge pulled 40px out: it moved ${Math.round(moved)}px, the opposite edge ${Math.round(kept)}px` });
	}
	const drag = async (sel, d) => { const b = await p.locator(sel).last().boundingBox(); const x = b.x + Math.min(40, b.width / 2), y = b.y + b.height / 2;
		await p.mouse.move(x, y); await p.mouse.down(); await p.mouse.move(x + d, y + d, { steps: 8 }); await p.mouse.up(); await p.waitForTimeout(200); };
	const check = (g, sides, how, slack) => { for (const side of sides) if (g[side] > slack) found.push({ type: "gutter", el: `${card} window`, detail: `${how}, it stops ${Math.round(g[side])}px from the screen's ${side}` }); };
	const toasts = async (how) => {
		await p.evaluate(() => window.previewNotices?.(0, 3));
		await p.waitForTimeout(350);
		const over = await p.evaluate(() => { const w = [...document.querySelectorAll(".win")].filter((e) => !e.closest(".ghosts") && !e.matches(".leaving, .behind")).map((e) => e.getBoundingClientRect());
			return [...document.querySelectorAll(".toasts > .toast")].some((t) => { const r = t.getBoundingClientRect(); return w.some((b) => r.left < b.right && r.right > b.left && r.top < b.bottom && r.bottom > b.top); }); });
		if (over) found.push({ type: "toast", el: `${card} window`, detail: `${how}, a notification covers it` });
	};
	await drag(`.win ${head}`, -5000);
	check(await gaps(), ["left", "top"], "dragged to the top left", 0.5);
	await toasts("dragged to the top left");
	await drag(`.win ${head}`, 5000);
	check(await gaps(), ["right", "bottom"], "dragged to the bottom right", 0.5);
	await toasts("dragged to the bottom right");
	if (card === "manager") {
		await drag(`.win ${head}`, -5000);
		await drag(".win .grip", 5000);
		check(await gaps(), ["right", "bottom"], "sized as far as it goes", 1.5);
	}
	await p.evaluate(() => { try { localStorage.removeItem("dovaLayout"); } catch {} });  // the next state opens at the default place
	return found;
}

// Esc: the sub-task first, the window stays; then the menu closes.
// Keep (the 2026-12-10 data loss: a count edited, another fold clicked, the home's rules gone): in the Home tab's keep
// rules, a restock target's count stepped up and another fold clicked. One save, it carries every rule shown before
// (Keep, Never, Restock) with the new count, and it isn't marked as the player clearing them.
async function keepCheck(s, p) {
	const el = "manager Home keep rules";
	await s.open("manager");
	await p.locator("nav.tabs button", { hasText: "Home" }).first().click();
	await p.click(".win .fold > [data-fold='keep']");
	await p.waitForTimeout(300);
	const shown = await p.locator(".win .keep-list .chips > .chip").count();
	const chip = p.locator(".win .restock-targets .chip-open").first();
	if (!(await chip.count())) return [{ type: "keep", el, detail: "no restock target's count to edit" }];
	await chip.click();
	await p.waitForTimeout(200);
	for (let i = 0; i < 3; i++) await p.keyboard.press("ArrowUp");
	const sent = s.acts().length;
	await p.click(".win .fold > [data-fold='selling']");
	await p.waitForTimeout(500);
	const saves = s.acts().slice(sent).map((a) => JSON.parse(a)).filter((m) => m.a === "setKeep");
	if (saves.length !== 1) return [{ type: "keep", el, detail: `${saves.length} saves for one count edit (one expected)` }];
	const [m] = saves;
	const rules = ["always", "never", "restock"].reduce((n, k) => n + (m.keep?.[k]?.length ?? 0), 0);
	const found = [];
	if (rules < shown) found.push({ type: "keep", el, detail: `the save carries ${rules} of the ${shown} rules shown` });
	if (m.clear) found.push({ type: "keep", el, detail: "a count edit was sent as clearing the rules" });
	return found;
}

async function escCheck(s, p, label, open, step, gone) {
	await open();
	await step();
	await p.waitForTimeout(300);
	const esc = () => p.evaluate(() => window.dovaReceive({ t: "escape" }));
	await esc();
	await p.waitForTimeout(350);
	const found = [];
	const winOpen = () => p.evaluate(() => !!document.querySelector(".win:not(.leaving)"));
	if (!(await winOpen())) found.push({ type: "esc", el: label, detail: "the first Esc closed the menu, not the sub-task" });
	else if (!(await p.evaluate(gone))) found.push({ type: "esc", el: label, detail: "the first Esc left the sub-task open" });
	else {
		await esc();
		await p.waitForTimeout(350);
		if (await winOpen()) found.push({ type: "esc", el: label, detail: "the second Esc didn't close the menu" });
	}
	return found;
}

// steady: the manager's search bar used (DESIGN-RULES 30, "nothing jumps"; the user, 2026-12-11: "the search bar moving
// around in the main menu when being used"). From the idle magnifier through opening, focusing, typing (suggestions and
// counts), clearing and closing: the bar, its field and icons, every tab, the head, the X and the pane under the tabs keep
// their boxes to half a pixel, at the manager's default size and dragged to its least width (where the row has no slack).
async function steadyCheck(s, p, tab, narrow) {
	await p.evaluate(() => { try { localStorage.removeItem("dovaLayout"); } catch {} });
	await s.open("manager");
	await p.locator("nav.tabs button", { hasText: tab }).first().click();
	if (narrow) {
		const g = await p.locator(".manager-win .grip").last().boundingBox();
		await p.mouse.move(g.x + g.width / 2, g.y + g.height / 2); await p.mouse.down();
		await p.mouse.move(g.x - 3000, g.y + g.height / 2, { steps: 8 }); await p.mouse.up();
	}
	const label = `manager search ${tab}${narrow ? " at its least width" : ""}`;
	const boxes = () => p.evaluate(() => {
		const out = {};
		const put = (k, el) => { if (!el) return; const r = el.getBoundingClientRect(); out[k] = [r.left, r.top, r.width, r.height]; };
		const bar = document.querySelector(".gs-field");
		put("the bar", bar);
		put("its field", bar?.querySelector("input"));
		put("its magnifier", document.querySelector(".tab-search > .ui-icon, .gs-field label > .ui-icon"));
		put("its globe", bar?.querySelector(".search-filter.scope"));
		put("its ×", bar?.querySelector('.search-filter[aria-label="Close search"]'));
		document.querySelectorAll(".manager nav.tabs > .tab").forEach((t) => put(`the ${t.querySelector(".tab-name")?.textContent ?? t.textContent} tab`, t));
		put("the head", document.querySelector(".manager-head"));
		put("the window's X", document.querySelector(".manager-head .close-x"));
		put("the pane", document.querySelector(".manager > nav.tabs")?.nextElementSibling);
		return out;
	});
	// Left: the chosen tab clicked (focus goes to it, nothing else changes; a press on the head or the pane keeps the field's focus).
	const away = async () => { await p.click(".manager nav.tabs > .tab.on"); await p.waitForTimeout(250);
		if (await p.evaluate(() => !!document.activeElement?.closest(".gs-field"))) throw new Error("steady: the field kept the focus"); };
	const field = async () => { const b = await p.locator(".gs-field input").boundingBox(); await p.mouse.click(b.x + Math.min(48, b.width / 4), b.y + b.height / 2); await p.waitForTimeout(250); };
	const idle = await boxes();
	if (!idle["its magnifier"]) throw new Error("steady: missing idle magnifier");
	const found = [];
	const seen = new Set();
	const compare = async (state, baseline) => {
		const now = await boxes();
		for (const [k, a] of Object.entries(baseline)) {
			const b = now[k];
			if (seen.has(k) || (b && a.every((v, i) => Math.abs(v - b[i]) <= 0.5))) continue;
			seen.add(k);
			found.push({ type: "steady", el: `${label}: ${k}`, detail: b ? `${state}, it went from ${a.map(Math.round).join(",")} to ${b.map(Math.round).join(",")} (x,y,w,h)` : `${state}, it went away` });
		}
		return now;
	};
	await p.click(".tab-search");
	await p.waitForTimeout(300);
	const opened = await compare("opened", idle);
	await away();
	await compare("blurred", opened);
	await field();
	await compare("focused", opened);
	await p.keyboard.type("ir");
	await p.waitForTimeout(350);
	await compare("typed into, its suggestions open", opened);
	for (let i = 0; i < 2; i++) await p.keyboard.press("Backspace");
	await p.waitForTimeout(250);
	await compare("cleared", opened);
	await away();
	await compare("left", opened);
	await p.click('.gs-field [aria-label="Close search"]');
	await p.waitForSelector(".tab-search");
	await compare("closed", idle);
	await p.evaluate(() => { try { localStorage.removeItem("dovaLayout"); } catch {} });  // the next state opens at the default size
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

// --selftest: plants one fault per design rule in a real card and checks that each finding fires on it (and that the
// clean card gives none of them), so a 0 is a real 0. The older checks were planted by hand (docs/UI-COUNCIL.md).
async function selftest() {
	const s = await kit.start({ width: 1920, height: 1080 });
	const p = s.page;
	const result = [];
	const expect = (type, f) => result.push({ type, ok: f.some((x) => x.type === type), got: f.filter((x) => x.type === type).map((x) => x.el + " | " + x.detail)[0] });
	await s.open("container");
	await p.mouse.move(0, 0);
	const clean = await p.evaluate(rules);
	// Plant: every fault in the card's body, each built from the page's own parts.
	await p.evaluate(() => {
		const body = document.querySelector(".win .card-body");
		const open = document.querySelector(".win .card-foot .btn.iconed svg")?.outerHTML ?? "";
		const art = (d) => `<svg class="ui-icon" viewBox="0 0 32 32" aria-hidden="true"><path d="${d}" /></svg>`;
		body.insertAdjacentHTML("beforeend", `<div data-planted>
			<div class="line"><span class="label">Ebony Sword</span><span class="grow muted">Ebony Sword</span></div>
			<button class="spot-row"><span class="spot-label">Dragonfly in a <mark class="hit">Jar</mark></span><span class="spot-sub">Plaque · Dragonfly in a Jar</span></button>
			<div class="search-box"><label data-tip="Find"><input class="search" aria-label="Find" /></label></div>
			<button class="item"><span class="name">Satchel</span><span class="muted">Sell</span><span data-tip="Sell chest">${art("M4 4 H28 V28 H4 Z")}</span></button>
			<button class="btn iconed" data-tip="Deposit">${art("M5 5 L27 27")}Deposit</button>
			<button class="btn">Sort now</button>
			<button class="btn iconed" disabled>${art("M6 6 L26 6")}Save</button>
			<button class="btn iconed">${open}Retrieve</button>
			<span style="display:inline-flex;background:#333;border-radius:4px">${art("M8 8 L24 24")}</span>
			<div style="height:6rem"></div><div class="line"><span class="label">After the band</span></div>
			<div class="dropdown-list" role="listbox"><button role="option">Off</button><button role="option">On</button></div>
			<div class="verbs"><button class="btn iconed" style="height:1.5rem">${art("M3 3 L9 9")}Restock</button><button class="btn iconed">${art("M3 9 L9 3")}Sell all</button></div>
			<div class="line"><span class="label">Retrieve 10005 items</span></div>
			<div class="line"><span data-tip="Used · full">${art("M1 1 L31 31")}</span><span data-tip="Not used">${art("M1 1 L31 31")}</span></div>
			<div class="verbs"><button class="btn iconed" data-key="5"><kbd class="key">5</kbd>${art("M2 2 L4 4")}Late</button></div>
			<div style="transition: opacity 900ms">Slow</div>
			<button class="btn iconed" data-tip="Back · Esc">${art("M8 8 L24 24 M24 8 L8 24")}Back</button></div>`);
		const toasts = document.querySelector(".toasts") ?? document.body;
		toasts.insertAdjacentHTML("beforeend", `<div class="toast" data-planted>Moved 3 items</div>`);
		const w = document.querySelector(".win").getBoundingClientRect();
		toasts.insertAdjacentHTML("beforeend", `<div class="toast" data-planted style="position: fixed; left: ${w.left + 16}px; top: ${w.top + 16}px">${art("M4 16 H28")}<span>Over the card</span></div>`);
	});
	await p.waitForTimeout(400);  // past the fade-ins
	const planted = await p.evaluate(rules);
	for (const t of ["twice", "echo", "tipsays", "noicon", "mute", "collide", "tile", "gap", "twochoice", "mixed", "count", "toast", "keys", "slow", "back", "onesearch"]) expect(t, planted);
	expect("collide", planted.filter((x) => /two states/.test(x.detail)));  // the state-mark half
	expect("twice", planted.filter((x) => /dragonfly/.test(x.detail)));  // a sub line's piece, past a search's highlight
	expect("toast", planted.filter((x) => /over a window/.test(x.detail)));  // a notification over the card
	// gutter at rest: a frame with a transparent margin round its window, then a manager pane on an inset of its own.
	await p.evaluate(() => { document.querySelector(".win").style.padding = "0 8px"; });
	expect("gutter", (await p.evaluate(rules)).filter((x) => /frame/.test(x.detail)));
	await s.open("manager");
	await p.evaluate(() => { document.querySelector(".win .detail").style.paddingLeft = "2.5rem"; });
	expect("gutter", (await p.evaluate(rules)).filter((x) => /inset/.test(x.detail)));
	// Flows: each check run against a page made to break its rule.
	const broken = async (label, plant, check) => { await plant(); const f = await check(); expect(label, f); };
	await broken("inplace", async () => {}, () => inPlace(p, "planted swap", async () => {
		await s.open("container");
		// The verb replaces the whole body with its question: a view swap.
		await p.evaluate(() => document.querySelector(".win .clear-categories").addEventListener("click", () => {
			const b = document.querySelector(".win .card-body"); b.innerHTML = "<div>Clear everything?</div>"; document.querySelector(".win .card-foot").remove(); }, true));
	}, ".win .clear-categories"));
	await broken("draft", async () => {}, async () => {
		await s.open("container");
		// A tick that sends at once.
		await p.evaluate(() => document.addEventListener("click", (e) => { if (e.target.closest?.(".picker .opt")) window.dovaSend(JSON.stringify({ t: "act", a: "toggleCategory", pattern: "x" })); }, true));
		const open = s.open;
		s.open = async () => {};  // keep the planted listener: draftCheck opens the card itself
		try { return await draftCheck(s, p); } finally { s.open = open; }
	});
	await broken("carry", async () => {}, () => carryCheck(s, p, "Books", "Weapons"));  // the builder can't show what wasn't ticked
	await broken("back", async () => {}, async () => {
		const open = s.open;
		// A Back that closes the whole picker: the tree never comes back.
		s.open = async (c) => { await open(c); await p.evaluate(() => document.addEventListener("click", (e) => { if (e.target.closest?.(".filter-builder .btn.back")) { e.stopImmediatePropagation(); window.dovaReceive({ t: "escape" }); setTimeout(() => window.dovaReceive({ t: "escape" }), 60); } }, true)); };
		try { return await backCheck(s, p); } finally { s.open = open; }
	});
	await broken("resume", async () => {}, async () => {
		const open = s.open;
		// The old open: whatever the manager opens on, the rail's first row is picked.
		s.open = async (c) => { await open(c); await p.evaluate(() => { const r = window.dovaReceive; window.dovaReceive = (m) => { r(m);
			if ((typeof m === "string" ? JSON.parse(m) : m)?.t === "open") setTimeout(() => document.querySelector(".win .rail-list .item")?.click(), 60); }; }); };
		try { return await resumeCheck(s, p); } finally { s.open = open; }
	});
	await broken("gutter", async () => {}, async () => {
		const open = s.open;
		// The old 8 px kept round a window: dragged into a corner, it stops short of the screen's edges.
		s.open = async (c) => { await open(c); await p.addStyleTag({ content: ".win { margin: 8px !important; }" }); };
		try { return await edgeCheck(s, p, "manager", ".manager-head", ".manager"); } finally { s.open = open; }
	});
	{
		const open = s.open;
		// An edge that takes no press (the sizing only at the corner grip), and notifications that stay at the top left.
		s.open = async (c) => { await open(c); await p.evaluate(() => {
			addEventListener("mousedown", (e) => { const w = document.querySelector(".win:not(.ghost)")?.getBoundingClientRect(); if (w && e.clientX - w.left < 6) e.stopPropagation(); }, true);
			const t = document.querySelector(".toasts"); new MutationObserver(() => { if (t.dataset.corner !== "tl") t.dataset.corner = "tl"; }).observe(t, { attributes: true }); }); };
		try {
			const f = await edgeCheck(s, p, "manager", ".manager-head", ".manager");
			expect("gutter", f.filter((x) => /edge pulled/.test(x.detail)));
			expect("toast", f.filter((x) => /covers it/.test(x.detail)));
		} finally { s.open = open; }
	}
	await broken("keep", async () => {}, async () => {
		const open = s.open;
		// The old editor: leaving it saved a set with none of the home's rules.
		s.open = async (c) => { await open(c); await p.evaluate(() => { const o = window.dovaSend; window.dovaSend = (j) => {
			const m = JSON.parse(j); if (m.a === "setKeep") m.keep = null; return o(JSON.stringify(m)); }; }); };
		try { return await keepCheck(s, p); } finally { s.open = open; }
	});
	await broken("steady", async () => {}, async () => {
		const open = s.open;
		// A magnifier that jumps only on the first click used to pass every check on the open field.
		s.open = async (c) => { await open(c); await p.addStyleTag({ content: ".tab-search { margin-left: 40px !important; }" }); };
		try { return (await steadyCheck(s, p, "Displays", false)).filter((x) => x.el.endsWith("its magnifier") && x.detail.startsWith("opened")); }
		finally { s.open = open; }
	});
	await broken("steady", async () => {}, async () => {
		const open = s.open;
		// The faults the user saw: the focused bar's underline adding height, and the tabs' counts back in the row's flow.
		s.open = async (c) => { await open(c); await p.addStyleTag({ content: ".gs-field .search:focus { height: calc(2.5rem + 4px) !important; } .tab-name { display: inline !important; } .tab-count { position: static !important; margin-left: 0.375rem; }" }); };
		try { return await steadyCheck(s, p, "Containers", false); } finally { s.open = open; }
	});
	await broken("esc", async () => {}, () => escCheck(s, p, "planted Esc", async () => {
		await s.open("container");
		// Esc that closes the menu past an open picker.
		await p.evaluate(() => { const r = window.dovaReceive; window.dovaReceive = (m) => (m?.t === "escape" ? window.closePage() : r(m)); });
	}, () => p.click(".win .category-trigger"), () => !document.querySelector(".win .picker")));
	await s.close();
	const cleanHits = clean.filter((x) => result.some((r) => r.type === x.type));
	for (const r of result) console.log(`${r.ok ? "fires " : "SILENT"} ${r.type.padEnd(9)} ${r.got ?? ""}`);
	for (const x of cleanHits) console.log(`CLEAN CARD ${x.type} ${x.el} | ${x.detail}`);
	const bad = result.filter((r) => !r.ok).length + cleanHits.length;
	console.log(bad ? `SELFTEST FAILED: ${bad}` : `SELFTEST OK: ${result.length} planted faults found, none on the clean card`);
	process.exit(bad ? 1 : 0);
}

(async () => {
	fs.mkdirSync(out, { recursive: true });
	const all = [];
	const states = [];
	if (SELFTEST) return selftest();
	for (const [w, h, theme] of [[1920, 1080], [1280, 720], [1920, 1080, "nordic"]].filter(([w, h, t]) => !PASS || PASS === (t ?? `${w}x${h}`))) {
		const s = await kit.start({ out, width: w, height: h });
		const p = s.page;
		const size = `${w}x${h}${theme ? " " + theme : ""}`;
		if (theme) {  // every state in the skin's theme too: the preview's stand-in for Nordic UI, the game's look
			const open = s.open;
			s.open = async (card) => { await open(card); await p.evaluate((t) => window.previewTheme(t), theme); await p.waitForTimeout(250); };
		}
		const run = async (label, fn, { focus = false } = {}) => {
			const before = s.errors().length;
			try { await fn(); } catch (e) { all.push({ state: `${size} ${label}`, type: "error", el: "(step)", detail: e.message.split("\n")[0] }); return; }
			await p.waitForTimeout(250);
			const f = await p.evaluate(audit);
			await p.mouse.move(0, 0);  // the design rules read the page at rest: no hover fill
			f.push(...await p.evaluate(rules));
			f.push(...await p.evaluate(tipAudit));
			if (focus) f.push(...await focusCheck(p));
			for (const e of s.errors().slice(before)) f.push({ type: "error", el: "(console)", detail: e.slice(0, 160) });
			for (const x of f) all.push({ state: `${size} ${label}`, ...x });
			states.push(`${size} ${label}`);
		};
		for (const c of kit.CARDS) {
			await run(c, () => s.open(c));
			if (w === 1920) await run(c + " keys", () => s.open(c), { focus: true });
			if (!["manager", "settings", "spotlight", "ask"].includes(c)) await run(c + " 18rem", async () => { await s.open(c); await s.narrow(); });
		}
		await run("container picker", async () => { await s.open("container"); await p.click(".category-trigger"); });
		await run("container picker 18rem", async () => { await s.open("container"); await s.narrow(); await p.click(".category-trigger"); });
		// A question in place at its verb and a name edited in place (docs/PRISMA-UI.md §4.4): on the card, at its minimum, in the manager.
		const turnOff = async () => {
			await p.click(".win [role=switch]");
			await p.getByRole("button", { name: "Turn off", exact: true }).click();
		};
		const removeAsk = async () => { await turnOff(); await p.locator(".win button", { hasText: "Remove from setup" }).first().click(); };
		await run("container off ask", async () => { await s.open("container"); await p.click(".win [role=switch]"); });
		await run("learned placement ask", async () => { await s.open("mannequinLearned"); await p.locator(".win [role=switch]").first().click(); });
		await run("learned item ask", async () => { await s.open("manager"); await p.locator(".rail-list button", { hasText: "End Table" }).first().click();
			await p.click(".win .detail [data-learned]"); await p.locator(".win .learned-items button").first().click(); });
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
		// Outfits (core/Outfit.h): a mannequin dressed by hand since (Custom, Keep outfit), one with Auto-fill off, the outfit
		// picker, a saved outfit renamed in place, New outfit named, Delete asked, and an outfit picked from Set (it asks).
		const outfits = async (card = "mannequinCustom") => { await s.open(card); await p.click(".win [data-outfit-row]"); await p.waitForTimeout(200); };
		await run("mannequin custom", () => s.open("mannequinCustom"), { focus: w === 1920 });
		await run("mannequin custom 18rem", async () => { await s.open("mannequinCustom"); await s.narrow(); });
		await run("mannequin off", () => s.open("mannequinOff"), { focus: w === 1920 });
		await run("mannequin outfits", () => outfits(), { focus: w === 1920 });
		await run("mannequin outfits 18rem", async () => { await s.open("mannequinCustom"); await s.narrow(); await p.click(".win [data-outfit-row]"); });
		await run("mannequin outfit rename", async () => { await outfits(); await p.locator(".win .outfit-picker .row-edit").first().click(); });
		await run("mannequin outfit new", async () => { await outfits(); await p.click(".win [data-new-outfit]"); });
		await run("mannequin outfit delete ask", async () => { await outfits(); await p.locator(".win .outfit-picker .row-edit").first().click();
			await p.click('.win .outfit-edit [aria-label="Delete"]'); });
		await run("mannequin outfit from set ask", async () => { await s.open("mannequin"); await p.click('.card .dropdown-trigger[aria-label="Dressing"]');
			await p.locator(".card .dropdown-list [role='option']", { hasText: "Outfit" }).first().click(); await p.waitForTimeout(200);
			await p.locator(".win .outfit-picker [data-outfit]").first().click(); });
		// A setup using categories that match nothing here (docs/PRISMA-UI.md §4.3a; mock.js previewIssues): the banner over the
		// game, the warned chips and keep rules, the Home tab's lines, the templates' notes and the question before one is used.
		const issues = async (card) => { await s.open(card); await p.evaluate(() => window.previewIssues()); await p.waitForTimeout(250); };
		await run("issues container", () => issues("container"));
		await run("issues container 18rem", async () => { await issues("container"); await s.narrow(); });
		await run("issues setup ways", async () => { await issues("setup"); await p.locator(".win button", { hasText: "Other ways" }).first().click(); });
		await run("issues setup ask", () => p.locator(".win .setup-ways .btn").first().click());
		await run("issues manager container", async () => { await issues("manager"); await p.locator(".rail-list button", { hasText: "End Table" }).first().click(); });
		await run("issues manager Home templates", async () => { await issues("manager"); await p.locator("nav.tabs button", { hasText: "Home" }).first().click(); await p.click('[data-fold="templates"]'); });
		await run("issues manager template ask", () => p.locator(".win .fold .list-row .btn", { hasText: "Reapply" }).or(p.locator(".win .fold .list-row .btn", { hasText: /^\s*Use\s*$/ })).first().click());
		await run("issues manager Home keep", async () => { await issues("manager"); await p.locator("nav.tabs button", { hasText: "Home" }).first().click(); await p.click('[data-fold="keep"]'); });
		await run("issues banner", async () => {
			await issues("container"); await p.evaluate(() => window.dovaReceive({ t: "escape" })); await p.waitForTimeout(400);
			const bad = await p.locator(".hud-banner").evaluate((el) => {
				const b = el.getBoundingClientRect();
				return b.left < 0 || b.right > innerWidth || b.bottom > innerHeight / 3 || el.scrollWidth > el.clientWidth;
			});
			if (bad) throw new Error("The banner must fit the top third of the screen");
		});
		// A door marked from its card, then the Home tab's keep rules, whose Doors section shows only with a marked door.
		await run("manager Home doors", async () => { await s.open("door"); await p.click('.card .dropdown-trigger[aria-label="Restock"]');
			await p.click(".card .dropdown-list [role='option']:nth-child(2)"); await p.locator("button", { hasText: "Manage home" }).first().click();
			await p.click('[data-fold="keep"]'); });
		for (const t of ["Containers", "Displays", "Home", "Settings"])
			await run("manager " + t, async () => { await s.open("manager"); await p.locator("nav.tabs button", { hasText: t }).first().click(); });
		// Every container's and display's detail in the manager with its folds open (Learned, Routing, Holds): what one
		// card shows at once, where two verbs could share an icon (Forget and Remove from setup did).
		for (const t of ["Containers", "Displays"]) {
			// The rail's folded kinds open too (Mannequins, Bookshelves...), so every display is reached.
			const unfoldRail = async () => { for (let k = 0; k < 12; k++) { const g = p.locator(".win .rail-list .group[aria-expanded='false']").filter({ visible: true }).first(); if (!(await g.count())) break; await g.click({ timeout: 3000 }); await p.waitForTimeout(150); } };
			await s.open("manager"); await p.locator("nav.tabs button", { hasText: t }).first().click();
			await p.waitForTimeout(400);  // the tab's pane cross-fades in
			await unfoldRail();
			const names = (await p.locator(".win .rail-list .item").allInnerTexts()).map((x) => x.split(/\r?\n/)[0].trim()).filter(Boolean);
			for (const name of names) {
				await run(`manager ${t} ${name.slice(0, 30)} unfolded`, async () => {
					await s.open("manager"); await p.locator("nav.tabs button", { hasText: t }).first().click();
					await p.waitForTimeout(300);
					await unfoldRail();
					await p.locator(".win .rail-list .item").filter({ hasText: name }).first().click({ timeout: 3000 });
					await p.waitForTimeout(350);  // the last row's detail fades out (a still copy in .ghosts)
					for (let k = 0; k < 6; k++) {
						const d = p.locator(".win .detail [aria-expanded='false'].disclosure").filter({ visible: true }).first();
						if (!(await d.count())) break;
						await d.click({ timeout: 3000 });
						await p.waitForTimeout(150);
					}
				});
			}
		}
		// Global search (docs/PRISMA-UI.md §4.5): the manager's search typed (its suggestions open), with no match, on the
		// Settings tab, and a suggestion taken; the spotlight empty, typed, with many results, none, and outside a home.
		const managerSearch = async (q, tab) => { await s.open("manager");
			if (tab) await p.locator("nav.tabs button", { hasText: tab }).first().click();
			await p.click(".tab-search"); await p.keyboard.type(q);
			if (await p.locator("#root .gs-field input").inputValue() !== q) throw new Error("Search missed keystrokes: " + q);
		};
		await run("manager search res", () => managerSearch("res"));
		await run("manager search none", () => managerSearch("zzzq"));
		await run("manager search Settings restock", () => managerSearch("restock", "Settings"));
		await run("manager search Displays ebony", () => managerSearch("ebony", "Displays"));
		await run("minimum outfit summary", async () => { await s.open("mannequinOutfit"); await s.narrow(); });
		await run("minimum advanced filters", async () => {
			await s.open("container"); await s.narrow();
			await p.click('#root [aria-label="Add category"]'); await p.click('#root [aria-label="Advanced"]');
		});
		await run("manager search mixed states", () => managerSearch("hood", "Displays"));
		await run("manager search filtered out", async () => {
			await p.click('#root .gs-field [aria-label="Kind"]');
			await p.locator("#root .gs-field [role=option]", { hasText: "Weapon racks" }).click();
			await p.evaluate(() => window.dovaReceive({ t: "escape" }));
			await p.click("#root .gs-field input");
		});
		await run("manager search four pieces", async () => {
			await managerSearch("steel", "Displays");
			const list = p.locator("#root .rail-list .item", { hasText: "Mannequin 5" }).locator(".pills");
			if (await list.locator(".pill").count() !== 4 || await list.evaluate((el) => el.scrollHeight > el.clientHeight + 1)) {
				throw new Error("The search rail must show all four Steel Plate pieces");
			}
		});
		await run("manager show more suggestions", async () => {
			await p.locator("#root .gs-list .gs-more").click({ timeout: 3000 });
			const suggestions = p.locator("#root .gs-list [role=option]");
			if (await suggestions.count() !== 10 || await suggestions.nth(6).getAttribute("aria-selected") !== "true") {
				throw new Error("Show more must reveal the rest of the Steel pieces and select the first new one");
			}
		});
		await run("manager search piece status", async () => {
			await managerSearch("hood", "Displays");
			await p.click('#root .gs-field [aria-label="Status"]');
			await p.locator("#root .filter-list [role=option]", { hasText: "Missing" }).click();
		});
		await run("manager search missing only", async () => {
			await p.evaluate(() => window.dovaReceive({ t: "escape" }));
			await p.locator("#root .search-filter:focus").waitFor({ timeout: 3000 });
			await p.locator("#root .gs-field input").focus();
		});
		await run("manager search plaque target", async () => { await managerSearch("golden claw", "Displays"); await p.keyboard.press("Enter"); });
		await run("manager confirm fill defaults", async () => {
			await s.open("manager"); await s.narrow();
			await p.locator("#root nav.tabs button", { hasText: "Displays" }).first().click();
			await p.click("#root .fill-trigger");
			const inherit = p.locator("#root .fill-list > [role=switch]");
			for (const toggle of await p.locator("#root .fill-rule [role=switch]").all()) await toggle.click();
			await inherit.click();
			await p.locator("#root .fill-list [role=alertdialog]").waitFor({ timeout: 3000 });
			if (await p.locator("#root .fill-change").count() !== 6) throw new Error("Missing display defaults in confirmation");
		});
		await run("manager search one missing", () => managerSearch("nightingale hood", "Displays"));
		await run("manager search missing landing", () => p.keyboard.press("Enter"));
		await run("spotlight available", async () => { await s.open("spotlight"); await p.keyboard.type("silver circlet"); });
		await run("manager search picked potion", async () => { await managerSearch("potion"); await p.keyboard.press("Enter"); });
		// The one bar (DESIGN-RULES 35): scoped to a tab with its filters, everywhere, a long query, Esc back to the icon.
		await run("manager search Containers ingredients", () => managerSearch("ingredients", "Containers"));
		await run("manager search Displays filters", async () => { await managerSearch("", "Displays"); await p.click('.gs-field .search-filter[aria-label="Status"]'); });
		await run("manager search everywhere res", async () => { await managerSearch("res"); await p.click(".gs-field .search-filter.scope"); });
		await run("manager search long", () => managerSearch("a long query that runs on past the end of the field"));
		await run("manager search Containers learned filter", async () => { await managerSearch("", "Containers"); await p.click('.gs-field .search-filter[aria-label="Learned"]'); });
		await run("manager search Containers none", () => managerSearch("zzzq", "Containers"));
		await run("manager search esc", async () => { await managerSearch("res", "Containers");
			for (let k = 0; k < 2; k++) { await p.evaluate(() => window.dovaReceive({ t: "escape" })); await p.waitForTimeout(150); } });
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
			try { await setup(); } catch (e) { all.push({ state: `${size} ${label}`, type: "error", el: "(step)", detail: e.message.split("\n")[0] }); return; }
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
		for (const t of ["Containers", "Displays", "Home", "Settings"])
			await dropdowns("manager " + t, async () => { await s.open("manager"); await p.locator("nav.tabs button", { hasText: t }).first().click(); });
		// Every kind of notification, shown at once (mock.js PREVIEW_NOTICES): each has its icon.
		await run("notices", async () => { await s.open("home"); await p.evaluate(() => window.previewNotices(0, window.PREVIEW_NOTICES.length)); });
		// The flows: done step by step, each checked as it happens.
		const flow = async (label, fn) => {
			const before = s.errors().length;
			let f = [];
			try { f = await fn(); } catch (e) { f = [{ type: "error", el: "(step)", detail: e.message.split("\n")[0] }]; }
			for (const e of s.errors().slice(before)) f.push({ type: "error", el: "(console)", detail: e.slice(0, 160) });
			for (const x of f) all.push({ state: `${size} ${label}`, ...x });
			states.push(`${size} ${label}`);
		};
		const tab = (t) => async () => { await s.open("manager"); await p.locator("nav.tabs button", { hasText: t }).first().click(); };
		await run("manager display defaults", async () => {
			await tab("Settings")();
			await p.locator(".win .sections .item", { hasText: "Displays" }).click();
		});
		await run("manager display timing", () => p.locator(".win .fill-rule .dropdown-trigger").first().click());
		await run("manager home fill", async () => { await tab("Displays")(); await p.click(".win .fill-trigger"); });
		await run("manager home timing", () => p.locator(".win .fill-rule .dropdown-trigger").last().click());
		const railRow = (row) => async () => { await s.open("manager"); await p.locator(".rail-list button", { hasText: row }).first().click(); };
		const verb = (text) => p.locator(".win button", { hasText: text });
		await flow("inplace container rename", () => inPlace(p, "container rename", () => s.open("container"), ".win .name-edit[data-rename]"));
		await flow("inplace container clear ask", () => inPlace(p, "container clear ask", () => s.open("container"), ".win .clear-categories"));
		await flow("inplace container off ask", () => inPlace(p, "container off ask", () => s.open("container"), ".win [role=switch]"));
		await flow("inplace container remove ask", () => inPlace(p, "container remove ask", async () => { await s.open("container"); await turnOff(); }, verb("Remove from setup")));
		await flow("inplace home sell ask", () => inPlace(p, "home sell ask", () => s.open("home"), p.locator(".win .verb-list button", { hasText: "Sell" })));
		await flow("inplace manager rename", () => inPlace(p, "manager rename", railRow("End Table"), ".win .detail .name-edit[data-rename]"));
		await flow("inplace manager remove ask", () => inPlace(p, "manager remove ask", railRow("End Table"), verb("Remove from setup")));
		const learnedFold = async () => { await railRow("End Table")(); await p.click(".win .detail [data-learned]"); };
		await flow("inplace learned forget ask", () => inPlace(p, "learned forget ask", learnedFold, p.locator(".win .learned-items button", { hasText: "Forget" })));
		await flow("draft category picker", () => draftCheck(s, p));
		await flow("carry picker to Advanced", () => carryCheck(s, p));
		const gone = (sel) => new Function(`return !document.querySelector(${JSON.stringify(sel)})`);
		await flow("esc container picker", () => escCheck(s, p, "container picker", () => s.open("container"), () => p.click(".win .category-trigger"), gone(".win .picker")));
		await flow("esc container rename", () => escCheck(s, p, "container rename", () => s.open("container"), () => p.click(".win .name-edit[data-rename]"), gone(".win .name-input")));
		await flow("esc container clear ask", () => escCheck(s, p, "container clear ask", () => s.open("container"), () => p.click(".win .clear-categories"), gone(".win .inline-ask")));
		await flow("esc mannequin dressing", () => escCheck(s, p, "mannequin dressing", () => s.open("mannequin"), () => p.click('.win .dropdown-trigger[aria-label="Dressing"]'), gone(".win .dropdown-list")));
		await flow("esc mannequin outfits", () => escCheck(s, p, "mannequin outfits", () => s.open("mannequinCustom"), () => p.click(".win [data-outfit-row]"), gone(".win .outfit-picker")));
		await flow("esc manager fill list", () => escCheck(s, p, "manager fill list", tab("Displays"), () => p.click(".win .fill-trigger"), gone(".win .fill-list")));
		await flow("back builder to picker", () => backCheck(s, p));
		await flow("resume after Dress by hand", () => resumeCheck(s, p));
		await flow("keep count then another fold", () => keepCheck(s, p));
		await flow("gutter manager edges", () => edgeCheck(s, p, "manager", ".manager-head", ".manager"));
		await flow("gutter card edges", () => edgeCheck(s, p, "container", ".card-head", ".card"));
		await flow("gutter question edges", () => edgeCheck(s, p, "ask", ".ask .text", ".ask"));
		// The search bar used: nothing in the row, the head or under it moves (steady).
		for (const [t, narrow] of [["Containers", false], ["Containers", true], ["Displays", false], ["Displays", true]])
			await flow(`steady manager search ${t}${narrow ? " narrow" : ""}`, () => steadyCheck(s, p, t, narrow));
		// Save as template opens under its verb (no pane, no other tab), in Settings › Templates and the Home tab.
		const templatesSection = async () => { await tab("Settings")(); await p.locator(".win .sections .item", { hasText: "Templates" }).first().click(); };
		await flow("inplace settings save template", () => inPlace(p, "settings save template", templatesSection, p.locator(".win .detail button", { hasText: "Save as template for" })));
		await flow("inplace home save template", () => inPlace(p, "home save template", async () => { await tab("Home")(); await p.locator(".win .fold > [data-fold=templates]").click(); },
			p.locator(".win .detail .save-row button", { hasText: "Save as template" })));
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
