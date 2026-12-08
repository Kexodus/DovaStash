// Dova Stash on Prisma UI (docs/PRISMA-UI.md). One page: the card the hotkey opens, the home manager, questions and
// toasts. The plugin pushes its models' snapshots (dovaReceive) and gets every change back as an action (dovaSend).
// Preact + htm, no build step: Prisma's Ultralight runs ES2022.
"use strict";

const { h, render } = preact;
const { useState, useEffect, useLayoutEffect, useRef } = preactHooks;
const html = htm.bind(h);

// ---- Store ----------------------------------------------------------------------------------------------------

const store = {
	init: null,
	theme: null,
	home: null,
	displays: null,
	sets: null,
	global: null,
	filterPreview: null,  // what the Advanced builder's filter takes here: {seq, items, names} (PRISMA-UI §3.1)
	icons: null,    // the category icons: Map of category id ("*" for All) -> {url, key} (PRISMA-UI §3.2)
	ctx: null,      // what the hotkey found: {kind, cell, ref?, name?, ...}
	open: false,
	view: "card",   // "card" | "manager"
	tab: "containers",
	sel: null,      // the manager's selected ref
	toasts: [],
	asks: [],
	askGone: null,  // the question just answered, drawn while it fades out
	layout: {},     // where the player moved and sized each window kind (PrismaLayout.json, through the plugin)
	prefs: {},      // what the player left the menus showing: tab, filters, folds (PrismaView.json, through the plugin)
};
let rerender = () => {};
const layers = [];  // Esc closes the newest first (a picker, an inline confirm, a rename)
let toastId = 0;

function set(patch) {
	Object.assign(store, patch);
	if (patch.tab && patch.tab !== "settings") savePref("tab", patch.tab, "containers");
	rerender();
}

// A menu opens the way it was closed (the user's rule, docs/PRISMA-UI.md §2): the manager's tab, each tab's search and
// filters, its folds and open sections live in store.prefs, saved through the plugin a moment after the last change.
// Sub-tasks (pickers, forms, questions) are never kept: they start closed.
let prefsTimer = 0;
// A value back at its default is dropped, so the file holds only what the player changed.
function savePref(key, value, initial) {
	if (store.prefs[key] === value || (value === initial && !(key in store.prefs))) return;
	const prefs = { ...store.prefs };
	if (value === initial || value === undefined) delete prefs[key]; else prefs[key] = value;
	store.prefs = prefs;
	clearTimeout(prefsTimer);
	prefsTimer = setTimeout(() => send({ t: "prefs", prefs: store.prefs }), 400);
}

// useState that remembers: starts from the saved value (when it is one of `allowed`, if given), saves every change.
function usePref(key, initial, allowed) {
	const saved = store.prefs?.[key];
	const ok = saved !== undefined && saved !== null && (!allowed || allowed(saved));
	const [value, setValue] = useState(() => (ok ? saved : typeof initial === "function" ? initial() : initial));
	const change = (next) => setValue((old) => {
		const v = typeof next === "function" ? next(old) : next;
		savePref(key, v, initial);
		return v;
	});
	return [value, change];
}

function send(message) {
	const text = JSON.stringify(message);
	if (typeof window.dovaSend === "function") {
		window.dovaSend(text);
	} else {
		console.log("dovaSend", text);
	}
}

function cellId() {
	return store.ctx?.cell ?? store.home?.cell ?? 0;
}

// An action (docs/PRISMA-UI.md §6). `close`: the page closes first (the verb hands over to the game: Open, sorting).
function act(a, args = {}, close = false) {
	send({ t: "act", a, cell: cellId(), ...args, close });
	if (close) {
		layers.length = 0;
		set({ open: false });
	}
}

function closePage() {
	layers.length = 0;
	send({ t: "close" });
	set({ open: false, asks: [] });
}

function toast(text, failed) {
	const id = ++toastId;
	set({ toasts: [...store.toasts, { id, text, failed }].slice(-3) });
	setTimeout(() => set({ toasts: store.toasts.map((t) => (t.id === id ? { ...t, leaving: true } : t)) }), 3700);
	setTimeout(() => set({ toasts: store.toasts.filter((t) => t.id !== id) }), 4000);
}

// ---- Adaptive UI skin theme & font (PRISMA-UI §3.3) ---------------------------------------------------------

const THEME_PROPS = [
	["bg", "--bg"], ["bg1", "--bg1"], ["bg2", "--bg2"], ["bg3", "--bg3"], ["line", "--line"],
	["text", "--text"], ["muted", "--muted"], ["dim", "--dim"], ["accent", "--accent"],
	["onAccent", "--on-accent"], ["onAccentMuted", "--on-accent-muted"], ["onAccentLine", "--on-accent-line"],
	["warn", "--warn"], ["err", "--err"], ["scrim", "--scrim"],
];

function applyTheme(data) {
	const root = document.documentElement;
	let fontStyle = document.getElementById("dova-skin-font");
	if (!data || !data.enabled) {
		for (const [, prop] of THEME_PROPS) root.style.removeProperty(prop);
		root.style.removeProperty("--font-ui");
		root.style.removeProperty("--font-scale");
		root.classList.remove("light-theme");
		if (fontStyle) fontStyle.textContent = "";
		return;
	}

	const colors = data.colors;
	if (colors && typeof colors === "object") {
		for (const [key, prop] of THEME_PROPS) {
			if (typeof colors[key] === "string" && colors[key]) root.style.setProperty(prop, colors[key]);
			else root.style.removeProperty(prop);
		}
		root.classList.toggle("light-theme", !!colors.isLight);
	} else {
		for (const [, prop] of THEME_PROPS) root.style.removeProperty(prop);
		root.classList.remove("light-theme");
	}

	const font = data.font;
	if (font && typeof font === "object" && (font.regular || font.family)) {
		if (font.regular) {
			if (!fontStyle) {
				fontStyle = document.createElement("style");
				fontStyle.id = "dova-skin-font";
				document.head.appendChild(fontStyle);
			}
			const regUrl = `data:font/ttf;base64,${font.regular}`;
			const medUrl = font.medium ? `data:font/ttf;base64,${font.medium}` : regUrl;
			fontStyle.textContent =
				`@font-face { font-family: "DovaSkin"; src: url("${regUrl}") format("truetype"); font-weight: 400; font-style: normal; }\n` +
				`@font-face { font-family: "DovaSkin"; src: url("${medUrl}") format("truetype"); font-weight: 500; font-style: normal; }`;
			root.style.setProperty("--font-ui", '"DovaSkin", "Jost", sans-serif');
		} else if (font.family) {
			if (fontStyle) fontStyle.textContent = "";
			root.style.setProperty("--font-ui", `${font.family}, "Jost", sans-serif`);
		}
		const scale = typeof font.scale === "number" && Number.isFinite(font.scale) ? Math.min(1.18, Math.max(0.85, font.scale)) : 1;
		root.style.setProperty("--font-scale", String(scale));
	} else {
		if (fontStyle) fontStyle.textContent = "";
		root.style.removeProperty("--font-ui");
		root.style.removeProperty("--font-scale");
	}
}

window.dovaReceive = (json) => {
	let m;
	try {
		m = typeof json === "string" ? JSON.parse(json) : json;
	} catch (e) {
		console.error("dovaReceive: not JSON", e);
		return;
	}
	switch (m.t) {
	case "init": set({ init: m, layout: m.layout && typeof m.layout === "object" ? m.layout : store.layout,
		prefs: m.prefs && typeof m.prefs === "object" && !Array.isArray(m.prefs) ? m.prefs : store.prefs }); applyScale(m.scale); break;
	case "theme": applyTheme(m.data); set({ theme: m.data }); break;
	case "home": set({ home: m.data }); break;
	case "displays": set({ displays: m.data }); break;
	case "sets": set({ sets: m.data }); break;
	case "global": set({ global: m.data }); applyScale(m.data?.settings?.ui?.scale); break;
	case "icons": set({ icons: iconMap(m.data) }); break;
	case "filterPreview": set({ filterPreview: m }); break;
	case "escape": escapeKey(); break;
	case "open":
		layers.length = 0;
		store.promoted = null;
			store.changeFrom = null;
		store.awaitMaster = null;
		// `tab`: the long press of the hotkey and its letter chords (K+C, K+D...) open the manager on a tab.
		set({ ctx: m.ctx, open: true, view: m.ctx.kind === "manager" || m.ctx.kind === "settings" ? "manager" : "card", sel: m.ctx.ref ?? null,
			tab: m.ctx.tab ?? (m.ctx.kind === "settings" ? "settings" : store.prefs.tab ?? (store.tab === "settings" ? "containers" : store.tab)) });
		requestAnimationFrame(focusFirst);
		break;
	case "close":
		layers.length = 0;
		set({ open: false, asks: [] });
		break;
	case "toast": toast(m.text, m.failed); break;
	case "ask":
		if (!store.asks.length) askReturn = document.activeElement?.closest?.("button") ?? null;
		set({ asks: [...store.asks, m] });
		if (m.alone) {
			set({ open: true });
		}
		requestAnimationFrame(focusFirst);
		break;
	}
};

// ---- Categories ---------------------------------------------------------------------------------------------

// The colours the editor gives the categories homes use most (EDITOR-UX §3.1), by root and by id.
const COLOURS = {
	"weapons": "#d9634c", "armor": "#5b8fd9", "armor.heavy": "#8fb8f0", "armor.clothing": "#a78bd9", "armor.jewelry": "#e0b04a",
	"armor.shields": "#6f9cc0", "ammo": "#c98a5a", "alchemy": "#4fb3a9", "alchemy.potions": "#4fb3a9", "alchemy.poisons": "#a6d94c",
	"alchemy.food": "#e08a3c", "alchemy.ingredients": "#6fbf5a", "books": "#c9a97a", "scrolls": "#b9a6e0", "soulgems": "#5fd0e0",
	"misc": "#9c9c9c", "misc.ores_ingots": "#9fb0bf", "misc.hides_pelts": "#a0764f", "misc.gems": "#e07fb8", "keys": "#ece4cc",
};
function colourOf(pattern) {
	const id = pattern.replace(/\.\*$/, "");
	if (isFilterId(id)) return colourOf(filterGroup(id));  // a filter wears its group's colour
	if (COLOURS[id]) return COLOURS[id];
	const root = id.split(".")[0];
	return COLOURS[root] ?? "#9c9c9c";
}

// The player's own category icons (PRISMA-UI §3.2), each SVG once as an <img> data URI: Ultralight draws SVG images,
// and an image keeps each icon's gradient and clip ids to itself.
function iconMap(data) {
	const urls = (data?.svgs ?? []).map((svg) => "data:image/svg+xml," + encodeURIComponent(svg));
	const map = new Map();
	for (const [id, i] of Object.entries(data?.of ?? {})) if (urls[i]) map.set(id, { url: urls[i], key: i });
	return map;
}

function iconOf(pattern) {
	const id = pattern === "*" ? "*" : pattern.replace(/\.\*$/, "");
	return store.icons?.get(id) ?? (isFilterId(id) ? store.icons?.get(filterGroup(id)) ?? null : null);
}

// What marks a category: its icon, else its colour. Two equal marks say the same (a category showing its group's).
function markOf(pattern) {
	const icon = iconOf(pattern);
	return icon ? "icon:" + icon.key : colourOf(pattern);
}

// A category's mark: its icon, or its colour dot when it has none. With icons on the page every mark takes the icon's
// fixed slot, so a dot and an icon line up and nothing jumps; `quiet` keeps the slot empty, as does no `p`.
function Mark({ p, quiet }) {
	if (!store.icons?.size) return html`<span class=${"dot" + (p ? "" : " blank")} style=${p ? { background: quiet ? "transparent" : colourOf(p) } : null} aria-hidden="true"></span>`;
	const icon = p && !quiet ? iconOf(p) : null;
	return html`<span class="icon-slot" aria-hidden="true">${icon ? html`<img src=${icon.url} alt="" />`
		: p && !quiet ? html`<span class="dot" style=${{ background: colourOf(p) }}></span>` : null}</span>`;
}

// The displays' item icons (`itemIcons`: the player's inventory icon of what a display holds, PRISMA-UI §3.2) as data
// URLs, made once per displays message; a row's `holdsIcons` indexes them beside `holdsNames` (-1: none).
const itemIconCache = { of: null, urls: [] };
function itemIconUrl(i) {
	const list = store.displays?.itemIcons;
	if (!(i >= 0) || !list?.[i]) return null;
	if (itemIconCache.of !== list) itemIconCache.urls = (itemIconCache.of = list).map((svg) => "data:image/svg+xml," + encodeURIComponent(svg));
	return itemIconCache.urls[i];
}

// What a held item shows before its name: its inventory icon (a cuirass, boots), else its category's mark.
function HeldMark({ icon, p }) {
	const url = itemIconUrl(icon);
	return url ? html`<span class="icon-slot" aria-hidden="true"><img src=${url} alt="" /></span>` : html`<${Mark} p=${p} />`;
}

const treeCache = { serial: -1, tree: null };
function categoryTree() {
	const home = store.home;
	if (!home?.categories) return null;
	if (treeCache.serial === home.serial) return treeCache.tree;
	const nodes = home.categories.nodes;
	const byId = new Map(nodes.map((n) => [n.id, n]));
	const tree = { nodes, roots: home.categories.roots.map((i) => nodes[i]), byId };
	treeCache.serial = home.serial;
	treeCache.tree = tree;
	return tree;
}

// Every node of the tree, depth first, as the old panel offered it: a node with children is the group "<id>.*"
// (itself and all it holds), a leaf its own id. With a query: the nodes that match, all they hold, and the path down
// to them. `counted`: only nodes with items (Retrieve). `open`: the groups shown unfolded; without a query the rest
// list only their own row.
function categoryRows(tree, query, counted = false, open = null) {
	const q = query.trim().toLowerCase();
	const rows = [];
	const visit = (node, depth, shown) => {
		if (counted && !(node.count > 0)) return false;
		const kids = (node.children ?? []).map((i) => tree.nodes[i]).filter((k) => !counted || k.count > 0);
		const self = !q || node.name.toLowerCase().includes(q);
		const at = rows.length;
		const folded = !q && open && kids.length > 0 && !open.has(node.id);
		rows.push({ pattern: kids.some((k) => k.id.startsWith(node.id + ".")) ? node.id + ".*" : node.id, id: node.id, name: node.name, count: node.count, depth, group: kids.length > 0, open: kids.length > 0 && !folded, match: !q || self || shown });
		let any = false;
		if (!folded) for (const k of kids) any = visit(k, depth + 1, false) || any;
		if (!(shown || self || any)) { rows.length = at; return false; }
		return true;
	};
	for (const root of tree.roots) visit(root, 0, false);
	return rows;
}

function plural(n, one, many) {
	return `${n}\u00a0${n === 1 ? one : many}`;
}

function indent(depth) {
	return depth ? { paddingLeft: `${0.75 + depth * 1.5}rem` } : null;
}

// A category tree opens folded: the groups only, each unfolded by its chevron. `initial`: groups open from the start.
function useFolds(initial) {
	const [open, setOpen] = useState(() => new Set(initial ?? []));
	const toggle = (id) => setOpen((s) => { const next = new Set(s); if (next.has(id)) next.delete(id); else next.add(id); return next; });
	const reset = () => setOpen(new Set(initial ?? []));
	return [open, toggle, reset];
}

// Opening a group folds the open ones that aren't above it; folding it folds what's open under it.
function foldOne(open, toggle) {
	return (id) => {
		for (const o of open) if (o !== id && (open.has(id) ? o.startsWith(id + ".") : !id.startsWith(o + "."))) toggle(o);
		toggle(id);
	};
}

// A tree row: the chevron (or its empty slot) and the row's own button, indented as one. A search result has no slot.
function TreeRow({ row, toggle, searching, inline, children }) {
	return html`<div class=${"tree-row" + (row.flat ? " flat" : "") + (inline && searching ? " bare" : "")} data-depth=${row.depth ?? 0} style=${row.depth ? { paddingLeft: `${row.depth * 1.5}rem` } : null}>
		${inline ? null : row.group && !searching ? html`<button class="twist" tabIndex="-1" aria-expanded=${row.open} aria-label=${`${row.open ? "Fold" : "Unfold"} ${row.name}`}
			onClick=${() => toggle(row.id)}><span class="chevron" aria-hidden="true"></span></button>` : html`<span class="twist" aria-hidden="true"></span>`}
		${children}</div>`;
}

// A display choice's label: a group as "All <name>" in lower case, like Retrieve's group rows.
function choiceLabel(c) {
	return c.pattern.endsWith(".*") && categoryTree()?.byId.get(c.pattern.slice(0, -2)) ? `All ${patternName(c.pattern).toLowerCase()}` : c.label;
}

function patternName(pattern) {
	if (pattern === "*") return "Everything";
	const id = pattern.replace(/\.\*$/, "");
	return categoryTree()?.byId.get(id)?.name ?? id;
}

function patternMatches(pattern, id) {
	if (pattern === "*" || pattern === id) return true;
	if (pattern.endsWith(".*")) {
		const base = pattern.slice(0, -2);
		return id === base || id.startsWith(base + ".");
	}
	return false;
}

// Whether chosen pattern p covers another: only "*" or "<id>.*" over the other's id; an exact id covers nothing.
function covers(p, other) {
	return p !== other && (p === "*" || (p.endsWith(".*") && patternMatches(p, other.replace(/\.\*$/, ""))));
}

// The chosen patterns no other chosen one covers: what a card shows (Alchemy, not Potions under it).
function uncovered(patterns) {
	return patterns.filter((p) => !patterns.some((o) => covers(o, p)));
}

// "Alchemy", "Alchemy, Weapons" or "3 categories", then "· 2 covered routes" when saved routes sit under a wider one.
function routesText(patterns, name = patternName) {
	const shown = uncovered(patterns);
	const hidden = patterns.length - shown.length;
	return [shown.length > 2 ? plural(shown.length, "category", "categories") : shown.map(name).join(", "),
		hidden ? plural(hidden, "covered route", "covered routes") : ""].filter(Boolean).join(" · ");
}

// A held list from the plugin names four and counts the rest ("A, B, C, D +3"): how many there are.
// What a display holds: the plugin's list of names (a title can hold a comma: "The Lusty Argonian Maid, v1"),
// else the one-line text, "A, B, C, D +3".
function heldNames(d) {
	return d?.holdsNames ?? (d?.holds ?? "").replace(/\s\+\d+$/, "").split(", ").filter(Boolean);
}

function heldCount(d) {
	return heldNames(d).length + (d?.holdsNames ? 0 : Number(/\s\+(\d+)$/.exec(d?.holds ?? "")?.[1] ?? 0));
}

// The Holds / Wears view: one name per row, as every other list, after its inventory icon (HeldMark).
function HeldList({ d }) {
	const names = heldNames(d);
	const more = heldCount(d) - names.length;
	const cat = (i) => (d.holdsNames && d.holdsCategories?.[i] ? d.holdsCategories[i] + ".*" : null);
	return html`<div class="held-list">${names.map((n, i) => html`<div key=${i} class="held"><${HeldMark} icon=${d.holdsNames ? d.holdsIcons?.[i] : undefined} p=${cat(i)} /><span class="grow">${n}</span></div>`)}${more > 0 ? html`<div class="held muted">and ${more} more</div>` : null}</div>`;
}

// "on" (chosen), "part" (a wider choice covers it), "" (not).
function choiceState(patterns, pattern) {
	if (patterns.some((p) => covers(p, pattern))) return "part";
	return patterns.includes(pattern) ? "on" : "";
}

// An Always rule that wins over this one: the same rule, or a category that covers it (core Evaluate: Always first).
function keptBy(always, sel) {
	const cat = (x) => !x.includes("|") && !TOKENS.some((t) => t.id === x);
	return always.find((a) => refKey(a) === refKey(sel) || (cat(a) && cat(sel) && covers(a, sel)));
}

// ---- Small components -----------------------------------------------------------------------------------------

function useLayer(active, close) {
	const latest = useRef(close);
	latest.current = close;
	useLayoutEffect(() => {
		if (!active) return undefined;
		const run = () => latest.current();
		layers.push(run);
		return () => {
			const i = layers.lastIndexOf(run);
			if (i >= 0) layers.splice(i, 1);
		};
	}, [active]);
}

// The n-th action's key: 1–9, then 0. (Esc closes menus; the Dova Stash hotkey does nothing while the page is open.)
function actionKey(n) {
	if (!n) return undefined;
	return Number(n) === 10 ? "0" : String(n);
}

// A button with a number key is framed (its key sits in the frame's corner); a filled one already is.
function Btn({ onClick, kind = "", hotkey: n, disabled, children, expanded, buttonRef, ariaLabel, first, tip }) {
	const hotkey = actionKey(n);
	const framed = hotkey && !/\b(primary|framed)\b/.test(kind) ? " framed" : "";
	return html`<button ref=${buttonRef} class=${"btn " + kind + framed} data-key=${hotkey} disabled=${disabled} aria-label=${ariaLabel} data-tip=${tip}
		data-first=${first ? "" : undefined} aria-expanded=${expanded} onClick=${onClick}>
		${hotkey ? html`<kbd class="key" aria-hidden="true">${hotkey}</kbd>` : null}${children}</button>`;
}

// The first focus goes to the chosen option (a focus ring on another read as a selection); `first` only when none is.
function Seg({ label, value, options, onChange, disabled }) {
	const resolved = options.find((x) => x.inherited);
	const chosen = options.some((x) => x.value === value && !x.disabled);
	return html`<div class="seg" role="group" aria-label=${label}>${options.map((o) => html`
		<button key=${o.value} ref=${o.buttonRef} data-first=${(chosen ? value === o.value : o.first) ? "" : undefined} data-tip=${o.tip} class=${value === o.value ? "on" : ""} aria-pressed=${value === o.value} disabled=${disabled || o.disabled}
			onClick=${() => (value !== o.value ? onChange(o.value) : o.onReselect?.())}>${o.label}${value === o.value && resolved && resolved !== o ? html` <span class="muted">· ${resolved.label}</span>` : null}</button>`)}</div>`;
}

// A filter is one control: "Kind  All" opens a list of choices under it (no row of buttons; Ultralight draws no native
// <select> popup, so the list is the page's own). Esc or a click elsewhere closes it; the d-pad moves through it.
function Dropdown({ label, value, options, onChange, tip, shown = true, icon }) {
	const [open, setOpen] = useState(false);
	const trigger = useRef(null);
	const list = useRef(null);
	const close = () => { setOpen(false); focusAfterRender(trigger); };
	useLayer(open, close);
	useLayoutEffect(() => { if (open) (list.current?.querySelector("[aria-selected='true']") ?? list.current?.querySelector("button"))?.focus(); }, [open]);
	useEffect(() => {
		if (!open) return undefined;
		const away = (e) => { if (!list.current?.contains(e.target) && !trigger.current?.contains(e.target)) setOpen(false); };
		window.addEventListener("mousedown", away, true);
		return () => window.removeEventListener("mousedown", away, true);
	}, [open]);
	const current = options.find((o) => o.value === value) ?? options[0];
	const iconed = options.some((o) => o.icon);  // a choice without an icon keeps the slot, so the names line up
	// Auto says what it comes to ("Auto · Prisma"), as the segmented control did.
	const resolved = options.find((o) => o.inherited);
	return html`<div class="dropdown">
		<button ref=${trigger} class="dropdown-trigger" aria-haspopup="listbox" aria-expanded=${open} aria-label=${label || undefined} data-tip=${tip ?? (icon ? label : undefined)} onClick=${() => setOpen(!open)}>
			${icon ? html`<span class="trigger-icon"><${UiIcon} name=${icon} /></span>` : shown ? html`<span class="muted">${label}</span>` : null}<span class="grow">${current?.label}${resolved && resolved !== current ? html` <span class="muted">· ${resolved.label}</span>` : null}</span>
			<span class="chevron" aria-hidden="true"></span></button>
		${open ? html`<div class="dropdown-list" role="listbox" aria-label=${label} ref=${list}>${options.map((o) => html`<button key=${String(o.value)} role="option"
			aria-selected=${o.value === value} class=${o.value === value ? "on" : ""} data-tip=${o.tip} onClick=${() => { close(); if (o.value !== value) onChange(o.value); }}>
			${o.icon ? html`<${KindIcon} kind=${o.icon} />` : iconed ? html`<span class="kind-tile blank" aria-hidden="true"></span>` : null}<span class="grow">${o.label}</span>${o.count != null ? html`<span class="muted num">${grouped(o.count)}</span>` : null}</button>`)}</div>` : null}</div>`;
}

// 10005 -> "10,005".
function grouped(n) {
	return String(n).replace(/\B(?=(\d{3})+(?!\d))/g, ",");
}

function DisplayUse({ on, onChange, label = "Auto-fill", tip }) {
	return html`<${Toggle} label=${label} on=${on} tip=${tip} onChange=${onChange} />`;
}

function keyCounter(inManager, start = 0) {
	let n = start;
	return () => (inManager ? undefined : String(++n));
}

function focusAfterRender(ref) {
	requestAnimationFrame(() => ref.current?.focus());
}

let openConfirm = null;
let swallowClick = false;
window.addEventListener("mousedown", (e) => {
	const row = openConfirm?.row.current;
	if (!row || (row.closest(".ask-row") ?? row).contains(e.target) || e.target.closest?.(".seg, .grip")) return;
	if (e.target.closest?.(".card-head, .manager-head, [data-drag]") && !e.target.closest("button, input")) return;
	e.preventDefault();
	e.stopPropagation();
	swallowClick = true;
	openConfirm.cancel();
}, true);
window.addEventListener("click", (e) => { if (swallowClick) { swallowClick = false; e.preventDefault(); e.stopPropagation(); } }, true);

function ConfirmActions({ label, onYes, onCancel, danger = true }) {
	const cancel = useRef(null);
	const rowRef = useRef(null);
	const onCancelNow = useRef(onCancel);
	onCancelNow.current = onCancel;
	useLayoutEffect(() => {
		cancel.current?.focus();
		if (openConfirm) openConfirm.cancel();  // another one was open: it gives way
		const me = { row: rowRef, cancel: () => onCancelNow.current() };
		openConfirm = me;
		if (!store.confirming) set({ confirming: true });
		return () => { if (openConfirm === me) { openConfirm = null; if (store.confirming) set({ confirming: false }); } };
	}, []);
	useLayer(true, onCancel);
	return html`<span class="confirm-row" ref=${rowRef}><${Btn} kind=${danger ? "danger framed" : "framed"} onClick=${onYes}>${label}<//>
		<${Btn} buttonRef=${cancel} onClick=${onCancel}>Cancel<//></span>`;
}

function Confirm({ label, confirmLabel, onYes, kind = "", hotkey }) {
	const [asking, setAsking] = useState(false);
	const trigger = useRef(null);
	const close = () => { setAsking(false); focusAfterRender(trigger); };
	if (!asking) return html`<${Btn} buttonRef=${trigger} kind=${kind} hotkey=${hotkey} onClick=${() => setAsking(true)}>${label}<//>`;
	return html`<${ConfirmActions} label=${confirmLabel ?? label} onYes=${() => { close(); onYes(); }} onCancel=${close} />`;
}

// The page's own control icons, drawn like the display-kind icons (32 grid, square caps, the text's colour).
const UI_ICONS = {
	// A magnifying glass: the lens and its handle.
	search: html`<circle cx="13.5" cy="13.5" r="8" /><path d="M19.5 19.5 L27 27" />`,
	// A funnel narrowing to its spout.
	filter: html`<path d="M5 6 H27 L18.5 16.5 V24.5 L13.5 27 V16.5 Z" />`,
	// Kind: four different shapes in a grid, one per kind.
	kind: html`<path d="M6 6 H14 V14 H6 Z" /><circle cx="22" cy="10" r="4" /><path d="M10 18 L14.5 26 H5.5 Z" /><path d="M22 18 L26 22 L22 26 L18 22 Z" />`,
	// Status: a ring half filled, as far along as a display is.
	status: html`<circle cx="16" cy="16" r="10" /><path class="fill" d="M16 6 A10 10 0 0 1 16 26 Z" />`,
	// Filters (DESIGN §7.3). A tag with its hole: a filter's name.
	tag: html`<path d="M5 5 H15 L27 17 L17 27 L5 15 Z" /><circle cx="10.5" cy="10.5" r="1.5" />`,
	// A plus: one more condition.
	add: html`<path d="M16 7 V25 M7 16 H25" />`,
	// A pin: what it takes stays pinned here, over what was learned.
	beats: html`<path d="M12 5 H20 L19 13 L23 18 H9 L13 13 Z" /><path d="M16 18 V27" />`,
	// A bin with its lid.
	trash: html`<path d="M6 9 H26" /><path d="M13 9 V5 H19 V9" /><path d="M9 9 L10.5 27 H21.5 L23 9" />`,
	// A pencil: change it.
	edit: html`<path d="M6 26 L7.5 20 L21 6.5 L25.5 11 L12 24.5 Z" /><path d="M18 9.5 L22.5 14" />`,
};

function UiIcon({ name }) {
	return html`<svg class="ui-icon" viewBox="0 0 32 32" aria-hidden="true">${UI_ICONS[name]}</svg>`;
}

// A search field reads as its magnifying glass, not as words; what it searches is its name and its tooltip. Filters, when
// a list has any, sit in the same field behind its funnel (one line for the whole head).
function SearchBox({ value, onInput, label, inputRef, cls = "search", filters, action }) {
	return html`<div class=${"search-box" + (filters || action ? " filtered" : "")}><label data-tip=${label}><${UiIcon} name="search" /><input ref=${inputRef} class=${cls} value=${value} aria-label=${label}
		onInput=${(e) => onInput(e.target.value)} /></label>${filters ? html`<${FilterMenu} sections=${filters} />` : action ?? null}</div>`;
}

// The funnel in a search field: one list of every filter, a heading per filter ("Kind", "Status"), each choice with its
// count. The funnel takes the accent while any filter is not All; the empty list's Clear resets them.
function FilterMenu({ sections }) {
	const [open, setOpen] = useState(false);
	const trigger = useRef(null);
	const list = useRef(null);
	const close = () => { setOpen(false); focusAfterRender(trigger); };
	useLayer(open, close);
	useLayoutEffect(() => { if (open) (list.current?.querySelector("[aria-selected='true']") ?? list.current?.querySelector("button"))?.focus(); }, [open]);
	useEffect(() => {
		if (!open) return undefined;
		const away = (e) => { if (!list.current?.contains(e.target) && !trigger.current?.contains(e.target)) setOpen(false); };
		window.addEventListener("mousedown", away, true);
		return () => window.removeEventListener("mousedown", away, true);
	}, [open]);
	const on = sections.filter((x) => x.value !== "all");
	const tip = on.length ? on.map((x) => `${x.label}: ${x.options.find((o) => o.value === x.value)?.label ?? ""}`).join(" · ") : "Filter";
	return html`<button ref=${trigger} class=${"search-filter" + (on.length ? " on" : "")} aria-haspopup="listbox" aria-expanded=${open} aria-label=${tip} data-tip=${tip}
			onClick=${() => setOpen(!open)}><${UiIcon} name="filter" /></button>
		${open ? html`<div class="dropdown-list filter-list" ref=${list}>${sections.map((x) => {
			const iconed = x.options.some((o) => o.icon);
			return html`<div key=${x.label} class="filter-head">${x.icon ? html`<${UiIcon} name=${x.icon} />` : null}${x.label}</div><div role="listbox" aria-label=${x.label}>${x.options.map((o) => html`<button key=${String(o.value)} role="option"
				aria-selected=${o.value === x.value} class=${o.value === x.value ? "on" : ""} data-tip=${o.tip} onClick=${() => { close(); if (o.value !== x.value) x.onChange(o.value); }}>
				${o.icon ? html`<${KindIcon} kind=${o.icon} />` : iconed ? html`<span class="kind-tile blank" aria-hidden="true"></span>` : null}<span class="grow">${o.label}</span>${o.count != null ? html`<span class="muted num">${grouped(o.count)}</span>` : null}</button>`)}</div>`;
		})}</div>` : null}`;
}

function Search({ value, onInput, placeholder, action }) {
	const ref = useRef(null);
	useLayoutEffect(() => ref.current?.focus(), []);
	return html`<${SearchBox} inputRef=${ref} value=${value} label=${placeholder} onInput=${onInput} action=${action} />`;
}

// ---- Filters (DESIGN §7.3) ------------------------------------------------------------------------------------

// The player's own categories, "user.<slug>": in the tree under the group they name (Books > Journals), else under
// "Filters"; made and changed behind the funnel in the category picker's search field. `spec` is the builder's form
// of one (none: a filter written by hand that the builder can't show).
const isFilterId = (id) => /^user\./i.test(id ?? "");
function filterOf(id) {
	return isFilterId(id) ? store.home?.filters?.find((f) => f.id === id) ?? null : null;
}
// The group a filter stands under, for its mark: its parent, else the "Filters" group.
function filterGroup(id) {
	return filterOf(id)?.parent || "user";
}
// A node's own children ("books.skill" under "books"), without the filters shown under it.
function ownChildren(tree, node) {
	return (node.children ?? []).map((i) => tree.nodes[i]).filter((k) => k.id.startsWith(node.id + "."));
}

const FILTER_TYPES = [{ value: "WEAP", label: "Weapon" }, { value: "ARMO", label: "Armor" }, { value: "AMMO", label: "Ammo" },
	{ value: "ALCH", label: "Potion or food" }, { value: "INGR", label: "Ingredient" }, { value: "BOOK", label: "Book" }, { value: "SCRL", label: "Scroll" },
	{ value: "SLGM", label: "Soul gem" }, { value: "MISC", label: "Misc item" }, { value: "KEYM", label: "Key" }, { value: "LIGH", label: "Torch" }];
const IS_OPS = [{ value: "is", label: "is" }, { value: "not", label: "is not" }];
// `text`: typed, and a comma lists several ("journal, diary": any of them; with "excludes", none of them).
const FILTER_FIELDS = [
	{ value: "type", label: "Type", choices: FILTER_TYPES },
	{ value: "name", label: "Name", text: true, ops: [{ value: "is", label: "contains" }, { value: "not", label: "excludes" }] },
	{ value: "keyword", label: "Keyword", text: true },
	{ value: "plugin", label: "Plugin", text: true },
	{ value: "enchanted", label: "Enchanted", choices: [{ value: "true", label: "Yes" }, { value: "false", label: "No" }] },
	{ value: "weaponType", label: "Weapon type", choices: [{ value: "OneHandSword", label: "Sword" }, { value: "OneHandDagger", label: "Dagger" },
		{ value: "OneHandAxe", label: "War axe" }, { value: "OneHandMace", label: "Mace" }, { value: "TwoHandSword", label: "Greatsword" },
		{ value: "TwoHandAxe", label: "Battleaxe or warhammer" }, { value: "Bow", label: "Bow" }, { value: "Crossbow", label: "Crossbow" },
		{ value: "Staff", label: "Staff" }, { value: "HandToHand", label: "Hand to hand" }] },
	{ value: "armorType", label: "Armor type", choices: [{ value: "Light", label: "Light" }, { value: "Heavy", label: "Heavy" }, { value: "Clothing", label: "Clothing" }] },
];
const filterField = (f) => FILTER_FIELDS.find((x) => x.value === f) ?? FILTER_FIELDS[0];
const MATCH_OPTIONS = [{ value: "all", label: "All" }, { value: "any", label: "Any" }];
const FILTER_TIPS = {
	open: "Advanced: a filter of your own, by type, name, keyword or plugin",
	name: "Filter name",
	values: "Several: separate with commas",
	match: "All conditions, or any one of them",
	add: "Add condition",
	beats: "Beats learned: what it takes comes here even when another container learned it",
	remove: "Remove condition",
	del: "Delete filter",
};

// The type a new filter starts from: the container's own (a Books chest: Book).
const ROOT_TYPES = { weapons: "WEAP", armor: "ARMO", ammo: "AMMO", alchemy: "ALCH", "alchemy.ingredients": "INGR", books: "BOOK", scrolls: "SCRL",
	soulgems: "SLGM", misc: "MISC", keys: "KEYM" };
function startType(patterns) {
	for (const p of patterns) {
		const id = isFilterId(p) ? filterGroup(p) : p.replace(/\.\*$/, "");
		const type = ROOT_TYPES[id] ?? ROOT_TYPES[id.split(".")[0]];
		if (type) return type;
	}
	return "BOOK";
}

// The builder's draft: one list of rows, All or Any, a text row's commas standing for several values. `extra`: the
// groups of a saved filter that don't fold into that (written by hand), kept and shown as they are.
function newDraft(patterns) {
	return { id: "", name: "", overLearned: false, any: false, rows: [{ field: "type", op: "is", value: startType(patterns) }, { field: "name", op: "is", value: "" }], extra: [] };
}
function draftOf(spec) {
	const [first = { any: false, conditions: [] }, ...rest] = spec.groups;
	const any = !!first.any;
	const rows = [];
	// Rows of one text field that one comma row says: positive ones under Any, negative ones under All.
	const merges = (c) => filterField(c.field).text && (any ? c.op === "is" : c.op === "not");
	for (const c of first.conditions) {
		const same = merges(c) && rows.find((r) => r.field === c.field && r.op === c.op);
		if (same) same.value += ", " + c.value; else rows.push({ ...c });
	}
	const extra = [];
	for (const g of rest) {
		const c0 = g.conditions[0];
		if (!any && g.any && c0 && filterField(c0.field).text && g.conditions.every((c) => c.field === c0.field && c.op === "is")) {
			rows.push({ field: c0.field, op: "is", value: g.conditions.map((c) => c.value).join(", ") });
		} else {
			extra.push(JSON.parse(JSON.stringify(g)));
		}
	}
	// Read back in one order (fields as listed, "is" before "not"), as the file keeps no order of its own.
	const rank = (r) => FILTER_FIELDS.findIndex((f) => f.value === r.field) * 2 + (r.op === "not" ? 1 : 0);
	rows.sort((a, b) => rank(a) - rank(b));
	return { id: spec.id, name: spec.name, overLearned: !!spec.overLearned, any, rows, extra };
}

// What the builder sends ({id, name, overLearned, groups}): empty rows left out; "journal, diary" under All becomes a
// group of its own (any of them), under Any or with "excludes" one row per value.
function filterSpec(draft) {
	const main = [];
	const groups = [];
	for (const r of draft.rows) {
		const values = filterField(r.field).text ? String(r.value ?? "").split(",").map((v) => v.trim()).filter(Boolean) : [String(r.value ?? "").trim()].filter(Boolean);
		const rows = values.map((value) => ({ field: r.field, op: r.op, value }));
		if (values.length > 1 && !draft.any && r.op === "is") groups.push({ any: true, conditions: rows }); else main.push(...rows);
	}
	const extra = draft.extra.map((g) => ({ any: g.any, conditions: g.conditions.filter((c) => String(c.value ?? "").trim()) }));
	return { id: draft.id ?? "", name: draft.name.trim(), overLearned: !!draft.overLearned,
		groups: [{ any: draft.any, conditions: main }, ...groups, ...extra].filter((g) => g.conditions.length) };
}

// What the filter being built takes in this home, asked of the plugin a moment after the last change
// ({t: "filterPreview", seq, items, names}); the last answer stays up while the next is on its way.
let filterPreviewSeq = 0;
function useFilterPreview(spec) {
	const from = useRef(filterPreviewSeq);
	const key = JSON.stringify(spec.groups);
	useEffect(() => {
		if (!spec.groups.length) return undefined;
		const timer = setTimeout(() => act("previewFilter", { filter: spec, seq: ++filterPreviewSeq }), 250);
		return () => clearTimeout(timer);
	}, [key]);
	const p = store.filterPreview;
	return spec.groups.length && p && p.seq > from.current ? p : null;
}

// One condition as a phrase: field and operator as quiet words, the value in its box, × to take it out. Four grid cells.
function FilterRow({ c, onChange, onRemove }) {
	const f = filterField(c.field);
	const setField = (field) => {
		const next = filterField(field);
		onChange({ field, op: "is", value: next.text ? (f.text ? c.value : "") : field === "type" ? "BOOK" : next.choices[0].value });
	};
	return html`<div class="filter-field"><${Dropdown} label="Field" shown=${false} value=${c.field} options=${FILTER_FIELDS} onChange=${setField} /></div>
		<div class="filter-op"><${Dropdown} label="Operator" shown=${false} value=${c.op} options=${f.ops ?? IS_OPS} onChange=${(op) => onChange({ op })} /></div>
		<div class="filter-value">${f.text ? html`<input class="field" value=${c.value} aria-label=${f.label} data-tip=${FILTER_TIPS.values} onInput=${(e) => onChange({ value: e.target.value })} />`
			: html`<${Dropdown} label=${f.label} shown=${false} value=${c.value} options=${f.choices} onChange=${(value) => onChange({ value })} />`}</div>
		<button class="filter-x" aria-label=${`${FILTER_TIPS.remove}: ${f.label}`} data-tip=${FILTER_TIPS.remove} onClick=${onRemove}>×</button>`;
}

// The funnel in the picker's search field: opens the builder in place of the tree, and closes it again.
function FilterToggle({ open, onClick, buttonRef }) {
	return html`<button ref=${buttonRef} class=${"search-filter" + (open ? " on" : "")} aria-expanded=${open} aria-label=${open ? "Back to categories" : "Advanced"}
		data-tip=${open ? "Back to categories · Esc" : FILTER_TIPS.open} onClick=${onClick}><${UiIcon} name="filter" /></button>`;
}

// The builder (DESIGN §7.3): the name where the search was, the conditions, one line of controls under them.
// `id`: the filter changed, else a new one for this container (`filterRef`).
function FilterBuilder({ id, patterns, filterRef, onClose, onDone, toggleRef }) {
	const saved = id ? filterOf(id) : null;
	const [draft, setDraft] = useState(() => (saved?.spec ? draftOf(saved.spec) : newDraft(patterns)));
	const [deleting, setDeleting] = useState(false);
	// Its Esc layer goes on after the picker's, also when a chip opens the two at once (a child's effects run first).
	const [ready, setReady] = useState(false);
	useEffect(() => setReady(true), []);
	useLayer(ready, onClose);
	const box = useRef(null);
	const nameField = useRef(null);
	useLayoutEffect(() => { nameField.current?.focus(); }, []);
	const spec = filterSpec(draft);
	const preview = useFilterPreview(spec);
	const problem = store.home?.filtersProblem;
	const backup = store.home?.filtersBackup;
	const setRows = (change) => setDraft((d) => ({ ...d, rows: change(d.rows) }));
	const focusRow = (i, what) => requestAnimationFrame(() => {
		const rows = box.current?.querySelectorAll(".filter-value") ?? [];
		const cell = rows[Math.min(i, rows.length - 1)];
		(what === "add" || !cell ? box.current?.querySelector(".filter-add") : cell.querySelector("input") ?? cell.querySelector(".dropdown-trigger"))?.focus();
	});
	const remove = (i) => { setRows((rows) => rows.filter((_, j) => j !== i)); focusRow(i, draft.rows.length > 1 ? "row" : "add"); };
	const add = () => { setRows((rows) => [...rows, { field: "name", op: "is", value: "" }]); focusRow(draft.rows.length, "row"); };
	const canSave = !!spec.name && spec.groups.length > 0 && problem !== "broken";
	const save = () => {
		if (!canSave) return;
		act("saveFilter", saved ? { filter: spec } : { filter: { ...spec, id: "" }, ref: filterRef });
		onDone();
	};
	const items = preview?.items ?? 0;
	const extraRows = (gi, g) => g.conditions.map((c, ci) => html`<${FilterRow} key=${`${gi}-${ci}`} c=${c}
		onChange=${(patch) => setDraft((d) => ({ ...d, extra: d.extra.map((x, k) => (k !== gi ? x : { ...x, conditions: x.conditions.map((y, l) => (l === ci ? { ...y, ...patch } : y)) })) }))}
		onRemove=${() => setDraft((d) => ({ ...d, extra: d.extra.map((x, k) => (k !== gi ? x : { ...x, conditions: x.conditions.filter((_, l) => l !== ci) })).filter((x) => x.conditions.length) }))} />`);
	return html`<div class="filter-builder" ref=${box} onKeyDown=${(e) => { if (e.target.tagName === "INPUT" && e.key === "Enter" && !e.repeat) save(); }}>
		<div class="search-box filtered"><label data-tip=${FILTER_TIPS.name}><${UiIcon} name="tag" /><input ref=${nameField} class="search" value=${draft.name} aria-label=${FILTER_TIPS.name} placeholder="Name"
			onInput=${(e) => { const name = e.target.value; setDraft((d) => ({ ...d, name })); }} />
			${preview ? html`<span class="filter-count num" data-tip=${preview.names?.length ? preview.names.join(", ") + (items > preview.names.length ? ", ..." : "") : undefined}>${grouped(items)} ${items === 1 ? "item" : "items"}</span>` : null}</label><${FilterToggle} open=${true} buttonRef=${toggleRef} onClick=${onClose} /></div>
		${problem ? html`<div class="line filter-problem"><span class="reason err grow">${problem === "broken" ? "Filters.json can't be read" : "Filters.json is missing"}</span>
			${backup ? html`<${Btn} tip=${`Copy of ${backup}`} onClick=${() => act("restoreFilters")}>Restore<//>` : null}</div>` : null}
		<div class="filter-rows">${draft.rows.map((c, i) => html`<${FilterRow} key=${i} c=${c} onChange=${(patch) => setRows((rows) => rows.map((r, j) => (j === i ? { ...r, ...patch } : r)))}
			onRemove=${() => remove(i)} />`)}
			${draft.extra.map((g, gi) => html`<div key=${"sep" + gi} class="filter-sep" data-tip=${g.any ? "And any of" : "And all of"}></div>${extraRows(gi, g)}`)}</div>
		<div class="filter-foot">${deleting ? html`<span class="grow"></span><${ConfirmActions} label=${`Delete ${saved.name}`} onYes=${() => { act("deleteFilter", { id: saved.id }); onDone(); }}
				onCancel=${() => { setDeleting(false); focusAfterRender({ get current() { return box.current?.querySelector(".filter-delete"); } }); }} />` : html`
			<button class="icon-btn filter-add" aria-label=${FILTER_TIPS.add} data-tip=${FILTER_TIPS.add} onClick=${add}><${UiIcon} name="add" /></button>
			${draft.rows.length > 1 ? html`<div class="filter-match"><${Dropdown} label="Match" shown=${false} tip=${FILTER_TIPS.match} value=${draft.any ? "any" : "all"} options=${MATCH_OPTIONS}
				onChange=${(v) => setDraft((d) => ({ ...d, any: v === "any" }))} /></div>` : null}
			<button class=${"icon-btn filter-beats" + (draft.overLearned ? " on" : "")} role="switch" aria-checked=${draft.overLearned} aria-label="Beats learned" data-tip=${FILTER_TIPS.beats}
				onClick=${() => setDraft((d) => ({ ...d, overLearned: !d.overLearned }))}><${UiIcon} name="beats" /></button>
			<span class="grow"></span>
			${saved ? html`<button class="icon-btn filter-delete" aria-label=${FILTER_TIPS.del} data-tip=${FILTER_TIPS.del} onClick=${() => setDeleting(true)}><${UiIcon} name="trash" /></button>` : null}
			<${Btn} kind="primary" disabled=${!canSave} onClick=${save}>Save<//>`}</div></div>`;
}

// The category tree with checks: roots as "<root>.*", children by id, "*" first.
function CategoryPicker({ patterns, onToggle, onClose, everything = true, learnedBy, filterRef, edit }) {
	const [query, setQuery] = useState("");
	const [open, toggleOne] = useFolds();
	const toggle = foldOne(open, toggleOne);
	// The Advanced builder in place of the tree: {id} of the filter changed, {id: null} for a new one.
	const [advanced, setAdvanced] = useState(() => (filterRef && edit ? { id: edit } : null));
	const advancedButton = useRef(null);
	const closeAdvanced = () => { setAdvanced(null); focusAfterRender(advancedButton); };
	useLayer(true, onClose);
	const only = useRef(null);
	const box = useRef(null);
	const all = everything && patterns.includes("*");
	useLayoutEffect(() => { if (all) only.current?.focus(); }, [all]);
	const tree = categoryTree();
	if (!tree) return null;
	if (advanced) return html`<div class="picker" ref=${box}><${FilterBuilder} key=${advanced.id ?? ""} id=${advanced.id} patterns=${patterns} filterRef=${filterRef}
		toggleRef=${advancedButton} onClose=${closeAdvanced} onDone=${onClose} /></div>`;
	if (all) return html`<div class="picker"><div class="options"><button ref=${only} class="opt" role="checkbox" aria-checked=${true} onClick=${() => { setQuery(""); onToggle("*"); }}>
		<span class="box on"></span><span class="name">Everything</span></button></div></div>`;
	const q = query.trim().toLowerCase();
	let rows = categoryRows(tree, query, false, open);
	if (everything && (!q || "everything".includes(q))) rows.push({ pattern: "*", name: "Everything", depth: 0 });
	const hits = q ? rows.filter((r) => r.match !== false) : [];
	if (hits.length === 1 && choiceState(patterns, hits[0].pattern) !== "part") rows = [{ ...hits[0], depth: 0, flat: true }];
	// A group's own categories: a filter shown under it isn't one ("*" and "books.*" don't take it).
	const kidsOf = (id) => (id === "*" ? tree.roots.filter((k) => k.id !== "user") : tree.byId.has(id) ? ownChildren(tree, tree.byId.get(id)) : []);
	const patternOf = (n) => (ownChildren(tree, n).length ? n.id + ".*" : n.id);
	const filterChosen = (r) => (tree.byId.get(r.id)?.children ?? []).some((i) => isFilterId(tree.nodes[i].id) && !tree.nodes[i].id.startsWith(r.id + ".") && patterns.includes(tree.nodes[i].id));
	const idOf = (pattern) => pattern.replace(/\.\*$/, "");
	// The chosen group a category sits in: the widest one ("*" when Everything is chosen without its own row).
	const coveredBy = (pattern) => patterns.filter((p) => covers(p, pattern)).sort((a, b) => (a === "*" ? -1 : b === "*" ? 1 : a.length - b.length))[0];
	const focusOn = (pattern) => requestAnimationFrame(() => box.current?.querySelector(`.opt[data-pattern="${pattern}"]`)?.focus());
	// Unchecking a category inside a chosen group: the group's other categories in (down the path to it), then the
	// group out, so the container never has none on the way; the category and anything saved inside it go too.
	const exclude = (wide, target) => {
		const tid = idOf(target);
		const adds = [];
		for (let node = wide === "*" ? { id: "*" } : tree.byId.get(idOf(wide)); node && node.id !== tid;) {
			const kids = kidsOf(node.id);
			const next = kids.find((k) => tid === k.id || tid.startsWith(k.id + "."));
			if (!next) return;
			for (const k of kids) if (k !== next) adds.push(patternOf(k));
			node = next;
		}
		for (const p of adds) if (!patterns.includes(p)) onToggle(p);
		onToggle(wide);
		for (const p of patterns) if (p !== wide && patternMatches(target, idOf(p))) onToggle(p);
		focusOn(target);
	};
	// Checking the last unchecked category of a group checks the group: the group in, then its categories out.
	const include = (r) => {
		if (isFilterId(r.id)) { onToggle(r.pattern); focusOn(r.pattern); return; }  // a filter is chosen alone, never as its group
		const parentId = r.id?.includes(".") ? r.id.slice(0, r.id.lastIndexOf(".")) : null;
		const parent = parentId ? tree.byId.get(parentId) : null;
		const siblings = parent ? kidsOf(parent.id) : [];
		if (!parent || !siblings.every((k) => k.id === r.id || patterns.includes(patternOf(k)))) {
			onToggle(r.pattern);
			focusOn(r.pattern);
			return;
		}
		const group = patternOf(parent);
		onToggle(group);
		for (const p of patterns) if (patternMatches(group, idOf(p))) onToggle(p);
		focusOn(group);
	};
	const quietDot = (r) => (r.pattern === "*" && !iconOf("*")) || (!q && r.depth > 0 && markOf(r.pattern) === markOf(isFilterId(r.id) ? filterGroup(r.id) : r.pattern.split(".")[0]));
	// What this container learned per category: a hint at what it already takes.
	const learned = (pattern) => learnedBy ? Object.entries(learnedBy).filter(([id]) => patternMatches(pattern, id)).reduce((n, [, c]) => n + c, 0) : 0;
	return html`<div class="picker" ref=${box}>
		<${Search} value=${query} onInput=${setQuery} placeholder="Category"
			action=${filterRef ? html`<${FilterToggle} open=${false} buttonRef=${advancedButton} onClick=${() => setAdvanced({ id: null })} />` : null} />
		<div class="options">${rows.map((r) => {
			const state0 = choiceState(patterns, r.pattern);
			// A group whose own categories are chosen (Potions under Alchemy) shows a mark, still choosable as a whole.
			const state = !state0 && r.group && (patterns.some((p) => p !== "*" && patternMatches(r.pattern, p.replace(/\.\*$/, ""))) || filterChosen(r)) ? "some" : state0;
			if (r.match === false && state !== "on" && state !== "part") return html`<${TreeRow} key=${r.pattern} row=${r} searching=${true} inline=${true}><div class="opt path">${r.name}</div><//>`;
			// A chosen group shown only because it holds the matches: unchecking it there would take the whole group off
			// for a narrower search, so it is a label and its matches below are checked.
			if (q && r.match === false) return html`<${TreeRow} key=${r.pattern} row=${r} searching=${true} inline=${true}><div class="opt covered-row">
				<${Mark} p=${r.pattern} /><span class="name">${r.name}<span class="muted"> · chosen</span></span></div><//>`;
			const checked = state === "on" || state === "part";
			const l0 = r.pattern === "*" || state === "part" ? 0 : learned(r.pattern);
			const l = l0 && r.group && rows.some((o) => o !== r && o.pattern !== "*" && patternMatches(r.pattern, o.pattern.replace(/\.\*$/, "")) && learned(o.pattern) === l0) ? 0 : l0;
			const click = () => state === "part" ? exclude(coveredBy(r.pattern), r.pattern) : state === "on" ? (onToggle(r.pattern), focusOn(r.pattern)) : include(r);
			return html`<${TreeRow} key=${r.pattern} row=${r} toggle=${toggle} searching=${!!q} inline=${r.flat || !!q}><button class="opt" role="checkbox" data-pattern=${r.pattern}
				aria-checked=${state === "some" ? "mixed" : checked} onClick=${click}>
				<span class=${"box " + (checked ? "on" : state)}></span><${Mark} p=${r.pattern} quiet=${quietDot(r)} />
				<span class="name">${r.name}</span>${l ? html`<span class="count">${l} learned</span>` : null}
				</button>${filterRef && filterOf(r.id)?.spec ? html`<button class="row-edit" aria-label=${`Edit ${r.name}`} data-tip="Edit filter" onClick=${() => setAdvanced({ id: r.id })}><${UiIcon} name="edit" /></button>` : null}<//>`;
		})}${!rows.length ? html`<div class="picker-empty muted">No matching categories</div>` : null}</div></div>`;
}

// A flat list of patterns (a display's choices).
function ChoicePicker({ patterns, choices, onToggle, onClose }) {
	useLayer(true, onClose);
	const list = useRef(null);
	const shownChoices = choices.filter((c) => !(choiceState(patterns, c.pattern) === "part" && patterns.some((p) => covers(p, c.pattern) && choices.some((o) => o.pattern === p))));
	const dots = new Set(shownChoices.map((c) => markOf(c.pattern))).size > 1;
	useLayoutEffect(() => { (list.current?.querySelector('.opt[aria-checked="true"]') ?? list.current?.querySelector(".opt:not(:disabled)"))?.focus(); }, []);
	const coverOf = (c) => patterns.find((p) => covers(p, c.pattern));
	const under = new Map();
	for (const c of choices) if (choiceState(patterns, c.pattern) === "part") { const p = coverOf(c); if (p) under.set(p, (under.get(p) ?? 0) + 1); }
	const folded = (p) => (under.get(p) ?? 0) >= 1 && choices.some((c) => c.pattern === p);
	const others = (p) => choices.some((c) => c.pattern !== p && coverOf(c) !== p);
	// In first (unless saved already), then the wider one out: the display never has none. Choices saved inside it stay.
	const narrow = (wide, target) => {
		if (!patterns.includes(target)) onToggle(target);
		onToggle(wide);
		requestAnimationFrame(() => list.current?.querySelector(`.opt[data-pattern="${target}"]`)?.focus());
	};
	const [onlyOpen, setOnlyOpen] = useState(() => new Set());
	const toggleOnly = (p) => setOnlyOpen((s) => { const n = new Set(s); n.has(p) ? n.delete(p) : n.add(p); return n; });
	return html`<div class="picker"><div class="options" ref=${list}>${choices.map((c) => {
		const state = choiceState(patterns, c.pattern);
		if (state === "part" && folded(coverOf(c))) return null;
		// Narrowing is one press: the narrower choice goes in before the wider one comes out, so the display never has none.
		if (state === "on" && folded(c.pattern)) {
			const narrower = choices.filter((o) => o.pattern !== c.pattern && coverOf(o) === c.pattern);
			// One replacement shows inline (Only Skill books); several fold under the group's chevron (Right / Left).
			const many = narrower.length > 1;
			const shown = !many || onlyOpen.has(c.pattern);
			return html`<div key=${c.pattern} class="choice-group"><div class="tree-row choice-row" data-depth="0"><button class="opt" role="checkbox" data-pattern=${c.pattern} aria-checked=${true} onClick=${() => onToggle(c.pattern)}>
				<span class="box on"></span>${dots ? html`<${Mark} p=${c.pattern} />` : null}<span class="name">${choiceLabel(c)}</span></button>
				${many ? html`<button class="twist" tabIndex="-1" aria-expanded=${shown} aria-label=${`${shown ? "Fold" : "Unfold"} ${choiceLabel(c)}`} onClick=${() => toggleOnly(c.pattern)}><span class="chevron" aria-hidden="true"></span></button>` : null}</div>
				${shown ? narrower.map((o) => html`<div key=${"only:" + o.pattern} class="tree-row" data-depth="1"><button class="opt only" data-only=${o.pattern} onClick=${() => narrow(c.pattern, o.pattern)}>
					<span class="box-slot"></span>${dots ? html`<${Mark} p=${o.pattern} />` : null}<span class="name">Only ${choiceLabel(o)}</span></button></div>`) : null}</div>`;
		}
		if (state === "part") return html`<div key=${c.pattern} class="opt covered covered-row"><span class="box-slot"></span>
			${dots ? html`<${Mark} p=${c.pattern} />` : null}<span class="name">${choiceLabel(c)}</span><span class="count">Included</span></div>`;
		return html`<div key=${c.pattern} class="choice-group"><div class="tree-row choice-row" data-depth="0"><button class="opt" role="checkbox" data-pattern=${c.pattern} aria-checked=${state === "on"}
			onClick=${() => onToggle(c.pattern)}><span class=${"box " + state}></span>
			${dots ? html`<${Mark} p=${c.pattern} />` : null}<span class="name">${choiceLabel(c)}</span></button></div></div>`;
	})}</div></div>`;
}

function Categories({ patterns, choices, onToggle, open, setOpen, disabled, learnedBy, headDone, refocus, none, exitLabel = "Done", filterRef }) {
	const trigger = useRef(null);
	const shown = open && !disabled;
	const [editing, setEditing] = useState(null);  // the filter whose chip opened the picker, straight into its builder
	useEffect(() => { if (!shown) setEditing(null); }, [shown]);
	const close = () => { setOpen(false); if (headDone) refocusCard(refocus); else focusAfterRender(trigger); };
	const chips = useRef(null);
	const removeAt = (pattern, i) => { onToggle(pattern); requestAnimationFrame(() => (chips.current?.querySelectorAll(".chip .x")[i] ?? trigger.current)?.focus()); };
	const Picker = choices ? ChoicePicker : CategoryPicker;
	const full = choices ? choices.length > 0 && choices.every((c) => choiceState(patterns, c.pattern)) : patterns.includes("*");
	const chipDots = !choices || new Set(choices.map((c) => markOf(c.pattern))).size > 1;
	return html`<div class="category-control">
		${shown && headDone ? null : html`<div class="chips" ref=${chips}>${(shown ? [] : patterns.filter((p) => !patterns.some((q) => covers(q, p)))).map((pattern, i) => {
			const choice = choices?.find((c) => c.pattern === pattern);
		const name = choice ? choiceLabel(choice) : patternName(pattern);
			const content = html`${chipDots && (pattern !== "*" || iconOf("*")) ? html`<${Mark} p=${pattern} />` : null}${name}`;
			if (!disabled && full && !shown) return html`<span key=${pattern} class="chip split"><button ref=${trigger} class="chip-open" aria-label=${`Change ${name}`} aria-expanded=${false}
				onClick=${() => setOpen(true)}>${content}<span class="chevron" aria-hidden="true"></span></button><button class="x" aria-label=${`Remove ${name} category`} onClick=${() => removeAt(pattern, i)}>×</button></span>`;
			// A filter's chip opens its builder; × still takes it off the container.
			if (!choices && !disabled && filterRef && filterOf(pattern)?.spec) return html`<span key=${pattern} class="chip split"><button class="chip-open" aria-label=${`Edit ${name}`}
				onClick=${() => { setEditing(pattern); setOpen(true); }}>${content}</button><button class="x" aria-label=${`Remove ${name} category`} onClick=${() => removeAt(pattern, i)}>×</button></span>`;
			return disabled ? html`<span key=${pattern} class="chip static">${content}</span>`
				: html`<span key=${pattern} class="chip removable">${content}<button class="x" aria-label=${`Remove ${name} category`} onClick=${() => removeAt(pattern, i)}>×</button></span>`;
		})}
		${none && !shown && !patterns.length ? html`<span class="chips-none">${none}</span>` : null}
		${!disabled && (shown || !full) ? html`<${Btn} buttonRef=${trigger} kind="category-trigger" expanded=${shown} onClick=${shown ? close : () => setOpen(true)}>
			${shown ? exitLabel : "Add category"}<//>` : null}</div>`}
		${shown ? html`<${Picker} patterns=${patterns} choices=${choices} learnedBy=${learnedBy} onToggle=${onToggle} onClose=${close} filterRef=${filterRef} edit=${editing} />` : null}
	</div>`;
}

// Closes the page, as Esc does from the top: the window's own X (the hotkey card's corner, the manager's head).
function CloseX({ extra = "" }) {
	return html`<button class=${"btn close-x" + extra} aria-label="Close" data-tip="Close · Esc" onClick=${closePage}>
		<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M3.5 3.5L12.5 12.5M12.5 3.5L3.5 12.5" /></svg></button>`;
}

// A card in the manager's detail pane hides its X (style.css): the manager's own X closes it.
function Card({ title, meta, wide, children, foot, nav, titleNode, action }) {
	const hasFoot = foot && (Array.isArray(foot) ? foot.some(Boolean) : true);
	const head = titleNode ?? (title ? html`<h2 class="title">${title}</h2>` : null);
	return html`<section class=${"card" + (wide ? " wide" : "")}>
		${head || meta || action ? html`<header class="card-head"><div class="title-row"><img class="brand" src="img/logo.png" alt="" />${head}
			${meta ? html`<div class="meta">${meta}</div>` : null}${action ?? null}<${CloseX} extra=${action ? "" : " alone"} /></div></header>` : null}
		${children ? html`<div class="card-body">${children}</div>` : null}
		${hasFoot || nav ? html`<footer class=${"card-foot" + (nav ? " has-nav" : "") + (nav && !hasFoot ? " nav-only" : "")}><div class="foot-verbs">${foot}</div>${nav}</footer>` : null}</section>`;
}

function ManageHome({ tab, sel }) {
	return html`<${Btn} kind="nav" onClick=${() => { set({ view: "manager", tab, sel }); requestAnimationFrame(focusFirst); }}>Manage home<//>`;
}

function Line({ label, children }) {
	return html`<div class="line">${label ? html`<span class="label">${label}</span>` : null}<div class="grow">${children}</div></div>`;
}

// ---- Container ----------------------------------------------------------------------------------------------

function roleOf(row) {
	return row.master ? "master" : row.ignored ? "off" : row.sell ? "sell" : row.managed ? "sorted" : null;
}

// What making a container the master or removing it clears (Controller::MakeMaster, Remove): asked only when any.
// "Clears routing: Potions, Ingredients · 12 learned": what Master or Remove takes off the container, never its items.
function lossText(row) {
	const routes = [routesText(row.patterns),
		row.forms ? plural(row.forms, "item route", "item routes") : ""].filter(Boolean).join(", ");
	const parts = [routes ? `routing: ${routes}` : "", row.learned ? `${row.learned}\u00a0learned` : "",
		row.declined?.length ? plural(row.declined.length, "declined suggestion", "declined suggestions") : ""].filter(Boolean);
	return parts.length ? "Clears " + parts.join(" · ") : "";
}

function lossesOf(row) {
	return [routesText(row.patterns), row.learned ? `${row.learned}\u00a0learned` : "",
		row.forms ? plural(row.forms, "item", "items") : "", row.declined?.length ? plural(row.declined.length, "declined suggestion", "declined suggestions") : ""].filter(Boolean);
}

// Timed selling's hours (0: never), or null when the settings haven't arrived (then the sell role asks).
function sellHours() {
	const h = store.global?.settings?.selling?.autoSellHours;
	return typeof h === "number" ? h : null;
}

function makeMasterOf(row) {
	if (row.extraArea) act("makeAreaMaster", { ref: row.ref, area: row.extraArea });
	else act("makeMaster", { ref: row.ref });
}

function masterCandidates(home, current) {
	return home.containers.filter((r) => r.ref !== current.ref && r.available && !r.remote);
}

// The master's own way out: another container takes over (asked only when that one would lose something).
function ChangeMaster({ current, onDone }) {
	const [asking, setAsking] = useState(null);
	const home = store.home;
	const rows = masterCandidates(home, current);
	const named = new Map();
	for (const r of rows) named.set(r.label, [...(named.get(r.label) ?? []), r]);
	const nameOf = (r) => {
		const same = named.get(r.label);
		if (same.length < 2) return r.label;
		if (r.area && same.filter((o) => o.area === r.area).length === 1) return `${r.label} · ${r.area}`;
		return `${r.label} ${same.indexOf(r) + 1}`;
	};
	const take = (r) => {
		setAsking(null); store.promoted = null;
		if (store.changeFrom === "card") store.awaitMaster = r.ref;
		store.changeFrom = null; onDone(); makeMasterOf(r);
		requestAnimationFrame(() => document.querySelector(".rail-list .item.on")?.focus());
	};
	const list = useRef(null);
	const last = useRef(null);
	useLayoutEffect(() => {
		if (asking) return;
		const rowsNow = [...(list.current?.querySelectorAll(".list-row") ?? [])];
		(rowsNow.find((el) => el.dataset.ref === last.current) ?? rowsNow[0])?.focus();
	}, [asking]);
	// Every choice asks: the master is where everything lands, so it never moves on one stray click.
	const chosen = asking ? rows.find((r) => r.ref === asking) : null;
	if (chosen) {
		const note = chosen.warning || chosen.note;
		return html`<div class="list change-list" ref=${list}><div class="ask-row change-ask"><span class="grow">
			<span class="sub-line">${nameOf(chosen)} becomes the master: everything you deposit lands there first.</span>
			<span class="sub-line muted">${current.label} stops being the master; what is in it stays.</span>
			${lossText(chosen) ? html`<span class="sub-line muted">${lossText(chosen)}</span>` : null}${note ? html`<span class="sub-line reason">${note}</span>` : null}</span>
			<${ConfirmActions} label=${`Make ${nameOf(chosen)} master`} danger=${!!lossText(chosen)} onYes=${() => take(chosen)} onCancel=${() => setAsking(null)} /></div></div>`;
	}
	return html`<div class="list change-list" ref=${list}>
		${rows.length ? html`<div class="list-head" aria-hidden="true"><span class="grow">Container</span><span>Takes now</span></div>` : null}
		${rows.map((r) => {
		const loses = lossesOf(r);
		const note = r.warning || r.note;
		return html`<button key=${r.ref} class="list-row btn" data-ref=${r.ref} onClick=${() => { last.current = r.ref; setAsking(r.ref); }}>
				<span class="grow">${nameOf(r)}${r.area && !nameOf(r).includes(r.area) ? html`<span class="muted"> · ${r.area}</span>` : null}</span>
				<span class="muted loss">${loses.length ? loses.join(" · ") : "Nothing yet"}</span>
				${note ? html`<span class="sub-line reason note-line">${note}</span>` : null}</button>`;
	})}${!rows.length ? html`<div class="muted list-row">No other container</div>` : null}</div>`;
}

// A detail that has become one task (a picker, a name, a question) hides the manager's rail and bars until it ends.
function useSolo(active) {
	useEffect(() => { if (active !== !!store.detailSolo) set({ detailSolo: active }); }, [active]);
	useEffect(() => () => { if (store.detailSolo) set({ detailSolo: false }); }, []);
}

function ContainerCard({ row, inManager, railArea }) {
	const [renaming, setRenaming] = useState(false);
	const [label, setLabel] = useState(row.label);
	const [categoriesOpen, setCategoriesOpen] = useState(false);
	const [ask, setAsk] = useState(null);  // the one role question open: "master" or "sell"
	const [pending, setPending] = useState(false);  // Storage chosen on a container with nothing to route: it is set up by its first category
	const masterButton = useRef(null);
	const sellButton = useRef(null);
	const renameButton = useRef(null);
	const nameField = useRef(null);
	const closeRename = () => { setRenaming(false); focusAfterRender(renameButton); };
	useLayer(renaming, closeRename);
	useLayoutEffect(() => { if (renaming) { nameField.current.focus(); nameField.current.select(); } }, [renaming]);

	const ref = row.ref;
	const role = roleOf(row);
	const unavailable = !row.available;
	const home = store.home;
	const masterNow = home?.containers?.[home.masterRow];

	const loses = lossesOf(row);
	const renamed = !!row.gameName && row.label !== row.gameName;
	const name = row.label;
	const [learnedOpen, setLearnedOpen] = usePref(`card.learned.${row.ref}`, false);
	const [routingOpen, setRoutingOpen] = usePref(`card.routing.${row.ref}`, false);
	const routingButton = useRef(null);
	useLayer(routingOpen && !!row.declined?.length, () => { setRoutingOpen(false); focusAfterRender(routingButton); });
	useEffect(() => { if (learnedOpen && !row.learned) setLearnedOpen(false); if (routingOpen && !row.declined?.length) setRoutingOpen(false); });
	const learnedButton = useRef(null);
	useLayer(learnedOpen && !!row.learned, () => { setLearnedOpen(false); focusAfterRender(learnedButton); });
	// Clear, Remove, Off and Forget ask in the question window (the user's rule: a destructive verb always asks).
	const clearCategories = () => confirmBox(`Clear ${name}'s categories?\n${routesText(row.patterns)} stop going here. What is inside stays.`,
		"Clear categories", () => act("clearCategories", { ref }));
	const removeFromSetup = () => confirmBox(`Remove ${name} from the setup?\n${lossText(row) ? lossText(row) + ". " : ""}What is inside stays.`,
		"Remove from setup", () => act("remove", { ref }));
	const forgetLearned = () => confirmBox(`Forget what ${name} learned?\n${plural(row.learned, "learned item goes", "learned items go")} by category again. No items move.`,
		"Forget", () => act("forgetLearned", { ref }));
	const clearDeclined = () => confirmBox(`Clear ${name}'s declined suggestions?\nDova Stash may suggest them again.`,
		"Clear all", () => act("clearDeclined", { ref, category: "" }));
	// A picker (categories, Retrieve) opens under the row that opened it and the card stays as it is (the user's rule,
	// 2026-12-08: "just have it expand below"); a name or a question still has the card to itself.
	useSolo(inManager && (renaming || !!ask));
	const setRole = (r) => {
		// Master clears the container's categories and what it learned (Controller::MakeMaster): asked only when there is any.
		if (r === "master") { setCategoriesOpen(false); setPending(false); if (loses.length || row.warning || row.note) setAsk("master"); else makeMaster(); return; }
		// Storage picked but no category yet: nothing was saved, so any other role just drops it.
		if (pending) { setPending(false); setCategoriesOpen(false); if (r === "off") return; }
		// A sell chest sells by itself only with timed selling on: asked then; otherwise selling waits for Sell (which asks).
		if (r === "sell") { setCategoriesOpen(false); if (sellHours() === 0) { setAsk(null); act("setSell", { ref, on: true }); } else setAsk("sell"); return; }
		setAsk(null);
		if (r === "off") {
			if (role === "off" || role === null) return;  // not in the setup: Off already
			confirmBox(`Turn ${name} off?\nNothing is sorted into it or learned for it until you turn it on again. What is inside and its categories stay.`,
				"Turn off", () => { setCategoriesOpen(false); setPending(false); act("setIgnored", { ref, on: true }); });
			return;
		}
		// r === "sorted" (Storage). With nothing to route it shows as chosen with the picker open; the first category sets it up.
		if (role === null || (role === "off" && !row.patterns.length && !row.forms && !row.learned)) { setPending(true); setCategoriesOpen(true); return; }
		// Off keeps the sell flag underneath, unseen in the snapshot, so it is cleared first.
		if (row.sell || role === "off") act("setSell", { ref, on: false });
		if (role === "off") act("setIgnored", { ref, on: false });
	};
	const makeMaster = () => {
		setAsk(null);
		setCategoriesOpen(false);
		if (!inManager) { store.promoted = row.ref; }
		makeMasterOf(row);
	};
	const rename = () => {
		closeRename();
		const next = label.trim();
		if (next !== row.label) act("setLabel", { ref, label: next === row.gameName ? "" : next });
	};

	const canSave = label.trim() !== "" && label.trim() !== row.label;
	const titleNode = renaming
		? html`<input class="title-edit" aria-label="Container name" value=${label} ref=${nameField}
			onInput=${(e) => setLabel(e.target.value)} onKeyDown=${(e) => { if (e.key === "Enter" && !e.repeat && canSave) rename(); }} />`
		: html`<h2 class="title">${row.label}</h2>`;
	const meta = [row.master ? "Master" : role === null && inManager && !unavailable ? "Not set up" : "", row.area && row.area === railArea ? "" : row.area || (inManager ? "" : home?.hereArea), row.remote ? "Remote" : ""].filter(Boolean).join(" · ");

	const key = keyCounter(inManager);
	// A new container's categories come with Storage (it opens the picker); an unbuilt one shows them only in the manager.
	const showCategories = (role === "sorted" || role === "sell" || (pending && categoriesOpen)) && (!unavailable || inManager);
	// In the manager the master's verbs above are the white fill; Open steps back.
	const openKind = inManager || role === null || role === "off" ? "" : "primary";
	const foot = renaming ? html`
		<${Btn} kind="primary" disabled=${!canSave} onClick=${rename}>Save name<//>
		${renamed ? html`<${Btn} onClick=${() => { closeRename(); act("setLabel", { ref, label: "" }); }}>Restore name<//>` : null}
		<${Btn} onClick=${closeRename}>Cancel<//>` : unavailable && !inManager ? null : html`
		${!unavailable && (inManager || role !== null) ? html`<${Btn} kind=${openKind} hotkey=${key()} onClick=${() => act("browse", { ref }, true)}>Open<//>` : null}
		${inManager || (role !== null && role !== "off") ? html`<${Btn} buttonRef=${renameButton} hotkey=${key()} onClick=${() => { setLabel(row.label); setRenaming(true); }}>Rename<//>` : null}
		${role === "sell" && row.available && home?.sell?.items && (home.sell.byChest ? home.sell.byChest[ref] > 0 : true) ? html`<${Btn} hotkey=${key()} onClick=${() => act("sellNow", { ref })}>${home.sell.byChest?.[ref] > 0 ? (home.sell.byChest[ref] === 1 ? "Sell 1 item" : `Sell ${home.sell.byChest[ref]} items`) : "Sell now"}<//>` : null}
		${inManager && row.patterns.length > 2 && (role === "sorted" || role === "sell") ? html`<${Btn} tip=${TIPS.clearCategories} onClick=${clearCategories}>Clear categories<//>` : null}
		${!row.master && (row.managed || row.learned) && (inManager || role === "off") ? html`<${Btn} hotkey=${key()} tip=${TIPS.removeContainer}
			onClick=${removeFromSetup}>Remove from setup<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="containers" sel=${ref} />`;
	const includeBody = unavailable || row.warning || !row.master || inManager;

	if (renaming) return html`<${Card} titleNode=${titleNode} foot=${foot} />`;
	// A question, a removal, Retrieve or a new master has the card to itself.
	// Once there is a master, only Change master (on the master's card) picks another: a stray click never moves it.
	const masterTaken = row.extraArea ? home?.containers?.some((c) => c.master && c.extraArea === row.extraArea) : !!masterNow;
	// Like the master, the sell chest is changed from its own card: no other container offers Sell chest while one is set.
	const sellTaken = home?.containers?.some((c) => c.ref !== ref && c.sell && !c.ignored && !c.master && (c.extraArea ?? null) === (row.extraArea ?? null));
	// A container not in the setup sorts nothing: it reads Off (the user's ask), and Storage or Sell chest sets it up.
	// A role picked but not yet saved (Storage waiting for its first category) shows as the chosen one.
	const roleSeg = html`<${Seg} label="Container role" value=${pending ? "sorted" : role ?? "off"} onChange=${setRole} options=${[
		{ value: "sorted", label: "Storage", tip: TIPS.roleSorted },
		...(masterTaken && role !== "master" ? [] : [{ value: "master", label: "Master", buttonRef: masterButton, tip: TIPS.roleMaster }]),
		...(sellTaken && role !== "sell" ? [] : [{ value: "sell", label: "Sell chest", buttonRef: sellButton, tip: TIPS.roleSell }]),
		{ value: "off", label: "Off", tip: TIPS.roleOff }]} />`;
	if (ask) return html`<${Card} titleNode=${titleNode}>
		${ask === "master" ? html`<div class="ask-row"><span class="muted grow">${lossText(row)}${row.warning || row.note ? html`<span class=${"reason" + (lossText(row) ? " sub-line" : "")}>${row.warning || row.note}</span>` : null}</span>
			<${ConfirmActions} label=${masterNow && masterNow.ref !== ref ? `Replace ${masterNow.label} as master` : "Make master"} danger=${!!lossText(row)} onYes=${makeMaster} onCancel=${() => { setAsk(null); focusAfterRender(masterButton); }} /></div>`
			: html`<div class="ask-row"><span class="muted grow">${sellHours() ? `Auto-sell after ${sellHours()} h` : "Sells what goes in"}</span><${ConfirmActions} label="Make sell chest" onYes=${() => { setAsk(null); setCategoriesOpen(false); focusAfterRender(sellButton); act("setSell", { ref, on: true }); }}
				onCancel=${() => { setAsk(null); focusAfterRender(sellButton); }} /></div>`}<//>`;
	const r = true;
	const changeMaster = row.master && inManager && r && masterCandidates(home, row).length
		? html`<${Btn} kind="head-action change-master" onClick=${() => set({ changingMaster: true })}>Change master<//>` : null;
	return html`<${Card} titleNode=${titleNode} meta=${r && !changeMaster ? meta : ""} foot=${r ? foot : null} nav=${r ? nav : null} action=${changeMaster}>
		${includeBody ? html`
		${unavailable && r ? html`<div class="reason">${row.reason ?? "Out of reach"}</div>` : null}
		${row.master && inManager && !unavailable ? html`<${HomeVerbs} />` : null}
		${row.warning && r ? html`<div class="reason">${row.warning}</div>` : null}
			${row.note && r && !inManager && !unavailable && role !== null && row.note !== row.warning ? html`<div class="reason">${row.note}</div>` : null}
		${!row.master && !unavailable ? roleSeg : null}
		${showCategories && r ? html`<${Categories} patterns=${row.patterns} open=${categoriesOpen} setOpen=${(on) => { setCategoriesOpen(on); if (!on) setPending(false); }} disabled=${unavailable} learnedBy=${inManager ? row.learnedBy : null} filterRef=${ref}
			onToggle=${(pattern) => { if (pending) { setPending(false); act("setSell", { ref, on: false }); act("setIgnored", { ref, on: false }); } act("toggleCategory", { ref, pattern }); }} />` : null}
		${row.learned && inManager && r ? html`<button ref=${learnedButton} class="btn disclosure" aria-expanded=${learnedOpen} data-tip=${TIPS.learned} onClick=${() => setLearnedOpen(!learnedOpen)}>
			<span class="grow">Learned</span><span class="muted num">${plural(row.learned, "item", "items")}</span><span class="chevron" aria-hidden="true"></span></button>
			${learnedOpen ? html`<div class="line">${row.learnedText ? html`<span class="grow value wrap muted">${row.learnedText}</span>` : html`<span class="grow"></span>`}
				<${Btn} tip=${TIPS.forgetLearned} onClick=${forgetLearned}>Forget<//></div>` : null}` : null}
		${inManager && r && row.forms && !row.declined?.length ? html`<${Line} label="Items"><span class="num">${row.forms}</span><//>` : null}
		${inManager && r && row.declined?.length ? html`<button ref=${routingButton} class="btn disclosure" aria-expanded=${routingOpen} onClick=${() => setRoutingOpen(!routingOpen)}>
			<span class="grow">Routing</span>${routingOpen ? null : html`<span class="muted num">${[row.forms ? plural(row.forms, "item", "items") : "", row.declined?.length ? `${row.declined.length} declined` : ""].filter(Boolean).join(" · ")}</span>`}<span class="chevron" aria-hidden="true"></span></button>` : null}
		${row.forms && inManager && r && routingOpen ? html`<${Line} label="Items"><span class="num">${row.forms}</span><//>` : null}
		${inManager && r && routingOpen && row.declined?.length ? html`<${Line} label="Declined"><div class="chips">${row.declined.map((d) => html`
			<button class="chip" data-tip=${TIPS.askAgain} onClick=${() => act("clearDeclined", { ref, category: d.category })}>${d.name}<span class="x">↺</span></button>`)}
			${row.declined.length > 1 ? html`<${Btn} tip=${TIPS.askAgainAll} onClick=${clearDeclined}>Clear all<//>` : null}</div><//>` : null}
		${row.note && inManager && r ? html`<div class="muted">${row.note}</div>` : null}` : null}
	<//>`;
}

// ---- Home (master or nothing targeted) -------------------------------------------------------------------------

function RetrieveRow({ hotkey }) {
	const open = !!store.retrieving;
	const setOpen = (on) => set({ retrieving: on });
	useEffect(() => () => { if (store.retrieving) store.retrieving = false; }, []);
	const [asking, setAsking] = useState(null);
	const [query, setQuery] = useState("");
	const [folds, toggleFold, resetFolds] = useFolds();
	const trigger = useRef(null);
	const options = useRef(null);
	const close = () => { setAsking(null); setOpen(false); setQuery(""); resetFolds(); focusAfterRender(trigger); };
	const tree = categoryTree();
	const home = store.home;
	useLayer(open && !!tree && !!home?.total, close);
	// A count refresh may empty the home or drop the row asked about: back to the card, or to the list.
	const askLost = useRef(false);
	useEffect(() => {
		if (open && (!tree || !home?.total)) { setAsking(null); setQuery(""); resetFolds(); set({ retrieving: false }); requestAnimationFrame(focusFirst); return; }
		if (asking && askLost.current) {
			const key = asking;
			setAsking(null);
			requestAnimationFrame(() => (Array.from(options.current?.querySelectorAll("[data-row]") ?? []).find((b) => b.dataset.row === key)
				?? options.current?.closest(".picker")?.querySelector(".search") ?? options.current?.querySelector(".opt"))?.focus());
		}
	});
	if (!tree || !home?.total) return null;
	// Every category with items, at every depth (counts are per "<id>.*"); a search narrows a long tree.
	const searchable = tree.nodes.filter((n) => n.count > 0).length > 12;
	const rows = [];
	// A row reads "All books": typed so, it finds the group ("All items": the whole stock).
	const typed = query.trim().toLowerCase();
	const allOf = typed === "all" ? "" : /^all\s+(.+)$/.exec(typed)?.[1] ?? null;
	const term = allOf ?? typed;
	const searching = !!typed;
	let under = null;  // a group shown as its one category: its own rows are left out
	for (const r of categoryRows(tree, term, true, folds)) {
		if (under && r.id.startsWith(under + ".")) continue;
		under = null;
		if (r.group) {
			const g = tree.nodes.find((n) => n.id === r.id);
			const stocked = (g?.children ?? []).map((i) => tree.nodes[i]).filter((k) => k.count > 0);
			const one = stocked.length === 1 && stocked[0].count === r.count && !(stocked[0].children ?? []).some((i) => tree.nodes[i].count > 0) ? stocked[0] : null;
			if (one) { rows.push({ id: one.id, name: one.name, count: one.count, depth: r.depth, pattern: one.id + ".*", key: one.id, of: r.name }); under = r.id; continue; }
		}
		// A search lists a matching group as the one row that takes it; a group above a match is a plain label.
		if (searching && r.group && r.match !== false) { rows.push({ pattern: r.id + ".*", key: r.id + ":all", name: `All ${r.name.toLowerCase()}`, count: r.count, depth: r.depth }); continue; }
		rows.push({ ...r, pattern: r.id + ".*", key: r.id });
		// The whole group, unless one stocked category is all of it (Ammo: only Arrows).
		const node = r.group && r.open ? tree.nodes.find((n) => n.id === r.id) : null;
		const stocked = node ? (node.children ?? []).map((i) => tree.nodes[i]).filter((k) => k.count > 0) : [];
		if (!searching && node && !(stocked.length === 1 && stocked[0].count === r.count)) rows.push({ pattern: r.id + ".*", key: r.id + ":all", name: `All ${r.name.toLowerCase()}`, count: r.count, depth: r.depth + 1 });
	}
	if (!searching && !(rows.length === 1 && !rows[0].group && rows[0].count === home.total)) rows.push({ pattern: "*", key: "*", name: "All items", count: home.total, depth: 0 });
	if (allOf !== null) {
		const whole = rows.filter((r) => r.match !== false && ((r.key.endsWith(":all") && r.name.toLowerCase().startsWith("all " + allOf)) || (r.of && r.of.toLowerCase().startsWith(allOf))));
		if ("items".startsWith(allOf)) whole.push({ pattern: "*", key: "*", name: "All items", count: home.total, depth: 0, match: true });
		if (whole.length) rows.splice(0, rows.length, ...whole.map((r) => ({ ...r, depth: 0 })));
	}
	// "books" is All books: the categories under it that happen to match too aren't its breakdown. A group shown as its
	// one category (Ammo: Arrows) keeps that row.
	const exact = searching ? tree.nodes.find((n) => (n.children ?? []).length && n.name.toLowerCase() === term) : null;
	if (exact && rows.some((r) => r.key === exact.id + ":all")) for (let i = rows.length - 1; i >= 0; i--) if (rows[i].pattern !== exact.id + ".*" && rows[i].pattern.startsWith(exact.id + ".")) rows.splice(i, 1);
	if (searching) {
		const takes = rows.filter((r) => r.key.endsWith(":all")).map((r) => r.pattern.slice(0, -2));
		for (const r of rows) r.depth = Math.max(0, (r.depth ?? 0) - takes.filter((g) => r.pattern !== g + ".*" && r.pattern.startsWith(g + ".")).length);
	}
	const hits = searching ? rows.filter((r) => r.match !== false) : [];
	if (hits.length === 1) rows.splice(0, rows.length, { ...hits[0], depth: 0, flat: true });
	// A search result under a listed group of its colour leaves the dot to the group.
	const listedIds = new Set(rows.filter((r) => r.match !== false).map((r) => r.pattern.replace(/\.\*$/, "")));
	const parentShown = (pattern) => {
		const id = pattern.replace(/\.\*$/, "");
		for (let at = id.lastIndexOf("."); at > 0; at = id.lastIndexOf(".", at - 1)) if (listedIds.has(id.slice(0, at)) && markOf(id.slice(0, at) + ".*") === markOf(pattern)) return true;
		return false;
	};
	// Opening a group folds the others that aren't above it.
	const openOne = foldOne(folds, toggleFold);
	const askRow = asking ? rows.find((r) => r.key === asking && r.count > 50) : null;
	askLost.current = !!asking && !askRow;
	const toggle = () => {
		if (open) { close(); return; }
		setOpen(true);
		send({ t: "refresh", what: "counts" });  // the counts are as of the last change; take them again
	};
	if (askRow) {
		const cancel = () => {
			setAsking(null);
			requestAnimationFrame(() => Array.from(options.current?.querySelectorAll("[data-row]") ?? [])
				.find((button) => button.dataset.row === askRow.key)?.focus());
		};
		return html`<div class="retrieve"><div class="ask-row retrieve-ask"><${ConfirmActions} label=${`Retrieve ${askRow.count} · ${askRow.name}`} danger=${false}
			onYes=${() => act("op", { op: "Retrieve", pattern: askRow.pattern }, true)} onCancel=${cancel} /></div></div>`;
	}
	return html`<div class="retrieve">
		${html`<button ref=${trigger} class="btn disclosure" data-key=${open ? undefined : actionKey(hotkey)} aria-expanded=${open} onClick=${toggle}>
			${hotkey && !open ? html`<kbd class="key" aria-hidden="true">${actionKey(hotkey)}</kbd>` : null}<span class="grow">Retrieve</span>${open ? null : html`<span class="muted num">${grouped(home.total)} ${home.total === 1 ? "item" : "items"}</span>`}<span class="chevron" aria-hidden="true"></span></button>`}
		${open ? html`<div class="picker">${searchable ? html`<${Search} value=${query} onInput=${setQuery} placeholder="Category" />` : null}
			<div class="options" ref=${options}>${rows.map((row) => {
			const { pattern, name, count } = row;
			if (row.match === false) return html`<div key=${row.key} class="retrieve-option"><${TreeRow} row=${row} searching=${true} inline=${true}><div class="opt path">${name}</div><//></div>`;
			if (row.group) return html`<div key=${row.key} class="retrieve-option"><${TreeRow} row=${row} inline=${true}>
				<button class="opt fold-opt" data-fold="" aria-expanded=${row.open} onClick=${() => openOne(row.id)}><span class="twist" aria-hidden="true"><span class="chevron"></span></span>
				<${Mark} p=${pattern} />
				<span class="name">${name}</span>${row.open ? null : html`<span class="count num muted">${count}</span>`}</button><//></div>`;
			const retrieve = () => act("op", { op: "Retrieve", pattern }, true);
			return html`<div key=${row.key} class="retrieve-option">
				<${TreeRow} row=${row} toggle=${toggleFold} searching=${searching} inline=${row.flat || searching}><button data-row=${row.key} class="opt" onClick=${() => count > 50 ? setAsking(row.key) : retrieve()}>
					<${Mark} p=${pattern} quiet=${(pattern === "*" && !iconOf("*")) || (!searching && row.depth > 0 && markOf(pattern) === markOf(pattern.split(".")[0])) || (searching && parentShown(pattern))} />
					<span class="name">${name}</span><span class="count num">${count}</span></button><//></div>`;
		})}${!rows.length ? html`<div class="picker-empty muted">No matching categories</div>` : null}</div></div>` : null}</div>`;
}

function SellBlock({ sell, quiet, hotkey, buyBackKey }) {
	if (!sell) return null;
	// On the card only what can be done now shows; the Home tab says why nothing can.
	const canSell = sell.reachable && sell.items > 0;
	if (quiet && !canSell && !sell.buyBack) return null;
	if (quiet) return html`<div class="sell-block">
		${canSell ? html`<${Btn} kind="framed" hotkey=${hotkey} onClick=${() => act("sellNow")}>Sell <span class="muted num">${sell.items} ${sell.items === 1 ? "item" : "items"} · ${sell.gold} g</span><//>` : null}
		${sell.buyBack ? html`<${Btn} hotkey=${buyBackKey} onClick=${() => act("buyBack")}>Buy back <span class="muted num">${sell.buyBack.items} ${sell.buyBack.items === 1 ? "item" : "items"} · ${sell.buyBack.gold} g</span><//>` : null}</div>`;
	return html`<div class="sell-block">
		${canSell ? html`<${Btn} kind="framed" onClick=${() => act("sellNow")}>Sell <span class="muted num">${sell.items} ${sell.items === 1 ? "item" : "items"} · ${sell.gold} g</span><//>
			${sell.what ? html`<span class="note muted">${sell.what}</span>` : null}
			${sell.stays && !quiet ? html`<div class="note muted">${sell.stays}</div>` : null}`
		: quiet ? null : html`<div class="muted">${!sell.reachable ? "No sell chest here" : "Nothing to sell"}${sell.stays && sell.reachable ? ` · ${sell.stays}` : ""}</div>`}
		${sell.buyBack ? html`<div class="line sale-row"><span class="grow"><span class="muted num">${sell.buyBack.items} sold · ${sell.buyBack.gold} g</span>
			${sell.buyBack.what ? html`<span class="sub-line muted">${sell.buyBack.what}</span>` : null}</span>
			<${Btn} onClick=${() => act("buyBack")}>Buy back<//></div>` : null}</div>`;
}

function restocks(home) {
	const any = (k) => (k?.quotas ?? k?.rules ?? []).some((q) => q.restock && (q.quota ?? 0) > 0);
	if (home?.keep || home?.globalKeep) return any(home?.keep) || ((!home?.keep || home.keep.inherit !== false) && any(home?.globalKeep));
	return store.ctx?.kind === "home" && !!store.ctx.restock;
}

// The verbs read in their keys' order, left to right and down (1 Deposit, 2 Sort all, 3 Restock, 4 Open master, 5 Sell
// by default; a rebind reorders them): the big verbs first, then the rows. `open`: the master's Open row (the card).
function HomeVerbs({ keys = {}, open = null }) {
	const home = store.home;
	const byKey = (a, b) => (a.key ?? 99) - (b.key ?? 99);
	const big = [{ key: keys.deposit, el: html`<${Btn} key="deposit" kind="big primary" hotkey=${keys.deposit} onClick=${() => act("op", { op: "Deposit" }, true)}>Deposit<//>` },
		{ key: keys.sort, el: html`<${Btn} key="sort" kind="big framed" hotkey=${keys.sort} onClick=${() => act("op", { op: "SortAll" }, true)}>Sort all<//>` },
		restocks(home) ? { key: keys.restock, el: html`<${Btn} key="restock" kind="big framed" hotkey=${keys.restock} onClick=${() => act("op", { op: "Restock" }, true)}>Restock<//>` } : null]
		.filter(Boolean).sort(byKey);
	const rows = [open ? { key: keys.open, el: html`<div key="open" class="sell-block">${open}</div>` } : null,
		{ key: keys.sell, el: html`<${SellBlock} key="sell" sell=${home.sell} quiet=${true} hotkey=${keys.sell} buyBackKey=${keys.buyBack} />` }]
		.filter(Boolean).sort(byKey);
	return html`<div class="verbs home-verbs">${big.map((v) => v.el)}</div>
		${rows.map((v) => v.el)}
		<${RetrieveRow} />`;
}

// The home card's number keys are the quick keys (DESIGN §11.1), so K+3 does what the card's 3 does. Quick keys off: the
// default numbers. A verb bound off the number row shows none; Retrieve and Buy back never have one (a stray digit
// never fills your pockets).
const QUICK_DEFAULTS = { quickDeposit: 2, quickSortAll: 3, quickRestock: 4, quickOpenMaster: 5, quickSell: 6 };
function homeKeys(home, master) {
	const input = store.global?.settings?.input;
	const quick = input ? { ...input, modifier: modifierKey(input) } : store.init?.quick;
	const digit = (name) => {
		const code = quick && quick.modifier >= 0 ? quick[name] : QUICK_DEFAULTS[name];
		const d = (typeof DX === "undefined" ? null : DX[code])?.match(/^Digit(\d)$/)?.[1];
		if (!d) return undefined;
		const n = d === "0" ? 10 : Number(d);
		return actionKey(n) === d ? n : undefined;
	};
	const keys = { deposit: digit("quickDeposit"), sort: digit("quickSortAll") };
	if (restocks(home)) keys.restock = digit("quickRestock");
	if (home.sell?.reachable && home.sell.items > 0) keys.sell = digit("quickSell");
	if (master?.available) keys.open = digit("quickOpenMaster");
	return keys;
}

function HomeCard() {
	const home = store.home;
	const ctx = store.ctx;
	if (!home) return null;
	// The master aimed at when the card opened, while it still is one (a change of master moves the card with it).
	const aimed = ctx?.ref ? home.containers.find((row) => row.ref === ctx.ref) : null;
	const master = aimed?.master ? aimed : home.containers[home.masterRow];
	const meta = home.hereArea ?? "";
	const keys = homeKeys(home, master);
	const open = master?.available ? html`<${Btn} kind="framed" hotkey=${keys.open} onClick=${() => act("browse", { ref: master.ref }, true)}>Open ${master.label}<//>` : null;
	const nav = html`<${ManageHome} tab="containers" sel=${master?.ref ?? null} />`;
	const changeBack = master && store.promoted === master.ref && masterCandidates(home, master).length
		? html`<${Btn} kind="head-action"
			onClick=${() => { store.changeFrom = "card"; set({ view: "manager", tab: "containers", sel: master.ref, changingMaster: true }); }}>Change master<//>` : null;
	return html`<${Card} title=${home.name} meta=${meta} nav=${nav} action=${changeBack}>
		${master && !master.available ? html`<div class="reason">${master.label}: ${master.reason ?? "out of reach"}</div>` : null}
		<${HomeVerbs} keys=${keys} open=${open} />
	<//>`;
}

// ---- Setup, part of a template, area ----------------------------------------------------------------------------

// The click that opened a list, so a quick second click at the same spot can't take what opened under the pointer.
let opener = null;
const markOpener = (e) => { opener = e?.detail ? { x: e.clientX, y: e.clientY, t: performance.now() } : null; };
const stray = (e) => !!opener && !!e?.detail && performance.now() - opener.t < 300 && Math.hypot(e.clientX - opener.x, e.clientY - opener.y) < 6;

function SetupCard() {
	const home = store.home;
	const ctx = store.ctx;
	const [areaName, setAreaName] = useState(home?.addArea?.name ?? "");
	const [fitAsk, setFitAsk] = useState(false);
	const [more, setMore] = useState(false);
	const [brokenAsk, setBrokenAsk] = useState(null);  // a broken file: the backup path asked about, or "reset"
	const moreButton = useRef(null);
	useLayer(more, () => { setMore(false); focusAfterRender(moreButton); });
	const [areaOpen, setAreaOpen] = useState(false);
	const areaButton = useRef(null);
	const areaField = useRef(null);
	const closeArea = () => { setAreaOpen(false); focusAfterRender(areaButton); };
	useLayer(areaOpen, closeArea);
	useLayoutEffect(() => { if (areaOpen) { areaField.current?.focus(); areaField.current?.select(); } }, [areaOpen]);
	if (!home) return null;
	if (home.broken) {
		// The file stays as it is: restore a saved setup, or reset (the broken file is kept as .bak).
		const cancel = () => { setBrokenAsk(null); refocusCard(); };
		const latest = home.backups.find((b) => !b.history) ?? home.backups[0];
		return html`<${Card} title=${home.name} meta=${home.hereArea}>
			${brokenAsk ? null : html`<div class="reason err">Setup file broken</div>`}
			${latest && brokenAsk !== "reset" ? (brokenAsk === latest.path
				? html`<div class="ask-row"><span class="muted grow num">${latest.date}</span><${ConfirmActions} label="Restore backup" danger=${false} onYes=${() => act("restoreBackup", { path: latest.path }, true)} onCancel=${cancel} /></div>`
				: brokenAsk ? null : html`<${Btn} kind="primary" onClick=${() => setBrokenAsk(latest.path)}>Restore ${latest.date}<//>`) : null}
			${brokenAsk === "reset" ? html`<div class="ask-row"><span class="muted grow">Keeps the broken file as .bak</span><${ConfirmActions} label="Reset setup" onYes=${() => act("resetHome", {}, true)} onCancel=${cancel} /></div>`
			: brokenAsk ? null : html`<${Btn} onClick=${() => setBrokenAsk("reset")}>Reset setup<//>`}
		<//>`;
	}
	const templates = (home.templates ?? []).filter((t) => !t.hidden);
	const [best, ...others] = templates;
	const backup = (home.backups ?? []).find((b) => !b.history);
	const target = ctx?.ref ? home.containers.find((r) => r.ref === ctx.ref) : null;
	const useBest = () => act("useTemplate", { source: best.source }, true);
	const addArea = () => act("addArea", { label: areaName.trim() === home.addArea.name ? "" : areaName.trim(), cell: home.addArea.cell }, true);
	let n = 0;
	const next = () => (++n <= 9 ? String(n) : undefined);
	const credit = best && best.author !== "Dova Stash" ? best.author ?? "" : "";
	const bestButton = useRef(null);
	const canMaster = ctx?.ref && !(target && !target.available);
	// The player's own last setup comes first (DESIGN §6.2, "Restore your last setup"); else the best template. The rest
	// (templates, starting from a chest) are the other ways in, one click deeper.
	const lead = backup ? null : best;
	const rest = backup ? templates : others;
	const useOne = (t) => (t === best && ctx?.mayNotFit ? setFitAsk(true) : act("useTemplate", { source: t.source }, true));
	const restore = () => act("restoreBackup", { path: backup.path }, true);
	const hasMore = !!(lead || backup) && !!(rest.length || canMaster || home.addArea);
	const folded = hasMore && !more;
	const back = hasMore && more && !fitAsk ? html`<${Btn} kind="head-action" onClick=${() => { setMore(false); focusAfterRender(moreButton); }}>Back<//>` : null;
	const areaOnly = !!home.addArea && !best && !backup && !ctx?.ref;
	const areaForm = home.addArea ? html`<div class="line"><input ref=${areaField} class="field grow" aria-label="Area name" value=${areaName} placeholder=${home.addArea.name}
			onInput=${(e) => setAreaName(e.target.value)} onKeyDown=${(e) => e.key === "Enter" && !e.repeat && addArea()} />
			<${Btn} kind="framed" onClick=${addArea}>Add to ${home.addArea.home}<//>${areaOpen ? html`<${Btn} onClick=${closeArea}>Cancel<//>` : null}</div>` : null;
	if (areaOpen && home.addArea) return html`<${Card} title=${home.name}>${areaForm}<//>`;
	return html`<${Card} title=${home.name} meta=${more ? "" : home.hereArea} action=${back}>
		${fitAsk ? html`<div class="setup-template"><div class="ask-row"><span class="muted grow">May not fit this home</span><${ConfirmActions} label=${`Use ${best?.name ?? "template"} anyway`} danger=${false} onYes=${useBest} onCancel=${() => { setFitAsk(false); focusAfterRender(bestButton); }} /></div></div>`
			: more ? null : lead ? html`<div class="setup-template"><${Btn} buttonRef=${bestButton} kind="big primary wrap credited" hotkey=${next()} onClick=${() => useOne(lead)}><span class="grow">${lead.name === home.name ? "Use template" : `Use ${lead.name}`}
					${credit ? html`<span class="sub-line">${credit}</span>` : null}</span><//></div>`
			: backup ? html`<div class="setup-template"><${Btn} kind="big primary wrap credited" hotkey=${next()} onClick=${restore}><span class="grow">Restore last setup
					<span class="sub-line num">${backup.date}</span></span><//></div>` : null}
		${hasMore && !fitAsk && !more ? html`<${Btn} buttonRef=${moreButton} hotkey=${next()} expanded=${false} onClick=${(e) => { markOpener(e); setMore(true); requestAnimationFrame(() => document.querySelector(".card .card-body .btn")?.focus()); }}>Other ways<span class="chevron" aria-hidden="true"></span><//>` : null}
		${folded || fitAsk ? null : html`<div class="setup-ways">${rest.map((t) => {
			const by = t.author && t.author !== "Dova Stash" ? t.author : "";
			return html`<${Btn} key=${t.source} buttonRef=${t === best ? bestButton : undefined} kind="wrap credited" hotkey=${next()} onClick=${(e) => stray(e) || useOne(t)}><span class="grow">Use ${t.name}
				${by ? html`<span class="sub-line muted">${by}</span>` : null}</span><//>`;
		})}
		${ctx?.ref ? (target && !target.available ? html`<div class="reason">${target.label}: ${target.reason ?? "out of reach"}</div>`
			: html`<${Btn} kind="wrap" hotkey=${next()} onClick=${(e) => stray(e) || act("makeMaster", { ref: ctx.ref }, true)}>Make ${ctx.name} the master<//>`) : null}
		${home.addArea && !areaOnly ? html`<${Btn} buttonRef=${areaButton} hotkey=${next()} onClick=${(e) => stray(e) || setAreaOpen(true)}>Add to ${home.addArea.home}<//>` : null}</div>`}
		${home.addArea && !fitAsk && !folded && areaOnly ? areaForm : null}
	<//>`;
}

function PartOfCard() {
	const ctx = store.ctx;
	return html`<${Card} title=${ctx.name}>
		<${Btn} kind="big primary wrap" hotkey="1" onClick=${() => act("usePartOf", {}, true)}>Use ${ctx.template}<//>
	<//>`;
}

function AreaCard() {
	const ctx = store.ctx;
	const [name, setName] = useState(ctx.name ?? "");
	const add = () => act("addArea", { label: name.trim() === ctx.name ? "" : name.trim() }, true);
	const titleNode = html`<input class="title-edit" aria-label="Area name" value=${name} onInput=${(e) => setName(e.target.value)}
		onKeyDown=${(e) => e.key === "Enter" && !e.repeat && add()} />`;
	return html`<${Card} titleNode=${titleNode}>
		<${Btn} kind="big primary wrap" hotkey="1" onClick=${add}>Add to ${ctx.home}<//>
	<//>`;
}

// ---- Displays ---------------------------------------------------------------------------------------------------

// A display's name as the manager lists it: two of one name get their area, else a number ("Weapon Rack 2").
function displayName(row, rows, areaShown = false) {
	// The slots of a display case share its name: the cases are numbered, not their slots.
	const key = (r) => r.caseRef ?? r.ref;
	const same = [...new Map(rows.filter((r) => r.name === row.name).map((r) => [key(r), r])).values()];
	if (same.length < 2) return row.name;
	if (row.area && same.filter((r) => r.area === row.area).length === 1) return areaShown ? row.name : `${row.name} · ${row.area}`;
	return `${row.name} ${same.findIndex((r) => key(r) === key(row)) + 1}`;
}

// The Displays tab's entries: each display, but a vanilla display case (a glass lid over rack slots) once, with its
// slots inside it (`slots`, the plugin's rows). A slot keeps its own setup entry and card; the case sums them up.
function displayEntries(rows) {
	const out = [];
	const cases = new Map();
	for (const row of rows) {
		if (!row.caseRef) { out.push(row); continue; }
		if (!cases.has(row.caseRef)) {
			const entry = { ref: row.caseRef, isCase: true, kind: "case", kindName: row.kindName, name: row.caseName, slots: [] };
			cases.set(row.caseRef, entry);
			out.push(entry);
		}
		cases.get(row.caseRef).slots.push(row);
	}
	for (const e of cases.values()) {
		const s = e.slots;
		const all = (f) => s.every((r) => r[f]);
		const any = (f) => s.some((r) => r[f]);
		const names = s.flatMap((r) => r.holdsNames ?? []);
		Object.assign(e, {
			name: s.length === 1 ? s[0].name : e.name,  // one slot: its label, if it has one
			area: s[0].area, here: all("here"), loaded: all("loaded"), available: all("available"),
			listed: any("listed"), used: any("used"), ignored: all("ignored"), full: all("full"), empty: all("empty"), marked: any("marked"),
			holdsNames: names, holdsCategories: s.flatMap((r) => (r.holdsNames ?? []).map((_, i) => r.holdsCategories?.[i] ?? "")),
			holdsIcons: s.flatMap((r) => (r.holdsNames ?? []).map((_, i) => r.holdsIcons?.[i] ?? -1)),
			holds: names.join(", ") || (all("full") ? "full" : ""), categoriesText: s.map((r) => r.categoriesText).filter(Boolean).join(", "),
		});
	}
	return out;
}

// The display as the Displays model has it (fresh after every action), else as the hotkey found it.
function displayOf(ctx) {
	const row = store.displays?.cell === cellId() ? store.displays.rows.find((r) => r.ref === ctx.ref) : null;
	const choices = (row?.fit && store.displays?.choices?.[row.fit]) ?? ctx.choices ?? [];
	return {
		ref: ctx.ref, name: row && (ctx.label ?? row.name) === row.name ? displayName(row, store.displays.rows, true) : ctx.label ?? row?.name ?? ctx.name, kindName: row?.kindName ?? "", area: row?.area ?? "", kind: row?.kind ?? ctx.displayKind,
		used: row ? row.used : (ctx.used ?? ctx.picker), full: row ? row.full : ctx.full, holds: row?.holds ?? "", holdsNames: row?.holdsNames, holdsCategories: row?.holdsCategories, holdsIcons: row?.holdsIcons,
		available: row?.available ?? true, madeFor: row?.madeFor ?? [], here: row?.here ?? true, loaded: row?.loaded ?? true,
		ignored: !!row?.ignored, takes: row?.takes ?? "", empty: row ? !!row.empty : false, marked: !!row?.marked, inCase: row ? !!row.caseRef : !!ctx.inCase,
		categories: row ? row.categories : ctx.categories ?? [], choices,
		set: row?.set, setName: row?.setName ?? ctx.set, only: row?.only, hasSet: row ? !!row.set : ctx.hasSet,
		outfit: row ? (row.only && !row.set ? 1 : 0) : ctx.outfit, wearing: row ? !row.empty : ctx.wearing,
	};
}

// The display kinds' icons: Dova Stash's own (the game has no icon for a weapon rack or a mannequin), in the press kit's
// line style (presskit/src/icons: square caps, mitred joins, outlines with solid cut-outs), drawn small on a 32 grid.
// Lines are currentColor and cut-outs the tile's colour, so the theme (the player's skin, PRISMA-UI §3.3) colours them.
const KIND_ICONS = {
	// A rack's back board, a sword on its pegs and an axe below (displays.svg, redrawn).
	rack: html`<rect x="9" y="5" width="14" height="22" /><path class="k" d="M3 12 L5 11 H21 V13 H5 Z" /><path class="k" d="M21 9.5 H22.5 V14.5 H21 Z" />
		<path d="M23 12 H26 M27 11 V13" /><path class="k" d="M5 21 H28 V22.5 H5 Z" /><path class="k" d="M7.5 21 V19.5 L4 17 V26 L7.5 24 V22.5 Z" />`,
	// A mannequin in a cuirass on its stand (mannequin.svg).
	mannequin: html`<circle cx="16" cy="6.5" r="2.25" /><path d="M10.5 10.5 H21.5 L24.5 12.5 V16.5 L22.5 17.5 L21.5 15 V22 H10.5 V15 L9.5 17.5 L7.5 16.5 V12.5 Z" />
		<path d="M13.5 10.5 L16 13 L18.5 10.5 M16 13 V22 M10.5 18 H21.5 M16 22 V26 M12 27 H20" />`,
	// A wall mount: a chamfered plaque on its nail, a dagger mounted across it.
	item: html`<path d="M16 3 V6.5 M10 6.5 H22 L25 9.5 V24 L22 27 H10 L7 24 V9.5 Z" /><path d="M11 22 L18.5 14.5 M17 13 L21 17 M19.5 15.5 L22 13" />`,
	// A display case: a glass lid over a plinth on legs, a glint on the glass.
	case: html`<path d="M6 9 H26 V19 H6 Z M5 19 H27 V22 H5 Z M8 22 V27 M24 22 V27" /><path d="M10 16 L13 13 M12.5 17 L16 13.5" />`,
	// Uniques (made for one item each): a cut gem.
	uniques: html`<path d="M10.5 7 H21.5 L26.5 13 L16 26.5 L5.5 13 Z M5.5 13 H26.5 M13 7 L12 13 L16 26.5 L20 13 L19 7" />`,
	// A bookshelf: two shelves of books, one leaning.
	bookshelf: html`<path d="M6 4 H26 V28 H6 Z M6 16 H26" /><path d="M9 16 V8 H11.5 V16 M11.5 9.5 H14 V16 M16 16 L18.5 9 L21 10 L18.5 16 M9 28 V20 H11.5 V28 M13.5 28 V19 H16 V28 M19 28 V21.5 H23 V28" />`,
};

function KindIcon({ kind }) {
	const art = KIND_ICONS[kind];
	return art ? html`<span class="kind-tile" aria-hidden="true"><svg class="kind-icon" viewBox="0 0 32 32">${art}</svg></span>` : null;
}

// Why Fill now can't run (null when it can): the home's fill mode leaves this kind out, it is in another area, or unbuilt.
function fillWhy(d) {
	return fillBlocked(d) ?? dressWhy(d);
}

// Which kinds of display a home fills: one bit per kind (core::DisplayFillOf, 1 << DisplayKind).
// `tip`: what filling that kind does (the Sorting default and a home's own switch alike).
const FILL_KINDS = [
	{ kind: "rack", bit: 1, label: "Weapon racks", short: "Racks",
		tip: "Deposit and Sort all put your best weapons and shields on the racks you use, one of each. Off: racks stay as you dress them." },
	{ kind: "mannequin", bit: 2, label: "Mannequins", short: "Mannequins",
		tip: "Deposit and Sort all dress the mannequins you use in a matching armor set. Off: they stay as you dress them." },
	{ kind: "item", bit: 4, label: "Item plaques", short: "Plaques",
		tip: "Deposit and Sort all put on each plaque the one item it is made for, such as a dragon priest mask. Off: plaques stay as you dress them." },
	{ kind: "case", bit: 8, label: "Display cases", short: "Cases",
		tip: "Deposit and Sort all put in each display case what it takes: the item it is made for, or a weapon under a glass lid. Off: cases stay as you dress them." },
	{ kind: "bookshelf", bit: 16, label: "Bookshelves", short: "Bookshelves",
		tip: "Deposit and Sort all put your books on the bookshelves you use, one of each. Off: shelves stay as you fill them." },
];
const FILL_ALL = 31;
const fillTakes = (mask, kind) => !!(mask & (FILL_KINDS.find((k) => k.kind === kind)?.bit ?? 0));
// The set in a few words: "All", "None", "Racks · Bookshelves", "3 kinds"; `kinds` limits it to the kinds a home has.
function fillText(mask, kinds) {
	const shown = FILL_KINDS.filter((k) => !kinds || kinds.includes(k.kind));
	const on = shown.filter((k) => mask & k.bit);
	if (!on.length) return "None";
	if (on.length === shown.length) return "All";
	return on.length <= 2 ? on.map((k) => k.short).join(" · ") : `${on.length} kinds`;
}

// Why the home's fill choice leaves this display out, or null.
function fillBlocked(d) {
	const ds = store.displays;
	const mode = ds ? (ds.homeFill ?? ds.globalFill) : FILL_ALL;
	if (!mode) return "Home auto-fill off";
	// A rack slot inside a display case goes by the Display cases switch.
	const kind = d.inCase ? "case" : d.kind;
	if (kind && !fillTakes(mode, kind)) return `Home auto-fill off for ${(FILL_KINDS.find((k) => k.kind === kind)?.label ?? "this kind").toLowerCase()}`;
	return null;
}

// A view opened from a card row: focus goes to its Back.
function headBack() {
	requestAnimationFrame(() => document.querySelector(".card .card-head .head-action")?.focus());
}

function areaMeta(d) {
	return d.area && !d.name.includes(d.area) ? d.area : "";
}

function dressWhy(d) {
	if (!d.loaded || !d.here) return "Only from its own area";
	if (!d.available) return "Not built yet";
	return null;
}

// What a display without categories takes (DESIGN: an entry with none takes what fits it).
const ANY_KIND = { rack: "Any weapon", mannequin: "Any armor", bookshelf: "Any book" };

function DisplayCard({ ctx, inManager }) {
	const d = displayOf(ctx);
	const [picker, setPicker] = useState(false);
	const [holdsOpen, setHoldsOpen] = useState(false);
	const ref = d.ref;
	const why = d.used && !d.full ? fillWhy(d) : null;
	const canTake = d.available && d.full && d.kind === "item";
	// From the hotkey a plaque's one item rides on its verb ("Take down Golden Claw") instead of a Holds line.
	const takeName = !inManager && canTake && d.holds && heldCount(d) === 1 ? heldNames(d)[0] : "";
	const canFill = d.used && !d.full && !why;
	const holdsButton = useRef(null);
	const held = heldCount(d);
	const holdsShown = !!d.holds && !d.empty && !takeName && (inManager || d.used || canTake) && d.kind === "bookshelf" && held >= 3 && !picker;
	useLayer(holdsOpen && holdsShown, () => { setHoldsOpen(false); focusAfterRender(holdsButton); });
	useEffect(() => { if (holdsOpen && !holdsShown) setHoldsOpen(false); });
	const placeName = !inManager && canFill && d.kind === "item" && d.madeFor.length === 1 ? d.madeFor[0] : "";
	const foot = html`
		${canFill ? html`<${Btn} kind="primary wrap" hotkey=${inManager ? undefined : "1"} tip=${TIPS.fillNow} onClick=${() => act("fillDisplay", { ref })}>${placeName ? html`Place ${placeName}` : "Fill now"}<//>` : null}
		${canTake ? html`<${Btn} kind="primary wrap" hotkey=${inManager ? undefined : "1"}
			onClick=${() => act("takeDown", { ref }, !inManager)}>${takeName ? `Take down ${takeName}` : "Take down"}<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="displays" sel=${ref} />`;
	// "Weapon Rack" says Rack already: the kind shows only when the name doesn't.
	const kind = d.kindName && !d.name.toLowerCase().includes(d.kindName.toLowerCase()) ? d.kindName : "";
	if (!inManager && dressWhy(d)) return html`<${Card} title=${d.name} meta=${[kind, areaMeta(d)].filter(Boolean).join(" · ")} nav=${nav}>
		<div class="reason">${dressWhy(d)}</div><//>`;
	const left = inManager ? null : fillBlocked(d);
	const note = inManager ? (d.used && !d.full ? dressWhy(d) : null) ?? (ctx.barHidden ? fillBlocked(d) : null) : why;
	return html`<${Card} title=${d.name} meta=${[kind, areaMeta(d)].filter(Boolean).join(" · ")} foot=${foot} nav=${nav}>
		${!d.available ? html`<div class="reason">${dressWhy(d) ?? "Not built yet"}</div>` : note || left ? html`<div class="muted note">${note || left}</div>` : null}
		${left ? null : html`<${DisplayUse} label=${inManager && fillBlocked(d) ? "Include when enabled" : "Auto-fill"} tip=${inManager && fillBlocked(d) ? TIPS.includeWhenEnabled : TIPS.autoFill}
			on=${d.used} onChange=${(on) => { if (!on) setPicker(false); act("setDisplayUsed", { ref, on }); }} />`}
		${d.used && d.choices.length && !left ? html`<${Categories} patterns=${d.categories} choices=${d.choices} open=${picker} setOpen=${setPicker} none=${ANY_KIND[d.kind]}
			onToggle=${(pattern) => act("toggleDisplayCategory", { ref, pattern })} />` : null}
		${!left && !placeName && d.kind === "item" && (d.used || inManager) && d.madeFor.length && !d.madeFor.includes(d.holds) ? html`<${Line} label="Made for"><span class="value wrap">${d.madeFor.join(", ")}</span><//>` : null}
		${!left && d.used && d.takes && !d.choices.length && !(d.kind === "item" && d.madeFor.length) ? html`<${Line} label="Takes"><span class="value wrap">${d.takes}</span><//>` : null}
		${d.holds && !d.empty && !takeName && (inManager || d.used || canTake) ? (holdsShown ? html`<button ref=${holdsButton} class="btn disclosure setting" aria-expanded=${holdsOpen} onClick=${() => setHoldsOpen(!holdsOpen)}>
			<span class="grow">Holds</span><span class="muted num">${ctx.match || plural(held, "title", "titles")}</span><span class="chevron" aria-hidden="true"></span></button>
			${holdsOpen ? html`<${HeldList} d=${d} />` : null}`
			: html`<div class="line setting holds"><span class="grow">Holds</span><span class="value muted wrap">${d.holds}</span></div>`) : null}
		<${MarkToggle} d=${d} inManager=${inManager} />
	<//>`;
}

function SetPicker({ current, currentName, onChoose, onClose }) {
	const [query, setQuery] = useState("");
	useLayer(true, onClose);
	const [every, setEvery] = useState(false);
	useEffect(() => { if (store.sets?.all) send({ t: "refresh", what: "sets", all: false }); }, []);
	const all = every && !!store.sets?.all;
	const sets = (store.sets?.sets ?? []).filter((s) => all || s.have > 0 || s.id === current);
	const q = query.trim().toLowerCase();
	// The search looks in the set's name, its plugin and its pieces (core::ArmorSetMatches).
	const hit = (s) => !q || s.name.toLowerCase().includes(q) || (s.plugin ?? "").toLowerCase().includes(q) || (s.pieces ?? []).some((p) => p.toLowerCase().includes(q));
	const share = (s) => s.have / (s.total || 1);
	const shown = sets.filter(hit).sort((a, b) => (b.id === current) - (a.id === current) || share(b) - share(a) || a.name.localeCompare(b.name)).slice(0, 200);
	// The chosen set stays listed even when none of it is owned (owned sets only leave it out).
	const missingSet = current && !sets.some((s) => s.id === current) ? { id: current, name: currentName ?? "Chosen set" } : null;
	const missing = missingSet && hit(missingSet) ? missingSet : null;
	const named = new Map();
	for (const s of shown) named.set(s.name.toLowerCase(), (named.get(s.name.toLowerCase()) ?? 0) + 1);
	const showPlugin = (s) => !!s.plugin && (named.get(s.name.toLowerCase()) > 1 || (!!q && q !== s.plugin.toLowerCase() && !s.name.toLowerCase().includes(q) && s.plugin.toLowerCase().includes(q)));
	// Found by a piece, not its name or plugin: the piece, muted beside the set ("Elven · Elven Shield").
	const pieceText = (s) => {
		const p = pieceOf(s);
		const shown = p && p.toLowerCase().startsWith(s.name.toLowerCase() + " ") ? p.slice(s.name.length + 1) : p;
		return shown && shown.toLowerCase() !== q ? shown : "";
	};
	const pieceOf = (s) => (q && !s.name.toLowerCase().includes(q) && !(s.plugin ?? "").toLowerCase().includes(q) ? (s.pieces ?? []).find((p) => p.toLowerCase().includes(q)) : "");
	return html`<div class="picker">
		<${Search} value=${query} onInput=${setQuery} placeholder="Set, plugin or piece" />
		<div class="options">
			${missing ? html`<button class="opt current" onClick=${() => onChoose(missing.id)}><span class="name">${missing.name}</span><span class="count">0 owned</span></button>` : null}
			${shown.map((s) => html`<button key=${s.id} data-set=${s.id} class=${"opt" + (current === s.id ? " current" : "")} aria-current=${current === s.id ? "true" : undefined} title=${(s.pieces ?? []).join(", ")} onClick=${() => onChoose(s.id)}>
				<span class="name">${s.name}${pieceText(s) ? html`<span class="muted"> · ${pieceText(s)}</span>` : null}</span>${showPlugin(s) ? html`<span class="count plugin">${s.plugin}</span>` : null}
				<span class="count num">${s.have}/${s.total}</span></button>`)}
			${q && !shown.length && !missing ? html`<div class="picker-empty muted">${all ? "No matching sets" : "No matching owned sets"}</div>` : null}
			${!q && !shown.length && !missing && !all ? html`<div class="picker-empty muted">No owned sets</div>` : null}
		</div></div>
		<${Toggle} label="Include unowned sets" on=${all} tip=${TIPS.unownedSets} onChange=${(on) => { setEvery(on); send({ t: "refresh", what: "sets", all: on }); }} />`;
}

function MannequinCard({ ctx, inManager }) {
	const d = displayOf(ctx);
	const [picker, setPicker] = useState(!!ctx.picker);
	const [cats, setCatsNow] = useState(false);
	const [pendingAuto, setPendingAuto] = useState(false);  // By category chosen, not applied until a category is
	const setCats = (on) => { setCatsNow(on); if (!on) setPendingAuto(false); };
	const setButton = useRef(null);
	const setSeg = useRef(null);
	const opener = useRef(null);
	const ref = d.ref;
	const mode = d.hasSet ? "set" : d.outfit ? "outfit" : "auto";
	// What the control shows: the mode whose picker is open (the set picker, or the categories By category waits for), else
	// the mode in force. So the open picker's mode is the one lit, and every other one closes it.
	const shownMode = picker ? "set" : pendingAuto ? "auto" : mode;
	const setMode = (m) => {
		// Back to the mode in force: close what is open, change nothing (Outfit again would re-save the outfit).
		if (m === mode) { setPicker(false); setCats(false); return; }
		if (m === "set") { setCats(false); opener.current = setSeg; setPicker(true); return; }
		setPicker(false);
		setCats(false);
		if (m === "outfit") { if (routingLoss || setLoss) setOutfitAsk(true); else act("rememberOutfit", { ref }); }
		else if (d.choices.length && !d.categories.length) { setCatsNow(true); setPendingAuto(true); }
		else applyAuto();
	};
	const applyAuto = () => { setPendingAuto(false); if (mode === "set") act("chooseSet", { ref, set: null }); else if (mode !== "auto") act("clearMode", { ref }); };
	const closeSet = () => { setPicker(false); focusAfterRender(opener.current ?? setSeg); };
	const [setAsk, setSetAsk] = useState(null);  // the set asked about
	const routingLoss = d.categories.length ? `Clears routing: ${routesText(d.categories, (p) => choiceLabel(d.choices.find((x) => x.pattern === p) ?? { pattern: p, label: patternName(p) }))}` : "";
	const outfitLoss = d.only && !d.hasSet && d.madeFor.length ? "Clears saved outfit" : "";
	const setLoss = d.hasSet ? `Clears set: ${d.setName || "chosen set"}` : "";
	const setLoses = routingLoss || outfitLoss;
	// Outfit clears the categories (RememberMannequinOutfit); the first category clears a saved outfit (ToggleDisplayCategory).
	const [outfitAsk, setOutfitAsk] = useState(false);
	const [stashAsk, setStashAsk] = useState(false);  // Return to stash asks first (the user's ask): it undresses the mannequin
	useSolo(inManager && (outfitAsk || stashAsk));  // the question has the card to itself; pickers and lists open in place
	const outfitSeg = useRef(null);
	const [catAsk, setCatAsk] = useState(null);
	const useSet = (id) => { setSetAsk(null); setPicker(false); focusAfterRender(setSeg); act("chooseSet", { ref, set: id }); };
	const chooseSet = (id) => { if (id === d.set) { closeSet(); return; } if (setLoses) setSetAsk(id); else useSet(id); };
	const cancelSet = () => { const id = setAsk; setSetAsk(null); requestAnimationFrame(() => document.querySelector(`.picker .opt[data-set="${CSS.escape(id)}"]`)?.focus()); };
	const why = dressWhy(d);
	const key = keyCounter(inManager);
	const worn = heldNames(d);
	const wearsAt = d.used || inManager;
	const wearsShown = wearsAt && !!d.holds && d.wearing && worn.length > 0;
	const sameOutfit = d.only && !d.hasSet && d.madeFor.length === worn.length && d.madeFor.every((p) => worn.includes(p));
	const [savedOpen, setSavedOpen] = usePref(`card.saved.${d.ref}`, false);
	const savedButton = useRef(null);
	const savedShown = d.used && mode === "outfit" && !sameOutfit && d.only && !d.hasSet && d.madeFor.length >= 3;
	useLayer(savedOpen && savedShown, () => { setSavedOpen(false); focusAfterRender(savedButton); });
	useEffect(() => { if (savedOpen && !savedShown) setSavedOpen(false); });
	const canRemember = d.used && d.available && d.wearing && !why && shownMode === "outfit" && !sameOutfit;
	const remember = html`<${Btn} tip=${TIPS.rememberOutfit} onClick=${() => act("rememberOutfit", { ref })}>Remember outfit<//>`;
	const saved = d.only && !d.hasSet ? d.madeFor : [];
	const foot = html`
		${d.used && !why ? html`<${Btn} kind="primary" hotkey=${key()} tip=${TIPS.redress} onClick=${() => act("redress", { ref })}>Redress<//>` : null}
		${!why ? html`<${Btn} kind=${d.used ? "" : "primary"} hotkey=${key()} tip=${TIPS.dressByHand} onClick=${() => act("dressByHand", { ref }, true)}>Dress by hand<//>` : null}
		${d.available && d.used && d.wearing && !why ? html`<${Btn} hotkey=${key()} tip=${TIPS.stashArmor} onClick=${() => setStashAsk(true)}>Return to stash<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="displays" sel=${ref} />`;
	if (!inManager && why) return html`<${Card} title=${d.name} meta=${areaMeta(d)} nav=${nav} wide=${true}><div class="reason">${why}</div><//>`;
	// The set picker opens under the dressing mode, as the category picker does under its chips.
	const setBlock = picker ? html`${setAsk ? html`<div class="ask-row"><span class="muted grow">${setLoses}</span><${ConfirmActions} label=${`Use ${(store.sets?.sets ?? []).find((s) => s.id === setAsk)?.name ?? "this set"}`}
			onYes=${() => useSet(setAsk)} onCancel=${cancelSet} /></div>` : null}
		<div class="set-picker-body" hidden=${!!setAsk}><${SetPicker} current=${d.set} currentName=${d.setName} onChoose=${chooseSet} onClose=${closeSet} /></div>` : null;
	// From Set or Outfit, By category applies with the first category picked (All Armor is any armor); Esc changes nothing.
	if (stashAsk) {
		const pieces = heldCount(d);
		return html`<${Card} title=${d.name} wide=${true}><div class="ask-row"><span class="muted grow">${pieces === 1 ? "Takes off its armor piece" : `Takes off its ${pieces} armor pieces`} and puts ${pieces === 1 ? "it" : "them"} in your containers</span>
			<${ConfirmActions} label="Return to stash" danger=${false} onYes=${() => { setStashAsk(false); act("stashArmor", { ref }); }}
				onCancel=${() => setStashAsk(false)} /></div><//>`;
	}
	if (outfitAsk) return html`<${Card} title=${d.name} wide=${true}><div class="ask-row"><span class="muted grow">${routingLoss || setLoss}</span>
		<${ConfirmActions} label="Use outfit" onYes=${() => { setOutfitAsk(false); focusAfterRender(outfitSeg); act("rememberOutfit", { ref }); }}
			onCancel=${() => { setOutfitAsk(false); focusAfterRender(outfitSeg); }} /></div><//>`;
	// By category picked from Set or Outfit: the category picker opens under the dressing mode, and the first category
	// applies it (asking first when it clears a set or a saved outfit).
	const pickCat = (pattern) => { setCatAsk(null); setPendingAuto(false); act("toggleDisplayCategory", { ref, pattern });
		requestAnimationFrame(() => document.querySelector(`.picker .opt[data-pattern="${pattern}"]`)?.focus()); };
	const cancelCat = () => { const p = catAsk; setCatAsk(null); requestAnimationFrame(() => document.querySelector(`.picker .opt[data-pattern="${p}"]`)?.focus()); };
	const pendingCats = cats && pendingAuto && d.choices.length ? html`
		${catAsk ? html`<div class="ask-row"><span class="muted grow">${mode === "set" ? setLoss : outfitLoss}</span><${ConfirmActions} label=${`Use ${choiceLabel(d.choices.find((x) => x.pattern === catAsk) ?? { pattern: catAsk, label: patternName(catAsk) })}`}
			onYes=${() => pickCat(catAsk)} onCancel=${cancelCat} /></div>` : null}
		<div hidden=${!!catAsk}><${Categories} patterns=${d.categories} choices=${d.choices} open=${true} setOpen=${setCats} exitLabel="Back" refocus=${'[aria-label="Dressing mode"] button'}
		onToggle=${(pattern) => { if ((mode === "outfit" && outfitLoss) || (mode === "set" && setLoss)) setCatAsk(pattern); else pickCat(pattern); }} /></div>` : null;
	const left = inManager ? null : fillBlocked(d);
	return html`<${Card} title=${d.name} meta=${areaMeta(d)} foot=${foot} nav=${nav} wide=${true}>
		${why || left || (inManager && ctx.barHidden && fillBlocked(d)) ? html`<div class="muted note">${why || left || fillBlocked(d)}</div>` : null}
		${left ? null : html`<${DisplayUse} label=${inManager && fillBlocked(d) ? "Include when enabled" : "Auto-fill"} tip=${inManager && fillBlocked(d) ? TIPS.includeWhenEnabled : TIPS.autoDress}
			on=${d.used} onChange=${(on) => { if (!on) { setPicker(false); setCats(false); } act("setDisplayUsed", { ref, on }); }} />`}
		${d.used ? html`
			<${Seg} label="Dressing mode" value=${shownMode} onChange=${setMode} options=${[{ value: "auto", label: "By category", tip: TIPS.dressByCategory },
				{ value: "set", label: "Set", buttonRef: setSeg, tip: TIPS.dressSet,
					onReselect: () => { opener.current = setSeg; setPicker(true); } },
				...(d.available && d.wearing) || mode === "outfit" ? [{ value: "outfit", label: "Outfit", buttonRef: outfitSeg, tip: TIPS.dressOutfit }] : []]} />
			${shownMode === "set" && !picker ? html`<button class="btn disclosure setting" data-tip=${TIPS.dressSet} onClick=${() => { opener.current = setSeg; setPicker(true); }}>
				<span class="grow">Armor set</span><span class="num">${d.setName || "Chosen set"}</span><span class="chevron" aria-hidden="true"></span></button>` : null}
			${setBlock}${pendingCats}
			${shownMode === "outfit" && !sameOutfit ? (saved.length >= 3 ? html`<button ref=${savedButton} class="btn disclosure" aria-expanded=${savedOpen} onClick=${() => setSavedOpen(!savedOpen)}>
				<span class="grow">Saved outfit</span>${savedOpen ? null : html`<span class="muted num">${saved.length} pieces</span>`}<span class="chevron" aria-hidden="true"></span></button>
				${savedOpen ? html`<div class="value wrap wears-list">${saved.join(", ")}</div>` : null}`
				: html`<div class="line"><span class="grow">Saved outfit</span><span class=${"value wrap" + (saved.length ? "" : " muted")}>${saved.length ? saved.join(", ") : "None"}</span></div>`) : null}
			${mode === "auto" && !picker && !pendingCats && d.choices.length ? html`<${Categories} patterns=${d.categories} choices=${d.choices} open=${cats} setOpen=${setCats} none=${ANY_KIND[d.kind]}
				onToggle=${(pattern) => act("toggleDisplayCategory", { ref, pattern })} />` : null}` : null}
		${wearsShown ? html`<div class="wears"><div class="line"><span class="label">Wears</span></div>
			<${HeldList} d=${d} />
			${canRemember ? html`<div class="save-row">${remember}</div>` : null}</div>` : null}
		<${MarkToggle} d=${d} inManager=${inManager} />
	<//>`;
}

// ---- Manager -------------------------------------------------------------------------------------------------

function Rail({ groups, sel, onSelect, filter, setFilter, placeholder, empty }) {
	const marks = groups.some((g) => g.items.some((it) => it.dots?.length || it.logo));
	return html`<div class="rail"><div class="rail-search"><${SearchBox} value=${filter} label=${placeholder} onInput=${setFilter} /></div>
		<div class="rail-list">${groups.map((g) => html`<div key=${g.name}>
			${g.name && !g.items.every((it) => it.name.toLowerCase().includes(g.name.toLowerCase())) ? html`<div class="group"><span>${g.name}</span></div>` : null}
			${g.items.map((it) => html`<button key=${it.ref} class=${"item" + (sel === it.ref ? " on" : "") + (it.match && it.sub ? " match" : "")} aria-current=${sel === it.ref}
				onClick=${() => onSelect(it.ref)}><span class="name">${it.name}${it.aimed ? html`<span class="aimed"> · looking at</span>` : null}</span>
				${it.sub ? html`<span class=${"sub" + (it.warn ? " warn" : "")}>${it.sub}</span>` : null}
				${marks ? html`<span class=${"mark" + (store.icons?.size ? " icons" : "")}>${it.logo ? html`<span class="tip" data-tip="Master"><span class="icon-slot" aria-hidden="true"><img class="logo-mark" src="img/logo-small.png" alt="" /></span></span>` : null}${(it.dots ?? []).map((p) => html`<span key=${p} class="tip" data-tip=${it.sell ? "Sell chest" : patternName(p)}><${Mark} p=${p} /></span>`)}</span>` : null}</button>`)}
		</div>`)}
		${empty && !groups.some((g) => g.items.length) ? html`<div class="rail-empty"><div class="empty">${empty}</div><${Btn} onClick=${() => setFilter("")}>Clear<//></div>` : null}</div></div>`;
}

// The detail follows a rail click or a new filter; a change to the row itself (a category removed while filtered on it)
// keeps it, so the edit in progress stays put.
function stableSelection(shown, track, groups, filter, exists) {
	const picked = track.current.sel !== store.sel;
	const filtered = track.current.filter !== filter;
	track.current = { filter, sel: store.sel };
	const rows = [...groups.values()].flat();
	const listed = (ref) => !!ref && rows.some((row) => row.ref === ref);
	const sel = !picked && !filtered && shown.current && exists(shown.current) ? shown.current
		: picked && listed(store.sel) ? store.sel
		: listed(shown.current) ? shown.current
		: !shown.current && listed(store.sel) ? store.sel
		: rows[0]?.ref ?? shown.current;
	if (sel) shown.current = sel;
	return sel;
}

function visibleSelection(groups, current) {
	const rows = [...groups.values()].flat();
	return (rows.find((row) => row.ref === store.sel) ?? rows.find((row) => row.ref === current) ?? rows[0])?.ref;
}

function ContainersTab() {
	const home = store.home;
	const changing = !!store.changingMaster;
	const closeChange = () => {
		if (store.changeFrom === "card") { store.changeFrom = null; set({ changingMaster: false, view: "card" }); requestAnimationFrame(() => document.querySelector(".card-head .head-action")?.focus()); return; }
		set({ changingMaster: false }); requestAnimationFrame(() => document.querySelector(".detail .change-master")?.focus());
	};
	useLayer(changing, closeChange);
	useEffect(() => () => { store.changingMaster = false; }, []);
	const masterRef = home.containers[home.masterRow]?.ref;
	useEffect(() => {
		if (!store.awaitMaster || masterRef !== store.awaitMaster) return;
		store.awaitMaster = null;
		set({ view: "card" });
		requestAnimationFrame(focusFirst);
	}, [masterRef]);
	const [filter, setFilter] = usePref("containers.search", "");
	const shown = useRef(null);
	const track = useRef({ filter, sel: store.sel });
	const q = filter.trim().toLowerCase();
	const groups = new Map();
	const tree = q ? categoryTree() : null;
	const aimed = home.containers[home.aimedRow]?.ref;
	for (const row of home.containers) {
		const nameList = [...row.patterns.map(patternName), ...(q && tree ? tree.nodes.filter((n) => row.patterns.some((p) => patternMatches(p, n.id))).map((n) => n.name) : [])];
		const names = nameList.join(", ");
		if (q && !(row.label.toLowerCase().includes(q) || names.toLowerCase().includes(q))) continue;
		const area = row.area || home.hereArea || "";
		if (!groups.has(area)) groups.set(area, []);
		const role = roleOf(row);
		// A search that found the container by a category, not its name: that category, and the route that covers it.
		const via = q && !row.label.toLowerCase().includes(q) ? (() => {
			const top = uncovered(row.patterns);
			const direct = top.find((p) => patternName(p).toLowerCase().includes(q));
			if (direct) return { text: patternName(direct), direct: true };
			const node = tree?.nodes.find((n) => n.name.toLowerCase().includes(q) && top.some((p) => patternMatches(p, n.id)));
			const by = node && top.find((p) => patternMatches(p, node.id));
			return node ? { text: by && patternName(by) !== node.name ? `${node.name} via ${patternName(by)}` : node.name, direct: false } : null;
		})() : null;
		// A status down the rail is a muted word; only a container that can't sort now is marked, so a home that works
		// stays quiet. A category suggestion is asked once, when the container closes, never shown here.
		const warn = !row.available;
		groups.get(area).push({ ref: row.ref, name: row.label, warn, aimed: row.ref === aimed, match: !!via && row.available, logo: role === "master" && row.available, sell: role === "sell", dots: !via && row.available && role === "sell" ? [store.icons?.has("@sell") ? "@sell" : "*"] : !via && row.available && role === "sorted" && !row.patterns.includes("*") ? row.patterns.filter((p) => !row.patterns.some((o) => covers(o, p))).slice(0, 3) : [],
			sub: !row.available ? row.reason
				: role === "master" ? "Master" : role === "off" ? (via ? `Off · ${via.text}` : "Off") : role === "sell" ? (via ? `Sell · ${via.text}` : row.patterns.includes("*") ? "Sell · Everything" : "Sell") : role === null ? "Not set up" : via ? via.text : row.patterns.includes("*") ? "Everything" : row.patterns.length || row.forms ? "" : (row.learned ? `${row.learned}\u00a0learned` : "No categories") });
	}
	const sel = stableSelection(shown, track, groups, filter, (ref) => home.containers.some((r) => r.ref === ref));
	const row = home.containers.find((r) => r.ref === sel);
	const master = home.containers[home.masterRow];
	if (changing && master) return html`<div class="manager-main"><div class="detail change-master-pane"><${Card} title=${store.confirming ? null : "Choose the new master"} meta=${store.confirming ? "" : `Now ${master.label}`}
		action=${store.confirming ? null : html`<${Btn} kind="head-action" onClick=${closeChange}>Back<//>`}><${ChangeMaster} current=${master} onDone=${() => set({ changingMaster: false })} /><//></div></div>`;
	return html`<div class="manager-main">
		${store.detailSolo ? null : html`<${Rail} groups=${[...groups].map(([name, items]) => ({ name: groups.size > 1 ? name : "", items }))} sel=${sel}
			onSelect=${(ref) => { shown.current = ref; set({ sel: ref }); }} filter=${filter} setFilter=${setFilter} placeholder="Container or category" empty=${q ? "No matching containers" : ""} />`}
		<div class=${"detail" + (store.detailSolo ? " solo" : "")}>${row ? html`<${ContainerCard} key=${row.ref} row=${row} inManager=${true}
				railArea=${groups.size > 1 && (groups.get(row.area || home.hereArea || "") ?? []).some((it) => it.ref === row.ref) ? row.area : null} />`
			: q ? null : html`<div class="empty">No containers</div>`}</div></div>`;
}

const SHOW = [{ value: "all", label: "All" }, { value: "used", label: "Used" }, { value: "unused", label: "Unused" },
	{ value: "problem", label: "Can't fill", tip: "Displays in use that can't be filled from here: not built yet, or in another area." }];

function displayStatus(row, q) {
	if (row.ignored) return "Ignored";
	if (!row.used) return row.marked ? "Unused · Marked" : "Unused";
	if (!row.available) return "Not built";
	if (!row.loaded) return "Elsewhere";
	// What it holds shows here only when it is what the filter found.
	return heldMatch(row, q) || (row.marked ? "Marked" : "");
}

// "Mark in the world": the display's icon floats over it so it can be found (UI/Overlay.h). The manager only, not VR.
function MarkToggle({ d, inManager }) {
	if (!inManager || store.init?.vr || !d.loaded || !d.available) return null;
	return html`<${Toggle} label="Mark in the world" on=${d.marked} tip="Floats an icon over this display so you can find it, even through walls. Stays until you turn it off or quit the game."
		onChange=${(on) => act("markDisplay", { ref: d.ref, on })} />`;
}

// The held pieces a search found: the one piece's name, or how many.
function heldMatch(row, q) {
	if (!q || !row?.holds) return "";
	const hits = heldNames(row).filter((p) => p.toLowerCase().includes(q));
	return hits.length === 1 ? (hits[0].toLowerCase() === q ? "" : hits[0]) : hits.length ? `${hits.length} matches` : "";
}

function UseAll({ kind }) {
	const n = kind.unlistedCount ?? kind.unlisted.length;  // a display case once, however many slots
	return html`<${Btn} kind="framed" tip=${TIPS.useAll} onClick=${() => act("useDisplays", { refs: kind.unlisted })}>${n === 1 ? `Use 1 more ${(kind.name ?? "").toLowerCase()}` : `Use ${n} more ${kind.plural}`}<//>`;
}

function DisplaysTab() {
	const displays = store.displays;
	const [filter, setFilter] = usePref("displays.search", "");
	const [show, setShow] = usePref("displays.show", "all", (v) => typeof v === "string");
	const [kindFilter, setKindFilter] = usePref("displays.kind", "all", (v) => typeof v === "string");
	const [folds, setFolds] = usePref("displays.folds", {}, (v) => typeof v === "object" && !Array.isArray(v));  // kind -> open, where the player folded or unfolded it
	const shown = useRef(null);
	const track = useRef({ filter: `${filter}|${show}|all`, sel: store.sel });
	const [options, setOptions] = useState(false);
	const optionsButton = useRef(null);
	const closeOptions = () => { setOptions(false); focusAfterRender(optionsButton); };
	useLayer(options, closeOptions);  // the options open under their button; the rail and the display stay
	// No snapshot yet: the plugin is building it (a moment), so the tab waits blank rather than say there are none.
	if (!displays) return html`<div class="manager-main"><div class="detail"></div></div>`;
	const rescan = html`<${Btn} tip=${TIPS.lookAgain} onClick=${() => send({ t: "refresh", what: "displays", rescan: true })}>Look again<//>`;
	if (!displays.rows.length) return html`<div class="manager-main"><div class="detail"><div class="empty">No displays</div>${rescan}</div></div>`;
	const q = filter.trim().toLowerCase();
	// One entry per display; a glass display case once, its rack slots inside it (displayEntries).
	const entries = displayEntries(displays.rows);
	const caseOf = new Map(entries.filter((e) => e.isCase).flatMap((e) => e.slots.map((r) => [r.ref, e.ref])));
	if (caseOf.has(store.sel)) store.sel = caseOf.get(store.sel);  // the hotkey's card names a slot: its case is listed
	const blocked = (row) => !!dressWhy({ ...row, here: row.here ?? true, loaded: row.loaded ?? true, available: row.available ?? true });
	const nameOf = (row) => displayName(row, entries);
	const textHit = (row) => !q || [nameOf(row), row.holds, row.kindName, row.area ?? "", row.categoriesText ?? "", ...(row.madeFor ?? [])].some((term) => (term ?? "").toLowerCase().includes(q));
	// The kinds this home has, in fill order; Uniques (plaques and scripted cases, made for one item each) only beside another kind.
	const kindsHere = FILL_KINDS.filter((k) => entries.some((r) => r.kind === k.kind));
	const unique = (row) => row.kind === "item" || (row.kind === "case" && !row.isCase);
	const uniquesHere = entries.some(unique) && entries.some((r) => !unique(r));
	const kindOptions = kindsHere.length > 1 ? [{ value: "all", label: "All", count: entries.filter(textHit).length },
		...(uniquesHere ? [{ value: "uniques", label: "Uniques", icon: "uniques", tip: "Item plaques and scripted display cases: displays made for one item each" }] : []),
		...kindsHere.map((k) => ({ value: k.kind, label: k.label, icon: k.kind, count: entries.filter((r) => textHit(r) && r.kind === k.kind).length }))] : [];
	const kindNow = kindOptions.some((o) => o.value === kindFilter) ? kindFilter : "all";
	const kindHit = (row) => kindNow === "all" || (kindNow === "uniques" ? unique(row) : row.kind === kindNow);
	const matched = entries.filter((row) => textHit(row) && kindHit(row));
	const counts = { all: matched.length, used: matched.filter((row) => row.used).length, unused: matched.filter((row) => !row.used).length,
		problem: matched.filter((row) => row.used && !row.full && blocked(row)).length };
	const showOptions = SHOW.filter((o) => o.value === "all" || o.value === show || (counts[o.value] > 0 && counts[o.value] < counts.all));
	const showNow = show;
	const keep = (row) => showNow === "all" || (showNow === "used" ? row.used : showNow === "unused" ? !row.used : row.used && !row.full && blocked(row));
	// One group per kind, in fill order (Weapon racks, Mannequins, Item plaques, Display cases, Bookshelves).
	const groups = new Map();
	for (const kind of [...FILL_KINDS.map((k) => k.kind), ""]) {
		// Two displays of one name tell themselves apart by area, then by number (nameOf, above).
		for (const row of matched) {
			if ((FILL_KINDS.some((k) => k.kind === row.kind) ? row.kind : "") !== kind || !keep(row)) continue;
			if (!groups.has(kind)) groups.set(kind, []);
			// What is on it (the user's ask): a rack's weapons and shield, a glass case's and a mannequin's armor as pills with
			// their icons, under the display's name ("Right Weapon Rack 1"); a bookshelf counts its books.
			const pills = (row.kind === "rack" || row.kind === "mannequin" || row.isCase) && row.holdsNames?.length
				? row.holdsNames.map((n, i) => ({ name: n, p: row.holdsCategories?.[i] ? row.holdsCategories[i] + ".*" : null, icon: row.holdsIcons?.[i] ?? -1 })) : null;
			const books = row.kind === "bookshelf" && !row.empty ? heldCount(row) : 0;
			const aimed = displays.rows[displays.aimedRow]?.ref;
			groups.get(kind).push({ ref: row.ref, name: nameOf(row), warn: row.used && !row.available, aimed: (caseOf.get(aimed) ?? aimed) === row.ref, sub: displayStatus(row, q), pills, books });
		}
	}
	const groupLabel = (kind) => FILL_KINDS.find((k) => k.kind === kind)?.label ?? "Other";
	const sel = stableSelection(shown, track, groups, `${filter}|${showNow}|${kindNow}`, (ref) => entries.some((r) => r.ref === ref));
	// Kinds fold: closed at first but for the selected display's; a search or a kind filter shows everything it found.
	const folding = groups.size > 1 && !q && kindNow === "all";
	const selKind = [...groups].find(([, items]) => items.some((it) => it.ref === sel))?.[0];
	const isOpen = (kind) => !folding || (folds[kind] ?? kind === selKind);
	const row = entries.find((r) => r.ref === sel);
	const ctxOf = (r, label) => ({ ref: r.ref, name: label, label, used: r.used, full: r.full, categories: r.categories, displayKind: r.kind, inCase: !!r.caseRef, match: heldMatch(r, q), barHidden: !!q });
	const ctx = row && !row.isCase ? ctxOf(row, nameOf(row)) : null;
	// A display case: one card per slot (its own auto-fill, categories and holds), under the case's name.
	const slotCards = row?.isCase ? row.slots.map((slot, i) => html`<${DisplayCard} key=${slot.ref} inManager=${true}
		ctx=${ctxOf(slot, row.slots.length === 1 ? nameOf(row) : `${nameOf(row)} · slot ${i + 1}`)} />`) : null;
	const asSettings = displays.homeFill == null;
	const editable = displays.enabled && !displays.broken;
	const mode = asSettings ? displays.globalFill : displays.homeFill;
	// The kinds this home has: only those get a switch (and count in the summary).
	const homeKinds = FILL_KINDS.filter((k) => displays.kinds.some((h) => h.kind === k.kind));
	const kindNames = homeKinds.map((k) => k.kind);
	const fills = displays.kinds.filter((k) => k.unlisted.length && fillTakes(mode, k.kind));
	const fillSummary = asSettings ? `Default · ${fillText(mode, kindNames)}` : fillText(mode, kindNames);
	// A switch flipped while following Settings makes the choice this home's own, starting from Settings' set.
	const flip = (bit, on) => act("setFillDisplays", { fill: on ? (mode | bit) : (mode & ~bit) });
	return html`<div class="displays-tab">
		${editable && (options || (!store.detailSolo && !q)) ? html`<div class="display-bar"><button ref=${optionsButton} class="btn disclosure setting" aria-expanded=${options} data-tip=${TIPS.displaysToFill} onClick=${() => setOptions(!options)}>
			<span class="grow">Displays to fill</span><span class="muted num">${fillSummary}</span><span class="chevron" aria-hidden="true"></span></button>
			${options ? html`<div class="display-options">
			<${Toggle} label=${html`Use the default <span class="muted">· Settings › Sorting</span>`} on=${asSettings}
				tip="On: this home fills the kinds of display chosen in Settings › Sorting › Default display fill. Off: it keeps its own choice, below."
				onChange=${(on) => act("setFillDisplays", { fill: on ? null : displays.globalFill })} />
			${homeKinds.map((k) => html`<${Toggle} key=${k.kind} label=${k.label} on=${fillTakes(mode, k.kind)} tip=${k.tip} onChange=${(on) => flip(k.bit, on)} />`)}
			${fills.map((k) => html`<${UseAll} key=${k.kind} kind=${k} />`)}
			${rescan}</div>` : null}</div>` : null}
		${html`<div class="manager-main">
		${store.detailSolo ? null : html`<div class="rail"><div class="rail-search"><${SearchBox} value=${filter} label="Display or item" onInput=${setFilter}
			filters=${kindOptions.length || showOptions.length > 1 ? [
				...(kindOptions.length ? [{ label: "Kind", icon: "kind", value: kindNow, options: kindOptions, onChange: setKindFilter }] : []),
				...(showOptions.length > 1 ? [{ label: "Status", icon: "status", value: showNow, options: showOptions.map((o) => ({ ...o, count: counts[o.value] })), onChange: setShow }] : [])] : null} /></div>
			<div class="rail-list">${[...groups].map(([kind, items]) => html`<div key=${kind}>
				${groups.size > 1 ? html`<button class="group fold-group" aria-expanded=${isOpen(kind)} disabled=${!folding}
					onClick=${() => setFolds({ ...folds, [kind]: !isOpen(kind) })}><${KindIcon} kind=${kind} /><span class="grow">${groupLabel(kind)}</span><span class="num">${items.length}</span>${folding ? html`<span class="chevron" aria-hidden="true"></span>` : null}</button>` : null}
				${!isOpen(kind) ? null : items.map((it) => html`<button key=${it.ref} class=${"item" + (sel === it.ref ? " on" : "") + (it.pills ? " has-pills" : "")} aria-current=${sel === it.ref}
					aria-label=${it.pills ? `${it.name}: ${it.pills.map((x) => x.name).join(", ")}` : undefined}
					onClick=${() => { shown.current = it.ref; set({ sel: it.ref }); }}>${it.pills ? html`<span class="name stack"><span class="row-name">${it.name}${it.aimed ? html`<span class="aimed"> · looking at</span>` : null}</span>
						<span class="pills">${it.pills.map((x, i) => html`<span key=${i} class="pill">${x.p || itemIconUrl(x.icon) ? html`<${HeldMark} icon=${x.icon} p=${x.p} />` : null}${x.name}</span>`)}</span></span>`
					: html`<span class="name">${it.name}${it.aimed ? html`<span class="aimed"> · looking at</span>` : null}</span>`}
					${it.books ? html`<span class="num muted">${it.books}</span>` : null}
					${it.sub && !(showNow === "unused" && it.sub === "Unused") && !it.pills?.some((x) => x.name === it.sub) ? html`<span class=${"sub" + (it.warn ? " warn" : "")}>${it.sub}</span>` : null}</button>`)}</div>`)}
				${!groups.size ? html`<div class="rail-empty"><div class="empty">No matching displays</div>
					<${Btn} onClick=${() => { setFilter(""); setShow("all"); setKindFilter("all"); }}>Clear<//></div>` : null}</div></div>`}
		<div class=${"detail" + (store.detailSolo ? " solo" : "")}>
			${displays.broken ? html`<div class="reason err">Setup file broken · the Home tab can restore or reset it</div>` : null}
			${slotCards && editable ? slotCards : null}
			${ctx && editable ? (row.mannequin ? html`<${MannequinCard} key=${row.ref} ctx=${ctx} inManager=${true} />` : html`<${DisplayCard} key=${row.ref} ctx=${ctx} inManager=${true} />`) : null}
		</div></div>`}</div>`;
}

function LearnedTab() {
	const home = store.home;
	const [filter, setFilter] = usePref("learned.search", "");
	const q = filter.trim().toLowerCase();
	const rows = home.learned.filter((l) => !q || l.name.toLowerCase().includes(q) || l.containerLabel.toLowerCase().includes(q));
	const unused = home.learned.filter((l) => l.unused).length;
	const forgetUnused = () => confirmBox(`Forget ${plural(unused, "unused learned item", "unused learned items")}?\nThey go by category again. No items move.`,
		"Forget unused", () => act("forgetStale", {}));
	return html`<div class="manager-main"><div class="detail">
		<div class="line learned-search"><${SearchBox} cls="field" value=${filter} label="Item or container" onInput=${setFilter} />
			${unused > 1 && !q ? html`<${Btn} onClick=${forgetUnused}>Forget ${plural(unused, "unused item", "unused items")}<//>` : null}</div>
		<div class="list learned-list">${rows.map((l) => html`<div class="list-row"><span class="grow">${l.name}</span>
			<span class="dest"><span class="muted">${l.containerLabel}${l.notManaged ? " · not set up" : ""}</span>${l.stale ? html`<span class="reason">${l.stale}</span>` : null}</span>
			<${Btn} onClick=${() => act("removeLearned", { item: l.item })}>Forget<//></div>`)}</div>
		${!rows.length ? html`<div class="empty">${filter ? "No match" : "Nothing learned"}</div>` : null}</div></div>`;
}

// ---- Keep rules (a home's and every home's) ----------------------------------------------------------------------

const TOKENS = [{ id: "equipped", name: "Equipped" }, { id: "favorited", name: "Favorited" }, { id: "quest", name: "Quest items" }];

function selectorName(sel) {
	const token = TOKENS.find((t) => t.id === sel.toLowerCase());
	if (token) return token.name;
	if (sel.includes("|")) {
		const key = refKey(sel);
		const names = store.home?.keepNames ?? {};
		return names[sel] ?? Object.entries(names).find(([k]) => refKey(k) === key)?.[1] ?? store.home?.inventory?.find((i) => refKey(i.ref) === key)?.name ?? sel;
	}
	return patternName(sel);
}

// The category of an item a keep rule names (the plugin classifies it), for its icon.
function keepCategoryOf(sel) {
	if (!sel.includes("|")) return null;
	const cats = store.home?.keepCategories ?? {};
	const key = refKey(sel);
	return cats[sel] ?? Object.entries(cats).find(([k]) => refKey(k) === key)?.[1] ?? null;
}

function quotaName(q) {
	if (q.category) return patternName(q.category);
	if (q.forms?.length) return q.forms.map(selectorName).join(", ");
	if (q.keywordsAny?.length) return q.keywordsAny.join(", ");
	return "?";
}

// "Plugin.esm|0x00ABCDEF" as core::FormRef::Parse reads it: one '|', a plugin file name (.esm/.esp/.esl, none of
// the characters a file name can't have), an optional 0x and 1-8 hex digits up to the local id 0xFFFFFF. null if not.
function parseRef(text) {
	const parts = String(text).split("|");
	if (parts.length !== 2) return null;
	const plugin = parts[0].trim();
	const idText = parts[1].trim().replace(/^0x/i, "");
	if (plugin.length <= 4 || /[\x00-\x1f\x7f|/\\:"<>?*]/.test(plugin) || !/\.(esm|esp|esl)$/i.test(plugin)) return null;
	if (!/^[0-9a-f]{1,8}$/i.test(idText)) return null;
	const id = parseInt(idText, 16);
	return id > 0xffffff ? null : { plugin, id };
}

// One spelling per reference, for comparing ("skyrim.esm|0x1d4ec" and "Skyrim.esm|0x0001D4EC" are one item).
function refKey(text) {
	const r = parseRef(text);
	return r ? `${r.plugin.toLowerCase()}|${r.id}` : String(text).toLowerCase();
}

// The written form: the plugin as typed, the id as 0x and eight hex digits.
function refText(r) {
	return `${r.plugin}|0x${r.id.toString(16).toUpperCase().padStart(8, "0")}`;
}

// What a rule can name: the three tokens, every category, the items the player carries.
function SelectorPicker({ categoriesOnly, onPick, onClose, exclude = [], kept = [], everyHome = [] }) {
	const [query, setQuery] = useState("");
	const [folds, toggleOne] = useFolds();
	const toggleFold = foldOne(folds, toggleOne);
	useLayer(true, onClose);
	const tree = categoryTree();
	const q = query.trim().toLowerCase();
	const rows = [];
	// Worn, favorited and quest items are always kept (core Evaluate, before any rule): the tokens aren't offered; saved
	// ones still show and remove.
	if (tree) for (const r of categoryRows(tree, query, false, folds)) if (r.match !== false) rows.push({ ...r, id: r.pattern, key: r.id, dot: true, depth: q ? 0 : r.depth });
	if (!categoriesOnly && q) for (const item of store.home?.inventory ?? []) if (item.name.toLowerCase().includes(q)) rows.push({ id: item.ref, name: item.name, item: true, depth: 0 });
	// A rule can name an item not carried, typed as "Plugin.esp|0x...".
	if (q) rows.sort((x, y) => (y.name.toLowerCase() === q) - (x.name.toLowerCase() === q));
	const had = rows.length;
	const taken = new Set([...exclude, ...kept].map(refKey));
	const excluded = new Set(exclude.map(refKey));
	let hidAdded = false, hidKept = false;
	for (let i = rows.length - 1; i >= 0; i--) if (taken.has(refKey(rows[i].id))) {
		if (!q && !excluded.has(refKey(rows[i].id))) rows[i] = { ...rows[i], keptRow: true };
		else if (rows[i].group && !q) rows[i] = { ...rows[i], foldOnly: true };
		else { if (excluded.has(refKey(rows[i].id))) hidAdded = true; else hidKept = true; rows.splice(i, 1); }
	}
	// Under a group Always keeps, every category is kept too: the group says so once.
	const keptGroups = rows.filter((r) => r.keptRow && r.group).map((r) => r.id.replace(/\.\*$/, ""));
	for (let i = rows.length - 1; i >= 0; i--) if (keptGroups.some((b) => rows[i].id !== b + ".*" && rows[i].id.startsWith(b + "."))) rows.splice(i, 1);
	const typed = query.trim();
	const typedRef = categoriesOnly ? null : parseRef(typed);
	const exact = rows.some((r) => refKey(r.id) === refKey(typed) || r.name.toLowerCase() === q) || taken.has(refKey(typed));
	// Typed text is a rule only as a form reference the core accepts (FormRef::Parse); categories and tokens are listed.
	const raw = !!typedRef && !exact;
	const added = q ? [...exclude.map((x) => [x, "Already added"]), ...kept.filter((x) => !exclude.some((e) => refKey(e) === refKey(x))).map((x) => [x, "Always kept here"])]
		.filter(([x]) => selectorName(x).toLowerCase().includes(q)).slice(0, 5) : [];
	const exactAdded = added.filter(([x]) => selectorName(x).toLowerCase() === q);
	const statusRow = ([x, why]) => html`<div key=${"added:" + x} class="opt covered-row inline">${rows.some((o) => o.dot) ? html`<${Mark} />` : null}<span class="name">${selectorName(x)}</span><span class="count">${why}</span></div>`;
	return html`<div class="picker">
		<${Search} value=${query} onInput=${setQuery} placeholder=${categoriesOnly ? "Category" : "Category or item"} />
		<div class="options">${exactAdded.map(statusRow)}${rows.slice(0, 160).map((r) => r.foldOnly ? html`<${TreeRow} key=${r.id} row=${{ ...r, id: r.key ?? r.id }} toggle=${toggleFold} searching=${false}>
			<button class="opt" aria-expanded=${r.open} onClick=${() => toggleFold(r.key ?? r.id)}><${Mark} p=${r.id} /><span class="name">${r.name}</span></button><//>`
			: kept.length && !r.item && keptBy(kept, r.id) ? html`<${TreeRow} key=${r.id} row=${{ ...r, group: false, id: r.key ?? r.id }} toggle=${toggleFold} searching=${!!q} inline=${!!q}>
				<div class=${"opt covered-row" + (q ? " inline" : "")}><span class="name">${r.name}</span><span class="count">Always kept here</span></div><//>`
			: html`<${TreeRow} key=${r.id} row=${{ ...r, id: r.key ?? r.id }} toggle=${toggleFold} searching=${!!q} inline=${!!q}><button class=${"opt" + (q ? " inline" : "")} onClick=${() => onPick(r.id)}>
			${r.dot ? html`<${Mark} p=${r.id} />` : q && rows.some((o) => o.dot) ? html`<${Mark} />` : null}<span class="name">${r.name}${r.item && rows.some((o) => !o.item && (o.name.toLowerCase().startsWith(r.name.toLowerCase()) || r.name.toLowerCase().startsWith(o.name.toLowerCase()))) ? html`<span class="muted"> · Item</span>` : null}${everyHome.some((x) => refKey(x) === refKey(r.id)) ? html`<span class="muted"> · Every home</span>` : null}${kept.length && keptBy(kept, r.id) ? html`<span class="muted"> · Always kept here</span>` : null}</span></button><//>`)}
			${raw ? html`<button class="opt" onClick=${() => onPick(refText(typedRef))}><span class="name">Use “${typed}”</span></button>` : null}
			${added.filter((e) => !exactAdded.includes(e)).map(statusRow)}
			${!rows.length && !raw && !added.length ? html`<div class="picker-empty muted">${hidAdded || (typedRef && excluded.has(refKey(typed))) ? "Already added" : hidKept || (typedRef && taken.has(refKey(typed))) ? "Always kept here" : had ? "Already added" : "No match"}</div>` : null}</div></div>`;
}

function SelectorList({ label, scope, list, onChange, adding, setAdding, kept = [], wins = [], everyHome = [], tip }) {
	const trigger = useRef(null);
	const chips = useRef(null);
	const close = () => { setAdding(false); focusAfterRender(trigger); };
	const removeAt = (sel, i) => { onChange(list.filter((x) => x !== sel)); requestAnimationFrame(() => (chips.current?.querySelectorAll(".chip .x")[i] ?? trigger.current)?.focus()); };
	// Picking: one heading ("Always keep") with Done at its end.
	if (adding) return html`<div class="keep-list"><div class="line"><span class="grow fold-title">${label} keep${scope ? html`<span class="muted scope">· ${scope}</span>` : null}</span>
		<${Btn} buttonRef=${trigger} expanded=${true} onClick=${close}>Back<//></div>
		<${SelectorPicker} exclude=${list} kept=${kept} everyHome=${everyHome} onPick=${(id) => { if (!list.some((x) => refKey(x) === refKey(id))) onChange([...list, id]); close(); }} onClose=${close} /></div>`;
	if (!list.length) return html`<div class="keep-list"><div class="line"><span class="label" data-tip=${tip}>${label}</span><div class="grow chips">
		<${Btn} buttonRef=${trigger} kind="category-trigger" ariaLabel=${`Add ${label.toLowerCase()}-keep rule`} onClick=${() => setAdding(true)}>Add rule<//></div></div></div>`;
	return html`<div class="keep-list"><div class="line"><span class="label" data-tip=${tip}>${label}</span><div class="grow chips" ref=${chips}>
		${adding ? null : list.map((sel, i) => html`<span key=${sel} class=${"chip removable" + (keptBy(wins, sel) ? " inactive" : "")}>
			${!sel.includes("|") && !TOKENS.some((t) => t.id === sel) ? html`<${Mark} p=${sel} />` : keepCategoryOf(sel) && iconOf(keepCategoryOf(sel)) ? html`<${Mark} p=${keepCategoryOf(sel)} />` : null}
			${selectorName(sel)}${keptBy(wins, sel) ? html`<span class="muted"> · Always wins</span>` : null}<button class="x" aria-label=${`Remove ${selectorName(sel)}`} onClick=${() => removeAt(sel, i)}>×</button></span>`)}
		<${Btn} buttonRef=${trigger} kind="category-trigger" ariaLabel=${`Add ${label.toLowerCase()}-keep rule`} expanded=${adding} onClick=${adding ? close : () => setAdding(true)}>${adding ? "Done" : "Add rule"}<//></div></div>
		${adding ? html`<${SelectorPicker} exclude=${list} onPick=${(id) => { if (!list.some((x) => refKey(x) === refKey(id))) onChange([...list, id]); close(); }} onClose=${close} />` : null}</div>`;
}

function Stepper({ value, min, max, step = 1, format, onChange, disabled, field, name }) {
	const clamp = (v) => Math.min(max, Math.max(min, v));
	const [draft, setDraft] = useState(String(value));
	useEffect(() => setDraft(String(value)), [value]);
	const skip = useRef(false);
	const wrap = useRef(null);
	const base = () => { const n = parseInt(draft, 10); return field && Number.isFinite(n) ? clamp(n) : value; };
	const commit = () => {
		if (skip.current) { skip.current = false; return; }
		const v = base();
		setDraft(String(v));
		if (v !== value) onChange(v);
	};
	const by = (d) => { const v = clamp(base() + d); setDraft(String(v)); if (v !== value) onChange(v); };
	return html`<span class="stepper" ref=${wrap}>
		<button class="btn framed" disabled=${disabled || base() <= min} aria-label=${name ? `Decrease ${name}` : "Less"} onClick=${() => by(-step)}>−</button>
		${field ? html`<input class="field amount num" inputmode="numeric" aria-label=${field} value=${draft} onInput=${(e) => setDraft(e.target.value.replace(/[^0-9]/g, ""))}
			onKeyDown=${(e) => { if (e.key === "Enter" && !e.repeat) commit(); if (e.key === "Escape") { skip.current = true; setDraft(String(value)); } }}
			onBlur=${(e) => { if (wrap.current?.contains(e.relatedTarget)) return; commit(); }} />`
		: html`<span class="step-value num">${format ? format(value) : value}</span>`}
		<button class="btn framed" disabled=${disabled || base() >= max} aria-label=${name ? `Increase ${name}` : "More"} onClick=${() => by(step)}>+</button></span>`;
}

// One keep config, edited in place: every change is saved at once (the plugin writes it and the snapshot comes back).
function KeepEditor({ keep, onSave, inherited, onActive, scope }) {
	// The one picker open: "always", "never", "quota" (a new one) or a quota's index.
	const [active, setActive] = useState(null);
	const [openQuota, setOpenQuota] = useState(-1);
	// A picker opens under the row that opened it and the rest of the rules stay (the user's rule, 2026-12-08), so the
	// editor never takes the pane: onActive only ever says so.
	useEffect(() => { onActive?.(false); }, []);
	const addQuota = useRef(null);
	const quotaButtons = useRef([]);
	const addingQuota = active === "quota";
	const changing = typeof active === "number" ? active : -1;
	const closeQuota = (i) => { setActive(null); requestAnimationFrame(() => (i === undefined ? addQuota.current : quotaButtons.current[i])?.focus()); };
	const shows = () => true;
	const plainQuota = (q) => !q.keywordsAny?.length && !q.forms?.length;
	const quotaTaken = (skip) => (keep.quotas ?? keep.rules ?? []).filter((q, j) => j !== skip && plainQuota(q)).map((q) => q.category);
	useLayer(openQuota >= 0 && active === null, () => { const i = openQuota; setOpenQuota(-1); requestAnimationFrame(() => quotaButtons.current[i]?.focus()); });
	const editing = openQuota >= 0 && active === null;
	const quotaPane = useRef(null);
	const fromRow = useRef(false);
	const changeButton = useRef(null);
	useLayoutEffect(() => {
		if (!editing) return;
		if (fromRow.current) { fromRow.current = false; const f = quotaPane.current?.querySelector(".quota-edit .amount"); f?.focus(); f?.select(); }
		else changeButton.current?.focus();
	}, [editing]);
	const foldQuota = () => { const i = openQuota; setOpenQuota(-1); requestAnimationFrame(() => quotaButtons.current[i]?.focus()); };
	const [showInherited, setShowInherited] = useState(false);
	const inheritedButton = useRef(null);
	const save = (patch) => onSave({ ...keep, ...patch });
	const own = [...(keep.always ?? []), ...(keep.never ?? [])];
	const notOwn = (list) => (list ?? []).filter((x) => !keptBy(own, x));
	const others = inherited ? { ...inherited, always: notOwn(inherited.always), never: notOwn(inherited.never) } : null;
	const inheritedShown = !!others && active === null && openQuota < 0 && hasInherited(others);
	useLayer(showInherited && inheritedShown, () => { setShowInherited(false); focusAfterRender(inheritedButton); });
	useEffect(() => { if (showInherited && !(others && hasInherited(others))) setShowInherited(false); });
	// A file may call its quotas "rules" (an older name): read and written under the key it uses.
	const key = keep.quotas ? "quotas" : keep.rules ? "rules" : "quotas";
	const quotas = keep[key] ?? [];
	const saveQuotas = (list) => save({ [key]: list });
	const setQuota = (i, patch) => saveQuotas(quotas.map((q, j) => (j === i ? { ...q, ...patch } : q)));
	const part = (q) => [q.keywordsAny?.length && q.category ? q.keywordsAny.join(", ") : "", q.forms?.length && q.category ? q.forms.map(selectorName).join(", ") : ""].filter(Boolean).join(" · ");
	return html`<div class="keep">
		${shows("always") ? html`<${SelectorList} label="Always" scope=${scope} tip=${TIPS.keepAlways} list=${keep.always ?? []} everyHome=${inherited?.always ?? []} onChange=${(always) => save({ always })}
			adding=${active === "always"} setAdding=${(on) => setActive(on ? "always" : null)} />` : null}
		${shows("never") ? html`<${SelectorList} label="Never" scope=${scope} tip=${scope === "This home" ? TIPS.keepNeverHome : TIPS.keepNever} list=${keep.never ?? []} kept=${keep.always ?? []} wins=${keep.always ?? []} onChange=${(never) => save({ never })}
			adding=${active === "never"} setAdding=${(on) => setActive(on ? "never" : null)} />` : null}
		${addingQuota ? html`<div class="keep-list"><div class="line"><span class="grow fold-title">New quota${scope ? html`<span class="muted scope">· ${scope}</span>` : null}</span>
			<${Btn} buttonRef=${addQuota} expanded=${true} onClick=${() => closeQuota()}>Back<//></div>
			<${SelectorPicker} categoriesOnly=${true} exclude=${quotaTaken(-1)} onPick=${(category) => { closeQuota(); saveQuotas([...quotas, { category, quota: 1 }]); }}
				onClose=${() => closeQuota()} /></div>` : null}
		${changing >= 0 ? html`<div class="keep-list"><div class="line"><span class="grow fold-title">Change ${quotaName(quotas[changing])} quota</span>
			<${Btn} onClick=${() => closeQuota(changing)}>Back<//></div>
			<${SelectorPicker} categoriesOnly=${true} exclude=${[quotas[changing].category, ...(plainQuota(quotas[changing]) ? quotaTaken(changing) : [])].filter(Boolean)}
				onPick=${(category) => { const i = changing; closeQuota(i); if (category !== quotas[i].category) setQuota(i, { category }); }}
				onClose=${() => closeQuota(changing)} /></div>` : null}
		${active === null && !quotas.length ? html`<div class="keep-list"><div class="line"><span class="label" data-tip=${TIPS.keepQuotas}>Quotas</span><div class="grow chips">
			<${Btn} buttonRef=${addQuota} kind="category-trigger" onClick=${() => setActive("quota")}>Add quota<//></div></div></div>` : null}
		${editing ? (() => { const i = openQuota; const q = quotas[i]; return q ? html`<div class="keep-list" ref=${quotaPane}><div class="line"><span class="grow fold-title">${quotaName(q)} quota${scope ? html`<span class="muted scope">· ${scope}</span>` : null}</span>
				<${Btn} onClick=${foldQuota}>Back<//></div>
				<div class="line quota-edit"><${Stepper} value=${q.quota ?? 0} min=${0} max=${999} field="Quota amount" onChange=${(quota) => setQuota(i, { quota })} />
					${(q.quota ?? 0) > 0 ? html`<button class="btn restock" role="switch" aria-checked=${!!q.restock} data-tip=${TIPS.quotaRestock} onClick=${() => setQuota(i, { restock: !q.restock })}>Restock<span aria-hidden="true" class=${"switch" + (q.restock ? " on" : "")}></span></button>` : null}
					<${Btn} buttonRef=${changeButton} onClick=${() => setActive(i)}>Change category<//>
					<${Btn} onClick=${() => { setOpenQuota(-1); saveQuotas(quotas.filter((_, j) => j !== i)); requestAnimationFrame(() => (quotaButtons.current[Math.min(i, quotas.length - 2)] ?? addQuota.current)?.focus()); }}>Remove<//></div></div>` : null; })() : null}
			${active === null && !editing && quotas.length ? html`<div class="line"><span class="label" data-tip=${TIPS.keepQuotas}>Quotas</span><div class="grow quota-list">
			${quotas.map((q, i) => (changing >= 0 && changing !== i) || addingQuota ? null : html`<div key=${i} class="quota-fold">
				<button class="btn disclosure quota-row" ref=${(el) => { quotaButtons.current[i] = el; }} aria-expanded=${false} onClick=${() => { fromRow.current = true; setOpenQuota(i); }}>
					<span class="grow">${q.category ? html`<${Mark} p=${q.category} />` : null}${quotaName(q)}${part(q) ? html`<span class="muted"> · ${part(q)}</span>` : null}</span>
					<span class="muted num">${q.quota ?? 0}${q.restock && q.quota > 0 ? " · Restock" : ""}</span><span class="chevron" aria-hidden="true"></span></button>

				</div>`)}
			${changing < 0 && openQuota < 0 ? html`<${Btn} buttonRef=${addQuota} kind="category-trigger" expanded=${false} onClick=${() => setActive("quota")}>Add quota<//>` : null}</div></div>` : null}
			${inheritedShown ? html`<button ref=${inheritedButton} class="btn disclosure setting" aria-expanded=${showInherited} data-tip=${TIPS.inheritedRules} onClick=${() => setShowInherited(!showInherited)}>
			<span class="grow">Inherited rules</span><span class="chevron" aria-hidden="true"></span></button>
			${showInherited ? html`<${InheritedKeep} keep=${others} heading=${false} />` : null}` : null}</div>`;
}

// Every home's rules, read-only under a home's own (they apply too while "Also every home's rules" is on).
function hasInherited(keep) {
	return ["always", "never", "quotas", "rules"].some((k) => keep?.[k]?.length);
}

function InheritedKeep({ keep, heading = true }) {
	const list = (l) => (l ?? []).map(selectorName).join(", ");
	const quotas = (keep.quotas ?? keep.rules ?? []).map((q) => `${quotaName(q)} ${q.quota ?? 0}`).join(", ");
	const lines = [["Always", list(keep.always)], ["Never", list(keep.never)], ["Quotas", quotas]].filter(([, v]) => v);
	if (!lines.length) return null;
	return html`<div class="inherited">${heading ? html`<div class="muted">Every home</div>` : null}${lines.map(([label, v]) => html`<div class="line"><span class="label">${label}</span>
		<span class="grow value wrap muted">${v}</span></div>`)}</div>`;
}

// ---- Manager: the home ---------------------------------------------------------------------------------------

function AreaRow({ area, onBusy }) {
	const [renaming, setRenaming] = useState(false);
	const [name, setName] = useState(area.name);
	const field = useRef(null);
	const renameButton = useRef(null);
	// Only the busy row reports: a sibling hidden meanwhile unmounts without clearing it.
	const busy = useRef(false);
	useEffect(() => { const on = renaming; if (on !== busy.current) { busy.current = on; onBusy?.(on); } }, [renaming]);
	useEffect(() => () => { if (busy.current) onBusy?.(false); }, []);
	useLayoutEffect(() => { if (renaming) { field.current?.focus(); field.current?.select(); } }, [renaming]);
	const cancel = () => { setRenaming(false); focusAfterRender(renameButton); };
	useLayer(renaming, cancel);
	const save = () => { cancel(); if (name.trim() && name.trim() !== area.name) act("renameArea", { area: area.cell, label: name.trim() }); };
	return html`<div class="list-row">
		${renaming ? html`<input ref=${field} class="field grow" value=${name} aria-label="Area name" onInput=${(e) => setName(e.target.value)}
			onKeyDown=${(e) => e.key === "Enter" && !e.repeat && name.trim() && save()} />
			<${Btn} kind="primary" disabled=${!name.trim()} onClick=${save}>Save<//><${Btn} onClick=${cancel}>Cancel<//>`
				: html`<span class="grow">${area.name}<span class="muted">${area.main ? " · Main" : ""}${area.here ? " · Here" : ""}</span></span>
			${!area.main ? html`<${Btn} buttonRef=${renameButton} onClick=${() => { setName(area.name); setRenaming(true); }}>Rename<//>
				<${Btn} tip=${TIPS.removeArea} onClick=${() => confirmBox(`Remove ${area.name} from this home?\nIts containers are no longer used from here. No items move.`,
					"Remove area", () => act("removeArea", { area: area.cell }))}>Remove<//>` : null}`}</div>`;
}

function SaveTemplate({ home, onCancel }) {
	const [name, setName] = useState(home.layoutName || home.name);
	const [author, setAuthor] = useState(home.layoutAuthor ?? "");
	const [version, setVersion] = useState(home.layoutVersion || "1.0.0");
	const [forms, setForms] = useState(true);
	const [details, setDetails] = useState(false);
	const detailsButton = useRef(null);
	useLayer(details, () => { setDetails(false); focusAfterRender(detailsButton); });
	const file = name.trim().replace(/[<>:"/\\|?*]/g, "").replace(/^[ .]+|[ .]+$/g, "");
	const save = () => file && act("exportTemplate", { name: name.trim(), author: author.trim(), version: version.trim(), learnedAsForms: forms });
	const enterSaves = (e) => { if (e.key === "Enter" && !e.repeat) save(); };
	const nameField = useRef(null);
	useLayoutEffect(() => { nameField.current?.focus(); nameField.current?.select(); nameField.current?.scrollIntoView?.({ block: "nearest" }); }, []);
	return html`<div class="save-template">
		<div class="line"><span class="label">Name</span><input ref=${nameField} class="field grow" value=${name} aria-label="Template name" aria-invalid=${!!name.trim() && !file}
				onInput=${(e) => setName(e.target.value)} onKeyDown=${enterSaves} /></div>
			${name.trim() && !file ? html`<div class="reason note name-why">Use letters or numbers</div>` : null}
		<button ref=${detailsButton} class="btn disclosure" aria-expanded=${details} onClick=${() => setDetails(!details)}><span class="grow">Details</span>
			${details ? null : html`<span class="muted num">${[author.trim(), version.trim() && version.trim() !== "1.0.0" && "v" + version.trim()].filter(Boolean).join(" · ")}</span>`}<span class="chevron" aria-hidden="true"></span></button>
		${details ? html`<div class="line"><span class="label">Author</span><input class="field grow" value=${author} aria-label="Author" placeholder="You" onInput=${(e) => setAuthor(e.target.value)} onKeyDown=${enterSaves} />
			<span class="label short">Version</span><input class="field version" value=${version} aria-label="Version" onInput=${(e) => setVersion(e.target.value)} onKeyDown=${enterSaves} /></div>` : null}
		${home.containers.some((r) => r.learned) ? html`<${Toggle} label="Include learned items" on=${forms} tip=${TIPS.exportLearned} onChange=${setForms} />` : null}
		<div class="line"><span class="grow"></span>
			<${Btn} kind="primary" disabled=${!file} onClick=${save}>Save as template<//>
			<${Btn} onClick=${onCancel}>Cancel<//></div></div>`;
}

function templateCredit(t, flags = []) {
	return [t.author, t.version && "v" + t.version, ...flags].filter(Boolean).join(" · ");
}

// One folded row per part of the home; one opens at a time (the setup file opens on its own when it is broken).
function Fold({ id, title, summary, open, setOpen, solo, bare, tip, children }) {
	if (solo && open !== id) return null;
	if (solo) return html`<div class="fold">${bare ? null : html`<div key="head" class="fold-title">${title}</div>`}<div key="body" class="fold-body">${children}</div></div>`;
	return html`<div class="fold"><button key="head" class="btn disclosure setting" data-fold=${id} aria-expanded=${open === id} data-tip=${tip} onClick=${() => setOpen(open === id ? null : id)}>
		<span class="grow">${title}</span>${summary && open == null ? html`<span class="muted num">${summary}</span>` : null}<span class="chevron" aria-hidden="true"></span></button>
		${open === id ? html`<div key="body" class="fold-body">${children}</div>` : null}</div>`;
}

function HomeTab() {
	const home = store.home;
	const [openSale, setOpenSale] = useState(-1);
	const [salesOpen, setSalesOpen] = usePref("home.sales", false);
	const salesButton = useRef(null);
	const saleButtons = useRef([]);
	const openSaleNow = useRef(openSale);
	openSaleNow.current = openSale;
	useLayer(salesOpen, () => { setSalesOpen(false); setOpenSale(-1); focusAfterRender(salesButton); });
	useLayer(openSale >= 0, () => { const i = openSaleNow.current; setOpenSale(-1); requestAnimationFrame(() => saleButtons.current[i]?.focus()); });
	// Settings › Templates' "Save <home> as template" lands here with the form open.
	const fromSettings = useRef(!!store.openSave && home.enabled);
	if (store.openSave) store.openSave = false;
	const [saving, setSaving] = useState(fromSettings.current);
	const [part, setPart] = usePref("home.part", home.broken ? "file" : fromSettings.current ? "templates" : null, (v) => !home.broken && !fromSettings.current && typeof v === "string");
	useEffect(() => { if (part !== "selling") { setSalesOpen(false); setOpenSale(-1); } }, [part]);
	useEffect(() => { if (part === "templates" && !home.templates.length && !home.enabled) setPart(null); });
	// Esc closes the save form, then the open part, then the manager.
	const partNow = useRef(part);
	partNow.current = part;
	useLayer(!!part, () => {
		const p = partNow.current;
		setSaving(false); setRestoring(false); setPart(null);
		requestAnimationFrame(() => document.querySelector(`.fold > [data-fold="${p}"]`)?.focus());
	});
	const saveButton = useRef(null);
	const [restoring, setRestoring] = useState(!!home.broken);
	const restoreButton = useRef(null);
	const resetButton = useRef(null);
	const backupButtons = useRef({});
	const [keepPicking, setKeepPicking] = useState(false);
	const [restoreAsk, setRestoreAsk] = useState(null);  // the backup asked about
	const [resetAsk, setResetAsk] = useState(false);
	const closeReset = () => { setResetAsk(false); focusAfterRender(resetButton); };
	const closeSave = () => { setSaving(false); focusAfterRender(saveButton); };
	useLayer(saving, closeSave);
	useLayer(part === "file" && restoring && !saving && !home.broken, () => { setRestoring(false); focusAfterRender(restoreButton); });
	const detail = useRef(null);
	useLayoutEffect(() => {
		const pane = detail.current;
		const fold = part ? pane?.querySelector(`.fold > [data-fold="${part}"]`)?.parentElement : null;
		if (!fold) return;
		const box = pane.getBoundingClientRect(), r = fold.getBoundingClientRect();
		if (r.bottom > box.bottom) pane.scrollTop += r.top - box.top - 8;
	}, [part]);
	const openPart = (p) => { setSaving(false); setRestoreAsk(null); setResetAsk(false); setUseAsk(null); setRestoring(p === "file" && !!home.broken); setPart(p); };
	const keep = home.keep;
	const master = home.containers[home.masterRow];
	const multi = (home.areas?.length ?? 0) > 1;
	const ownName = home.layoutName && home.layoutName !== home.name;
	const inUse = home.templates.find((t) => t.applied);
	const headLine = inUse ? "" : [ownName ? home.layoutName : "", inUse ? "" : home.basedOn ? `Based on ${home.basedOn}` : "", inUse ? "" : home.layoutAuthor,
		inUse ? "" : home.layoutVersion && "v" + home.layoutVersion].filter(Boolean).join(" · ");
	const ownOf = (k) => !!k && ["always", "never", "quotas", "rules"].some((x) => k[x]?.length);
	const everyOn = !keep || keep.inherit !== false;
	// Nothing of its own and every home's rules on is the same as no keep block: saved as none.
	const saveKeep = (next) => act("setKeep", { keep: ownOf(next) || next.inherit === false ? next : null });
	const [useAsk, setUseAsk] = useState(null);  // the template asked about
	const [areaBusy, setAreaBusy] = useState(null);  // the area being renamed or removed
	const useButtons = useRef({});
	const solo = keepPicking || restoring || !!restoreAsk || resetAsk || !!useAsk || areaBusy !== null;
	useSolo(solo || saving);
	const datesOnly = part === "file" && restoring && !home.broken;
	const f = { open: part, setOpen: openPart, solo, bare: keepPicking || !!restoreAsk || resetAsk || datesOnly || !!useAsk };
	const closeDates = () => { setRestoring(false); focusAfterRender(restoreButton); };
	if (saving) return html`<div class="manager-main"><div class="detail"><${SaveTemplate} home=${home} onCancel=${closeSave} /></div></div>`;
	return html`<div class="manager-main"><div ref=${detail} class=${"detail home-detail" + (solo ? " solo" : "")}>
		${home.enabled && !solo && (!master || !master.available || home.warnings?.length) ? html`<div class="home-head">
			${!master ? html`<div class="reason">No master · items with nowhere to go stay with you</div>`
				: !master.available ? html`<div class="reason">Master ${master.label}: ${master.reason ?? "out of reach"}</div>` : null}
			${(home.warnings ?? []).map((w) => html`<div class="reason">${w}</div>`)}</div>` : null}
		${home.broken && !solo ? html`<div class="reason err">Setup file broken</div>` : null}

		${home.templates.length || home.enabled ? html`<${Fold} id="templates" title="Templates" tip=${TIPS.foldTemplates} summary=${inUse ? (inUse.name === home.name ? "In use" : inUse.name) : home.templates.length ? String(home.templates.length) : ""} ...${f}>
			${saving ? html`<${SaveTemplate} home=${home} onCancel=${closeSave} />` : html`
			${headLine && !useAsk ? html`<div class="muted note">${headLine}</div>` : null}
			${home.templates.length ? html`<div class="list">${home.templates.filter((t) => !useAsk || t.source === useAsk).map((t) => {
				const credit = useAsk ? "" : templateCredit(t, [t.best && !t.applied ? "best fit" : "", t.autoDraft ? "draft" : ""]);
				if (useAsk === t.source) return html`<div class="ask-row"><span class="muted grow">Replaces your changes</span>
					<${ConfirmActions} label=${t.applied ? "Reapply template" : `Use ${t.name}`} onYes=${() => { setUseAsk(null); act("useTemplate", { source: t.source }); }}
						onCancel=${() => { setUseAsk(null); requestAnimationFrame(() => useButtons.current[t.source]?.focus()); }} /></div>`;
				return html`<div class="list-row">
				<span class="grow">${t.name}${credit ? html`<span class="muted"> · ${credit}</span>` : null}</span>
				${t.applied && !(!t.hidden && !home.broken && home.ownChanges) ? html`<span class="muted status">In use</span>` : null}
				${useAsk === t.source ? null
					: !t.hidden && !home.broken && (!t.applied || home.ownChanges) ? html`<${Btn} buttonRef=${(el) => { useButtons.current[t.source] = el; }} tip=${t.applied ? TIPS.reapplyTemplate : TIPS.useTemplate}
						onClick=${() => (home.ownChanges ? setUseAsk(t.source) : act("useTemplate", { source: t.source }))}>${t.applied ? "Reapply" : "Use"}<//>` : null}
				${home.enabled && !useAsk ? html`<${Btn} tip=${t.hidden ? TIPS.addBackTemplate : TIPS.hideTemplate} onClick=${() => act("setTemplateHidden", { source: t.source, hidden: !t.hidden })}>${t.hidden ? "Add back" : "Hide"}<//>` : null}</div>`;
			})}
				</div>` : null}
			${home.enabled && !useAsk ? html`<div class="save-row"><${Btn} kind="framed" buttonRef=${saveButton} tip=${TIPS.saveTemplate} onClick=${() => setSaving(true)}>Save as template<//></div>` : null}`}
		<//>` : null}

		${home.enabled && (multi || home.areasExcluded?.length) ? html`<${Fold} id="areas" title="Areas" tip=${TIPS.foldAreas} summary=${multi ? String(home.areas.length) : ""} ...${f}>
			${multi ? html`<div class="list">${home.areas.filter((ar) => areaBusy === null || ar.cell === areaBusy).map((ar) => html`<${AreaRow} key=${ar.cell} area=${ar}
				onBusy=${(on) => setAreaBusy(on ? ar.cell : null)} />`)}</div>` : null}
			${home.areasExcluded?.length && areaBusy === null ? html`<div class="muted note">Have a setup of their own: ${home.areasExcluded.join(", ")}</div>` : null}<//>` : null}

		${home.enabled ? html`<${Fold} id="keep" title="Keep rules" tip=${TIPS.foldKeep} summary=${!everyOn ? "This home" : ownOf(keep) ? "This home + every home" : "Every home"} ...${f}>
			${keepPicking ? null : html`<${Toggle} label="Also apply every home's rules" on=${everyOn} tip=${TIPS.keepInherit} onChange=${(on) => saveKeep({ ...(keep ?? {}), inherit: on })} />`}
			<${KeepEditor} keep=${keep ?? {}} scope="This home" onSave=${saveKeep} inherited=${everyOn ? home.globalKeep : null} onActive=${setKeepPicking} /><//>` : null}

		${home.sell || home.sales?.length ? html`<${Fold} id="selling" title="Selling" tip=${TIPS.foldSelling} summary=${home.sell?.reachable && home.sell.items > 0 ? `${home.sell.items} to sell · ${home.sell.gold} g` : home.sales?.length ? plural(home.sales.length, "sale", "sales") : ""} ...${f}>
			${home.sell ? html`<${SellBlock} sell=${home.sell} />` : null}
			${home.sales?.length ? html`<button ref=${salesButton} class="btn disclosure" aria-expanded=${salesOpen} onClick=${() => { setSalesOpen(!salesOpen); setOpenSale(-1); }}><span class="grow">Sales history</span>
				${salesOpen ? null : html`<span class="muted num">${plural(home.sales.length, "sale", "sales")}</span>`}<span class="chevron" aria-hidden="true"></span></button>` : null}
			${home.sales?.length && salesOpen ? html`<div class="list sales">${home.sales.map((sale, i) => html`<div key=${i}>
			<button class="list-row btn sale" ref=${(el) => { saleButtons.current[i] = el; }} aria-expanded=${openSale === i} onClick=${() => setOpenSale(openSale === i ? -1 : i)}>
				<span class="grow num">${sale.time} <span class="muted">· ${sale.chests}${sale.timed ? " · Timed" : ""}${sale.boughtBack ? " · Bought back" : ""}</span></span>
				<span class="num">${sale.items} ${sale.items === 1 ? "item" : "items"} · ${sale.gold} g</span><span class="chevron" aria-hidden="true"></span></button>
			${openSale === i ? html`<div class="sale-lines">${sale.lines.map((l) => html`<div class="line"><span class="grow">${l.name}</span>
				<span class="muted num">${l.count} · ${l.gold} g</span></div>`)}</div>` : null}</div>`)}</div>` : null}<//>` : null}

		${home.backups.length || home.enabled || home.broken ? html`<${Fold} id="file" title="Setup file" tip=${TIPS.foldFile} summary=${home.backups.length ? plural(home.backups.length, "backup", "backups") : ""} ...${f}>
			${html`
			${home.backups.length && !resetAsk && !restoreAsk ? (datesOnly ? html`<div class="line dates-head"><span class="grow fold-title">Restore backup</span><${Btn} onClick=${closeDates}>Back<//></div>`
				: html`<${Btn} buttonRef=${restoreButton} kind="disclosure" expanded=${restoring} tip=${TIPS.restoreBackup} onClick=${() => { const on = !restoring; setRestoring(on); if (on) requestAnimationFrame(() => document.querySelector(".detail .list-row.btn.backup")?.focus()); }}>Restore backup<span class="chevron" aria-hidden="true"></span><//>`) : null}
			${home.backups.length && (restoring || restoreAsk) && !resetAsk ? html`<div class="list dates">${home.backups.filter((b) => !restoreAsk || b.path === restoreAsk).map((b) => restoreAsk === b.path
				? html`<div class="ask-row"><span class="muted grow num">${b.date}${home.enabled ? " · replaces your setup" : ""}</span><${ConfirmActions} label="Restore backup" danger=${home.enabled} onYes=${() => { setRestoreAsk(null); act("restoreBackup", { path: b.path }); }}
					onCancel=${() => { setRestoreAsk(null); requestAnimationFrame(() => backupButtons.current[b.path]?.focus()); }} /></div>`
				: html`<button class="list-row btn backup" ref=${(el) => { backupButtons.current[b.path] = el; }} aria-label=${`Restore ${b.date}`} onClick=${() => (home.enabled || home.broken ? setRestoreAsk(b.path) : act("restoreBackup", { path: b.path }))}>
					<span class="grow num">${b.date}</span></button>`)}</div>` : null}
			${(home.enabled || home.broken) && !restoreAsk && !(restoring && !home.broken) ? html`<div class="save-row">${resetAsk
				? null : html`<${Btn} tip=${TIPS.resetHome} onClick=${() => confirmBox(`Reset ${home.name}'s setup?\n${home.broken ? "The broken file is kept as .bak." : "Clears this home's setup. A backup is kept."}`,
					"Reset setup", () => act("resetHome", {}))}>Reset setup<//>`}</div>` : null}`}<//>` : null}
	</div></div>`;
}

// ---- Manager: settings (every home) ----------------------------------------------------------------------------

const PAD = { 0: 276, 1: 277, 2: 278, 3: 279, 4: 274, 5: 275, 6: 280, 7: 281, 8: 271, 9: 270, 10: 272, 11: 273, 12: 266, 13: 267, 14: 268, 15: 269 };
const PAD_NAMES = { 266: "D-pad up", 267: "D-pad down", 268: "D-pad left", 269: "D-pad right", 270: "Start", 271: "Back", 272: "Left stick", 273: "Right stick",
	274: "LB", 275: "RB", 276: "A", 277: "B", 278: "X", 279: "Y", 280: "LT", 281: "RT" };
const KEY_NAMES = { Comma: ",", Period: ".", Slash: "/", Semicolon: ";", Quote: "'", Backslash: "\\", Minus: "-", Equal: "=", BracketLeft: "[",
	BracketRight: "]", Backquote: "`", PageUp: "Page Up", PageDown: "Page Down", CapsLock: "Caps Lock", ShiftLeft: "Left Shift", ShiftRight: "Right Shift",
	ControlLeft: "Left Ctrl", ControlRight: "Right Ctrl", AltLeft: "Left Alt", AltRight: "Right Alt", ArrowUp: "Up", ArrowDown: "Down", ArrowLeft: "Left", ArrowRight: "Right",
	NumpadSubtract: "Num -", NumpadAdd: "Num +", NumpadDecimal: "Num .", NumpadEnter: "Num Enter", NumpadDivide: "Num /", NumpadMultiply: "Num *" };
function keyName(code) {
	if (code == null || code < 0) return "Off";
	if (PAD_NAMES[code]) return PAD_NAMES[code];
	if (MOUSE_NAMES[code]) return MOUSE_NAMES[code];
	const c = DX[code];
	return c ? KEY_NAMES[c] ?? c.replace(/^Key|^Digit/, "").replace(/^Numpad/, "Num ") : `Key ${code}`;
}

let capture = null;  // the key binding waiting for a press: keyboard and gamepad events go to it first

function KeyBind({ value, pad, keysOnly, shown, onChange, allowOff, tip }) {
	const [waiting, setWaiting] = useState(false);
	useLayoutEffect(() => {
		if (!waiting) return undefined;
		capture = { pad, keysOnly, done: (code) => { capture = null; setWaiting(false); if (code != null) onChange(code); } };
		return () => { if (capture?.pad === pad) capture = null; };
	}, [waiting]);
	return html`<span class="keybind">
		<button class=${"btn framed" + (waiting ? " waiting" : "")} data-tip=${waiting ? undefined : tip} onClick=${() => setWaiting(!waiting)}>${waiting ? (pad ? "Press a button" : "Press a key") : shown ?? keyName(value)}</button>
		${allowOff && !waiting && value >= 0 ? html`<${Btn} onClick=${() => onChange(-1)}>Off<//>` : null}</span>`;
}

function setting(section, key, value) {
	act("applySettings", { settings: { [section]: { [key]: value } } });
}

// Quick keys: held with the modifier, in a set-up home, each runs its verb without a menu ([Input] iQuick*).
// `tip`: what the verb does; every quick key's tip ends with where it works (QUICK_WHERE).
const QUICK_WHERE = " Held with the modifier in a home you set up; elsewhere the key works as usual.";
const QUICK = [{ key: "quickDeposit", label: "Deposit", tip: "Moves your items into their containers; keep rules decide what stays with you." },
	{ key: "quickSortAll", label: "Sort all", tip: "Moves everything in the master and in containers with categories to where it belongs." },
	{ key: "quickRestock", label: "Restock", tip: "Tops you up from your containers to your keep quotas marked Restock." },
	{ key: "quickOpenMaster", label: "Open master", tip: "Opens the master, or the area's own master where an area has one." },
	{ key: "quickSell", label: "Sell", tip: "Sells what is in the sell chest; asks first while Ask before selling is on." }];
// Shift, Ctrl and Alt count on either side (DX codes), so the modifier is named without one.
const sideless = (code) => ({ 54: 42, 157: 29, 184: 56 })[code] ?? code;
const modifierName = (code) => ({ 42: "Shift", 29: "Ctrl", 56: "Alt" })[sideless(code)] ?? keyName(code);
// -2: the modifier is the hotkey, following it (none while the hotkey is a mouse button).
const HOTKEY_MODIFIER = -2;
const modifierKey = (input) => input.quickModifier !== HOTKEY_MODIFIER ? input.quickModifier : input.hotkey > 0 && input.hotkey <= 255 ? input.hotkey : -1;

// One key per verb, never the modifier: a key another verb had moves to this one (one change, so nothing is refused).
function bindQuick(input, which, code) {
	const patch = { [which]: code };
	if (which === "quickModifier") {
		const key = code === HOTKEY_MODIFIER ? modifierKey({ ...input, quickModifier: code }) : code;
		for (const q of QUICK) if (key >= 0 && sideless(input[q.key]) === sideless(key)) patch[q.key] = -1;
	} else {
		if (code >= 0 && sideless(code) === sideless(modifierKey(input))) return;
		for (const q of QUICK) if (q.key !== which && code >= 0 && input[q.key] === code) patch[q.key] = -1;
	}
	act("applySettings", { settings: { input: patch } });
}

function Toggle({ label, on, onChange, disabled, tip }) {
	return html`<button class="btn disclosure setting" role="switch" aria-checked=${!!on} disabled=${disabled} data-tip=${tip} onClick=${() => onChange(!on)}>
		<span class="grow">${label}</span><span aria-hidden="true" class=${"switch" + (on ? " on" : "")}></span></button>`;
}

function Row({ label, children, disabled, tip }) {
	return html`<div class=${"line setting" + (disabled ? " off" : "")}><span class="grow" data-tip=${tip}>${label}</span>${children}</div>`;
}

const STEP_NAMES = { suggestCategoryAfter: "suggestion threshold", pricePercent: "price", autoSellHours: "auto-sell delay",
	radius: "range", maxIcons: "icon count", iconSize: "icon size", logLevel: "log level", scale: "menu size" };
// Each choice says what it does on hover ([Sorting] iCraftingSupply in DovaStash.ini.default).
const SUPPLY = [
	{ value: 0, label: "Auto", tip: "From storage; Off when another crafting-from-storage mod is installed; Move on VR." },
	{ value: 1, label: "Off", tip: "Stations use only what you carry." },
	{ value: 2, label: "Move", tip: "Sitting down brings the materials to you; getting up puts back what you didn't use. What you made stays with you." },
	{ value: 3, label: "From storage", tip: "The crafting menu counts your containers and takes what you lack from them. Nothing moves, so a big store causes no lag." }];

// Hover help (data-tip) for the settings and the manager's setup controls: what the control does, as a verb, in one or
// two short sentences (DovaStash.ini.default explains the same settings).
const TIPS = {
	// Settings › Hotkey
	hotkey: "Opens Dova Stash: at a container, its card; at nothing, your home's. Click, then press a key or mouse button.",
	gamepad: "The hotkey on a controller; off by default, as every button already has a game action. Click, then press a button.",
	quickSame: "Hold the hotkey and press a quick key to run its verb; a tap still opens the menu. Off: the quick keys get a modifier of their own.",
	quickModifier: "Hold this key and press a quick key to run its verb without a menu. Shift, Ctrl and Alt count on either side.",
	// Settings › Menus
	menuScale: "Makes these menus bigger or smaller. 100 % follows your screen height.",
	matchGameUI: "Adapts Dova Stash's colours and font to match your installed Skyrim UI reskin and font mod. Off: uses Dova Stash's default monochrome Jost look.",
	windows: "Moves every window you dragged or resized back to where it started.",
	// Settings › QuickLoot
	quickLoot: "Shows what a container holds and where the selected item goes in QuickLoot's info bar, with a Stash button. Off: QuickLoot looks as it does without Dova Stash.",
	quickLootTags: "Tags items that belong elsewhere in QuickLoot's list, as “Iron Sword > Weapon Rack”. Only in your homes.",
	quickLootIcons: "Shows a container's categories as your SkyUI or I4 icons in QuickLoot's corner, instead of their names.",
	// Settings › World
	activatePrompt: "Looking at a container shows its role, as “Chest (Weapons)”. Nothing is written to your save.",
	overlay: "Floats your own category icons above the containers around you, in your homes.",
	lineOfSight: "Hides the icons of containers behind walls.",
	range: "Icons show for containers up to this far away.",
	maxIcons: "Only the nearest ones show, up to this many.",
	iconSize: "Their size up close; icons shrink with distance.",
	// Settings › Sorting
	sortOnArrival: "What you put into the master moves on to its container about half a second later, even with the menu open.",
	sortOnClose: "Closing the master sorts what is left in it.",
	restockAfterDeposit: "After a Deposit, tops you up from your containers to every keep quota marked Restock. Without one, nothing happens.",
	// Settings › Learning
	learn: "An item you put into a container yourself goes there from then on. An enchanted or other variant counts as the item it is made from.",
	suggest: "Once this many items of one category were learned in a container, asks once whether to send the whole category there. No is remembered.",
	// Settings › Crafting
	materials: "At a crafting station in your home, the materials in your containers count as yours.",
	craftingGear: "Stored weapons, armor and ammo count too where a recipe uses them up, such as breakdown recipes at the smelter. Tempered or enchanted copies never count.",
	// Settings › Selling
	price: "What a sale pays, as a share of what a merchant would pay you with your Speech and perks. 100%: the game's price.",
	autoSell: "What has been in the sell chest this long sells by itself when you come home, close a container or wake up there. Never: only Sell sells.",
	confirmSell: "Sell shows the total first, with Look inside to check the chest. Off: it sells at once; the last sale can still be bought back.",
	// Keep rules (Settings › Keep rules and the Home tab)
	keepAlways: "Deposit leaves these in your inventory, and a sell chest never sells them. Worn, favorited and quest items stay without a rule.",
	keepNever: "Deposit takes these even when a quota would keep them. Always wins over Never.",
	keepNeverHome: "Deposit takes these even when a quota or every home's rules would keep them. Always wins over Never.",
	keepQuotas: "Deposit leaves up to this many of a category on you. Marked Restock, it also tops you back up from your containers.",
	quotaRestock: "Restock, and Restock after Deposit, top you up to this many from your containers. Off: the quota only limits what Deposit leaves on you.",
	inheritedRules: "Every home's rules (Settings › Keep rules). They apply here after this home's own.",
	keepInherit: "This home's rules come first; every home's rules cover the rest. Off: only this home's rules.",
	// Settings › Templates
	autoEnable: "Sets a home up from its template as soon as you walk in, instead of asking. Not where a saved setup of yours can be restored.",
	saveTemplate: "Saves this home's setup as a template, to bring back after a reset or to share.",
	catalogue: "Every template in Data/SKSE/Plugins/DovaStash/Templates. One is offered in its home when its plugins are loaded.",
	catalogueInstalled: "Only templates for homes whose mods are loaded.",
	catalogueAll: "Every template, its home's mods loaded or not.",
	// Settings › Troubleshooting
	problems: "What went wrong loading categories, templates and settings, mods that sort homes themselves, and this home's warnings.",
	logLevel: "How much goes into Documents/My Games/Skyrim Special Edition/SKSE/DovaStash.log. Trace logs everything, for a bug report.",
	resetSettings: "Puts every setting back to its default. Your hotkeys, quick keys and keep rules stay.",
	// Home tab
	foldTemplates: "Templates made for this home. Using one sets the master, sell chest and categories; learned items and keep rules stay, and nothing is moved.",
	foldAreas: "The cells this home spans. Containers in another area are used while it is loaded or when persistent; displays fill only in the area you are in.",
	foldKeep: "What Deposit leaves in your inventory in this home.",
	foldSelling: "Sells what is in the sell chest at a merchant's price, only when you choose Sell or after the auto-sell delay. Stolen, improved, quest and kept items stay.",
	foldFile: "Copies of this home's setup, one per recent session, in Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/Backups. Restore one or start over.",
	useTemplate: "Sets this home up from this template: master, sell chest and categories. Learned items and keep rules stay; nothing is moved.",
	reapplyTemplate: "Puts the template's master, sell chest and categories back, undoing your changes to them. Nothing is moved.",
	hideTemplate: "Stops offering this template in this home. The file stays; Add back undoes it.",
	addBackTemplate: "Offers this template in this home again.",
	exportLearned: "Saves where you put items by hand, so they go to the same containers for anyone using the template. Off: share it without your habits.",
	restoreBackup: "Puts this home's setup back to an earlier copy; the current one is backed up first.",
	resetHome: "Clears this home's setup to start over; it is backed up first.",
	removeArea: "Takes this area out of the home: its containers are no longer used from here. No items are moved.",
	// A container
	roleSorted: "Deposit and Sort all send it the items of its categories.",
	roleMaster: "Items with no other container go here. Making it the master clears its categories and what it learned.",
	roleSell: "What goes in is sold when you choose Sell, or after the auto-sell delay. Stolen, improved, quest and kept items stay.",
	roleOff: "Left out of sorting and learning; what is inside stays. Its categories are kept.",
	clearCategories: "Removes every category; its learned items stay.",
	removeContainer: "Takes it out of the setup; what is inside stays. Put items in by hand and it is learned again; Off keeps it out for good.",
	learned: "Items that go here because you put them here by hand.",
	forgetLearned: "Forgets the items learned for this container: they go by category again. No items are moved.",
	askAgain: "Lets Dova Stash suggest this category for this container again.",
	askAgainAll: "Lets Dova Stash suggest every declined category for this container again.",
	// A display, a mannequin
	autoFill: "Deposit, Sort all and Fill now fill it with what fits, from what you carry and store. Nothing is taken off it.",
	autoDress: "Deposit, Sort all and Redress dress it from what you carry and store.",
	includeWhenEnabled: "This home doesn't fill this kind now. On: it is filled once Displays to fill includes it.",
	fillNow: "Fills it now with what fits: what Deposit would move, and what you store.",
	dressByCategory: "Wears your best matching armor set from the categories you pick. None picked: any armor.",
	dressSet: "Wears one armor set you choose, modded ones included. It fills in as you get the pieces.",
	dressOutfit: "Keeps the exact pieces it wears now as its outfit, saved in your setup and templates.",
	redress: "Puts worn armor that doesn't match back in your containers and dresses it now.",
	dressByHand: "Opens its inventory to dress it yourself. With learning on, closing it learns the outfit.",
	stashArmor: "Takes off all its armor and puts it in your containers.",
	rememberOutfit: "Saves the pieces it wears now as its outfit, in your setup and templates.",
	unownedSets: "Lists every armor set in your load order, not only the ones you have pieces of.",
	displaysToFill: "Which kinds of display Deposit, Sort all and Fill now fill in this home.",
	useAll: "Adds every one of these not in the setup yet; ignored ones stay off.",
	lookAgain: "Looks for displays again, for example after building a new wing.",
};

// Settings › About: who made Dova Stash and what it stands on (presskit/nexus-description.bbcode.txt, the page's lib/
// and fonts/).
const CREDITS = [
	["SKSE team", "SKSE64"],
	["meh321", "Address Library for SKSE Plugins"],
	["Ryan McKenzie, CharmedBaryon, alandtse & contributors", "CommonLibSSE-NG"],
	["The QuickLoot IE team", "QuickLoot IE"],
	["PrismaUI-SKSE", "Prisma UI, which draws these menus (prismaui.dev)"],
	["The Jost Project Authors", "Jost font (OFL)"],
	["Jason Miller", "Preact (MIT) and htm (Apache-2.0)"],
	["Eddoursul", "Stash Organizer for Fallout: New Vegas, the inspiration"],
];
const LEVELS = ["Trace", "Debug", "Info", "Warnings", "Errors", "Critical", "Off"];
const SECTION_GROUPS = [["Hotkey", "Menus", "QuickLoot", "World"], ["Sorting", "Learning", "Crafting", "Selling"], ["Keep rules", "Templates", "Troubleshooting"]];
const SECTIONS = SECTION_GROUPS.flat();

// The section rail: picks the one section the pane shows.
function SectionRail({ body, active, onPick }) {
	return html`<div class="rail sections"><div class="rail-list">${SECTIONS.map((name) => html`<button key=${name} class=${"item" + (active === name ? " on" : "") + (SECTION_GROUPS.some((g, i) => i && g[0] === name) ? " group-start" : "")}
		aria-current=${active === name} onClick=${() => onPick(name)}><span class="name">${name}</span></button>`)}</div></div>`;
}

// Every template installed or not, as the old Templates page listed them: what it needs, what stops it.
function TemplateCatalogue({ templates }) {
	const [all, setAll] = usePref("settings.allTemplates", false);
	const shown = templates.filter((t) => all || t.installed);
	const status = (t) => t.homeMissing ? "home not loaded" : t.missing?.length ? `needs ${t.missing.join(", ")}` : t.conflicts?.length ? `off beside ${t.conflicts.join(", ")}` : "";
	const more = templates.some((t) => !t.installed);
	const installed = templates.filter((t) => t.installed).length;
	const head = html`<div class="section" data-tip=${TIPS.catalogue}>Catalogue</div>`;
	if (!templates.length) return html`${head}<div class="muted note">No templates</div>`;
	return html`${head}${more ? html`<div class="filters"><${Dropdown} label="Show" value=${all} onChange=${setAll} options=${[
		{ value: false, label: "Installed", count: installed, tip: TIPS.catalogueInstalled },
		{ value: true, label: "All", count: templates.length, tip: TIPS.catalogueAll }]} /></div>` : null}
		<div class="list">${shown.map((t) => {
		const credit = templateCredit(t, [t.autoDraft ? "draft" : ""]);
		const where = status(t) || (t.cell !== t.name ? t.cell : "");
		return html`<div class="list-row catalogue">
		<span class="grow">${t.name}${credit ? html`<span class="muted"> · ${credit}</span>` : null}
			${t.issues?.length ? html`<span class="sub-line reason">${t.issues.join(" · ")}</span>` : null}</span>
		${where ? html`<span class=${status(t) ? "reason" : "muted"}>${where}</span>` : null}</div>`;
	})}
		${!shown.length ? html`<div class="muted list-row">None installed</div>` : null}</div>`;
}

// What a bug report needs, as the old About page listed it.
function About({ g, v }) {
	const yes = (b) => (b ? "installed" : "not installed");
	return html`<div class="section">About</div>
		<div class="about">
			<div class="num">Version ${g.version} · ${g.runtime}</div>
			<div>Hotkey ${keyName(v.input.hotkey)}${v.input.gamepadHotkey >= 0 ? ` · gamepad ${keyName(v.input.gamepadHotkey)}` : ""}</div>
			<div>QuickLoot IE ${yes(g.quickLoot)}</div>
			<div>${g.categoryCount} categories · ${(g.templates ?? []).length} templates</div>
			${store.home?.cellText ? html`<div>Cell ${store.home.cellText}</div>` : null}
			${g.editor ? html`<div class="muted">Editor: ${g.editor}</div>` : null}
			<div class="muted">Log: Documents/My Games/Skyrim Special Edition/SKSE/DovaStash.log · backups in SKSE/DovaStash/Backups</div>
			<div>By Kexodus · github.com/Kexodus/DovaStash</div>
			<div class="muted">License GPL-3.0-or-later</div>
			<div>Credits</div>
			${CREDITS.map(([who, what]) => html`<div key=${who} class="muted">${who} · ${what}</div>`)}</div>`;
}

// Problems the plugin found loading its data: categories, templates, settings, self-sorting mods, this home.
function Diagnostics({ g }) {
	const groups = [["Categories", g.diagnostics?.categories], ["Templates", g.diagnostics?.templates], ["Settings", g.diagnostics?.settings],
		["Self-sorting mods", g.diagnostics?.selfSorting]].filter(([, l]) => l?.length);
	const home = store.home?.inHome && store.home.enabled ? store.home.warnings ?? [] : [];
	const count = groups.reduce((n, [, l]) => n + l.length, 0) + home.length;
	const head = html`<div class="section" data-tip=${TIPS.problems}>Problems${count ? html` <span class="reason num">${count}</span>` : null}</div>`;
	if (!count) return html`${head}<div class="muted note">None found</div>`;
	return html`${head}<div class="diagnostics">${groups.map(([name, list]) => html`${list.length === 1 && /^[^/\\]+[/\\]/.test(list[0].source ?? "")
			&& (list[0].source ?? "").toLowerCase().startsWith(name.toLowerCase()) ? null : html`<div class="muted">${name}</div>`}${list.map((d) => html`<div class="diag"><span class=${"dot " + (d.error ? "err" : "warn")}></span>
			<span>${d.source ? html`<span class="muted">${d.source}: </span>` : null}${d.message}</span></div>`)}`)}
			${home.length ? html`<div class="muted">${store.home.name}</div>${home.map((w) => html`<div class="diag"><span class="dot warn"></span><span>${w}</span></div>`)}` : null}</div>`;
}

function SettingsTab() {
	const g = store.global;
	const body = useRef(null);
	const [active, setActive] = usePref("settings.section", SECTIONS[0], (v) => SECTIONS.includes(v));
	const [keepPicking, setKeepPicking] = useState(false);
	useSolo(keepPicking);
	if (!g?.settings) return html`<div class="manager-main"><div class="detail"></div></div>`;
	const pick = (name) => {
		setActive(name);
		if (body.current) body.current.scrollTop = 0;
	};
	const v = g.settings;
	const set1 = setting;
	const tog = (label, section, key, tip, disabled) => html`<${Toggle} label=${label} on=${v[section][key]} tip=${tip} disabled=${disabled} onChange=${(x) => set1(section, key, x)} />`;
	const step = (section, key, min, max, stepBy, format, disabled) => html`<${Stepper} value=${v[section][key]} min=${min} max=${max} step=${stepBy} format=${format} name=${STEP_NAMES[key]}
		disabled=${disabled} onChange=${(x) => set1(section, key, x)} />`;
	const qlOff = !g.quickLoot || !v.integrations.quickLoot;
	const overlayOff = g.vr || !v.overlay.enabled;
	const supplyNow = g.craftingMode === "off" ? 1 : g.craftingMode === "move" ? 2 : g.craftingMode ? 3 : -1;
	const hasLayout = Object.keys(store.layout ?? {}).length > 0;
	// Each section opens under its own heading, every setting listed under it: nothing hides behind a disclosure
	// (the user's rule, 2026-12-08: "Its just 3 more options"). A group inside a section gets a heading too.
	const head = (text, tip) => html`<div class="section" data-tip=${tip}>${text}</div>`;
	return html`<div class="manager-main">${keepPicking ? null : html`<${SectionRail} active=${active} onPick=${pick} />`}<div class=${"detail settings" + (keepPicking ? " solo" : "")} ref=${body}>
		${keepPicking ? null : head(active === "Keep rules" ? "Keep rules · Every home" : active)}
		${active === "Hotkey" ? html`		<${Row} label="Keyboard" tip=${TIPS.hotkey}><${KeyBind} value=${v.input.hotkey} tip=${TIPS.hotkey} onChange=${(x) => set1("input", "hotkey", x)} /><//>
		${g.hotkeyClash ? html`<div class="reason note">${keyName(v.input.hotkey)} is also ${g.hotkeyClash}</div>` : null}
		<${Row} label="Gamepad" tip=${TIPS.gamepad}><${KeyBind} pad=${true} allowOff=${true} value=${v.input.gamepadHotkey} tip=${TIPS.gamepad} onChange=${(x) => set1("input", "gamepadHotkey", x)} /><//>
		${g.gamepadClash ? html`<div class="reason note">${keyName(v.input.gamepadHotkey)} is also ${g.gamepadClash}</div>` : null}
		${g.vr ? null : html`${head("Quick keys", "In a home you set up: hold the modifier and press a key.")}
		<${Toggle} label="Modifier same as hotkey" on=${v.input.quickModifier === HOTKEY_MODIFIER} tip=${TIPS.quickSame}
			onChange=${(x) => bindQuick(v.input, "quickModifier", x ? HOTKEY_MODIFIER : modifierKey(v.input) >= 0 ? modifierKey(v.input) : 42)} />
		${v.input.quickModifier === HOTKEY_MODIFIER ? null : html`<${Row} label="Modifier" tip=${TIPS.quickModifier}><${KeyBind} keysOnly=${true} allowOff=${true} value=${v.input.quickModifier} shown=${v.input.quickModifier >= 0 ? modifierName(v.input.quickModifier) : null}
			tip=${TIPS.quickModifier} onChange=${(x) => bindQuick(v.input, "quickModifier", x)} /><//>`}
		${modifierKey(v.input) >= 0 ? QUICK.map((q) => html`<${Row} key=${q.key} label=${q.label} tip=${q.tip + QUICK_WHERE}><${KeyBind} allowOff=${true} value=${v.input[q.key]} tip=${q.tip + QUICK_WHERE}
			onChange=${(x) => bindQuick(v.input, q.key, x)} /><//>`) : null}`}
		` : null}
		${active === "Menus" ? html`		<${Row} label="Size" tip=${TIPS.menuScale}>${step("ui", "scale", 70, 150, 5, (x) => `${x} %`)}<//>
		${tog("Match game UI skin and font", "ui", "matchGameUI", TIPS.matchGameUI)}
		${hasLayout ? html`<${Row} label="Windows" tip=${TIPS.windows}><${Btn} kind="framed" tip=${TIPS.windows} onClick=${resetLayout}>Put back<//><//>` : null}
		` : null}
		${active === "Sorting" ? html`		${tog("Sort what reaches the master", "sorting", "sortOnArrival", TIPS.sortOnArrival)}
		${tog("Sort when the master closes", "sorting", "distributeOnMasterClose", TIPS.sortOnClose)}
		${tog("Restock after Deposit", "sorting", "restockAfterDeposit", TIPS.restockAfterDeposit)}
		${head("Default display fill")}
		${FILL_KINDS.map((k) => html`<${Toggle} key=${k.kind} label=${k.label} on=${fillTakes(v.sorting.fillDisplays, k.kind)} tip=${k.tip}
			onChange=${(on) => set1("sorting", "fillDisplays", on ? (v.sorting.fillDisplays | k.bit) : (v.sorting.fillDisplays & ~k.bit))} />`)}
		` : null}
		${active === "Learning" ? html`		${tog("Learn where you put things", "sorting", "learn", TIPS.learn)}
		${v.sorting.learn ? html`<${Row} label="Suggest a category after" tip=${TIPS.suggest}>${step("sorting", "suggestCategoryAfter", 0, 20, 1, (x) => (x ? `${x} items` : "Never"))}<//>` : null}
		` : null}
		${active === "Crafting" ? html`		<${Row} label="Materials" tip=${TIPS.materials}><${Dropdown} label="Materials" shown=${false} value=${v.sorting.craftingSupply} onChange=${(x) => set1("sorting", "craftingSupply", x)}
			options=${SUPPLY.map((o) => ({ ...o, inherited: v.sorting.craftingSupply === 0 && o.value === supplyNow }))} /><//>
		${g.craftingWhy ? html`<div class="reason">${g.craftingWhy}</div>` : null}
		${v.sorting.craftingSupply !== 1 && g.craftingMode !== "off" ? tog("Include weapons, armor and ammo", "sorting", "craftingSupplyGear", TIPS.craftingGear) : null}
		` : null}
		${active === "Selling" ? html`		<${Row} label="Price" tip=${TIPS.price}>${step("selling", "pricePercent", 10, 200, 5, (x) => `${x}%`)}<//>
		<${Row} label="Auto-sell delay" tip=${TIPS.autoSell}>${step("selling", "autoSellHours", 0, 168, 6, (x) => (x ? `${x} h` : "Never"))}<//>
		${tog("Ask before selling", "selling", "confirm", TIPS.confirmSell)}
		` : null}
		${active === "QuickLoot" ? html`		${g.quickLoot ? html`${tog("Info bar and button", "integrations", "quickLoot", TIPS.quickLoot)}
			${!qlOff ? html`${tog("Where items belong", "integrations", "quickLootItemTags", TIPS.quickLootTags)}${tog("Category icons", "integrations", "quickLootIcons", TIPS.quickLootIcons)}` : null}`
			: html`<div class="muted note">QuickLoot IE not installed</div>`}
		` : null}
		${active === "World" ? html`		${tog("Role in the activate prompt", "integrations", "activatePrompt", TIPS.activatePrompt)}
		${head("Icons over containers", TIPS.overlay)}
		${g.vr ? html`<div class="muted note">No floating icons on VR</div>` : html`${tog("Show", "overlay", "enabled", TIPS.overlay)}
		${tog("Only in line of sight", "overlay", "requireLineOfSight", TIPS.lineOfSight, overlayOff)}
		<${Row} label="Range" tip=${TIPS.range} disabled=${overlayOff}>${step("overlay", "radius", 100, 5000, 100, (x) => `${Math.round(x / 70)} m`, overlayOff)}<//>
		<${Row} label="Icons at most" tip=${TIPS.maxIcons} disabled=${overlayOff}>${step("overlay", "maxIcons", 1, 32, 1, null, overlayOff)}<//>
		<${Row} label="Icon size" tip=${TIPS.iconSize} disabled=${overlayOff}>${step("overlay", "iconSize", 8, 128, 4, null, overlayOff)}<//>`}
		` : null}
		${active === "Keep rules" ? html`		${g.globalKeep ? html`<${KeepEditor} keep=${g.globalKeep} scope="Every home" onSave=${(keep) => act("setGlobalKeep", { keep })} onActive=${setKeepPicking} />` : null}
		` : null}
		${active === "Templates" ? html`		${tog("Set up homes from templates", "templates", "autoEnable", TIPS.autoEnable)}
		${store.ctx?.kind !== "settings" && store.home?.inHome && store.home.enabled ? html`<button class="btn disclosure setting" data-tip=${TIPS.saveTemplate}
			onClick=${() => set({ tab: "home", openSave: true })}><span class="grow">Save ${store.home.name} as template</span><span class="chevron" aria-hidden="true"></span></button>` : null}
		<${TemplateCatalogue} templates=${g.templates ?? []} />
		` : null}
		${active === "Troubleshooting" ? html`		<${Row} label="Log" tip=${TIPS.logLevel}>${step("general", "logLevel", 0, 6, 1, (x) => LEVELS[x] ?? x)}<//>
		<${Btn} kind="framed" tip=${TIPS.resetSettings} onClick=${() => confirmBox("Reset every setting?\nEvery setting but the hotkey goes back to its default.", "Reset settings", () => act("resetSettings", {}))}>Reset settings<//>
		<${Diagnostics} g=${g} />
		<${About} g=${g} v=${v} />
		` : null}
	</div></div>`;
}

const TABS = [
	{ id: "containers", label: "Containers", body: ContainersTab, home: true },
	{ id: "displays", label: "Displays", body: DisplaysTab, home: true },
	{ id: "learned", label: "Learned", body: LearnedTab, home: true },
	{ id: "home", label: "Home", body: HomeTab, home: true },
	{ id: "settings", label: "Settings", body: SettingsTab },
];

// A picker, a form or a question has the manager to itself: no tabs, no Back or Close, no bumper switching.
function managerBusy() {
	return !!(store.detailSolo || store.changingMaster || store.confirming);
}

// The tabs there is something for: outside a home, Settings alone.
function tabsNow() {
	if (store.ctx?.kind === "settings") return TABS.filter((t) => t.id === "settings");
	return store.home?.inHome ? TABS : TABS.filter((t) => !t.home);
}

function Manager() {
	const home = store.home;
	const tabs = tabsNow();
	const tab = tabs.find((t) => t.id === store.tab) ?? tabs[0];
	const Body = tab.body;
	const fromCard = store.ctx && store.ctx.kind !== "manager" && store.ctx.kind !== "settings";
	// A picker, a form or a question has the manager to itself: its own Done, Back or Cancel is the one exit.
	const busy = managerBusy();
	return html`<div class="manager">
		<div class="manager-head"><img class="brand" src="img/logo.png" alt="" /><h2 class="title">${store.ctx?.kind === "settings" ? "Settings" : home?.inHome && tab.id !== "settings" ? home.name : "Dova Stash"}${!home?.inHome && home?.notHomeReason ? html`<span class="head-note">${home.notHomeReason}</span>` : null}</h2>
			${busy ? null : html`<${CloseX} />`}</div>
		${tabs.length > 1 && !busy ? html`<nav class="tabs" aria-label="Sections">${tabs.map((t) => html`<button key=${t.id} class=${"tab" + (t.id === tab.id ? " on" : "")}
			aria-current=${t.id === tab.id} data-tip=${`${t.label[0]}, or hold the hotkey and press ${t.label[0]} in your home`} onClick=${() => set({ tab: t.id })}><span class="mnemonic">${t.label[0]}</span>${t.label.slice(1)}</button>`)}</nav>` : null}
		<${Body} key=${tab.id} /></div>`;
}

// ---- Question, toasts, app ------------------------------------------------------------------------------------

let askReturn = null;  // the button that led to the open questions

// Settings › Menus › Size: every size is in rem, so the root size scales the whole page.
function applyScale(percent) {
	if (typeof percent !== "number" || !isFinite(percent)) return;
	document.documentElement.style.setProperty("--scale", String(Math.min(150, Math.max(70, percent)) / 100));
}
let pageAsks = 0;

// A destructive verb asks in the question window before it runs (docs/PRISMA-UI.md §4.4): what goes, then the verb and
// Cancel, Cancel focused. The page's own question: the plugin never sees it.
function confirmBox(text, yes, onYes, onNo) {
	if (!store.asks.length) askReturn = document.activeElement?.closest?.("button") ?? null;
	set({ asks: [...store.asks, { id: `page-${++pageAsks}`, local: true, text, buttons: [yes, "Cancel"], resolve: (b) => (b === 0 ? onYes() : onNo?.()) }] });
	requestAnimationFrame(focusFirst);
}

function Ask({ ask }) {
	const answer = (button) => {
		const rest = store.asks.filter((a) => a.id !== ask.id);
		const closing = ask.alone && !rest.length;
		if (ask.local) ask.resolve(button);
		else send({ t: "answer", id: ask.id, button, close: closing });
		set({ asks: rest, open: closing ? false : store.open, askGone: closing ? null : ask });
		if (!closing) setTimeout(() => store.askGone === ask && set({ askGone: null }), 180);
		const back = rest.length ? null : askReturn;
		requestAnimationFrame(() => { if (back?.isConnected && !back.disabled && back.offsetParent) back.focus(); else focusFirst(); });
	};
	useLayer(true, () => answer(null));
	return html`<${AskView} ask=${ask} answer=${answer} />`;
}

function AskView({ ask, answer, leaving }) {
	return html`<div class=${"scrim" + (leaving ? " leaving" : "")}></div>
		<${Win} kind="ask" leaving=${leaving}><div class=${"ask" + (leaving ? " leaving" : "")} role="dialog" aria-modal=${!leaving} aria-labelledby=${leaving ? null : "question"}>
			<div id=${leaving ? null : "question"} class="text" data-drag>${ask.text}</div>
			<div class="verbs">${ask.buttons.map((b, i) => html`<${Btn} kind="big framed wrap" hotkey=${String(i + 1)}
				first=${ask.buttons.length > 1 && i === ask.buttons.length - 1} onClick=${() => answer?.(i)}>${b}<//>`)}</div></div><//>`;
}

function CardFor() {
	const ctx = store.ctx;
	if (!ctx) return null;
	switch (ctx.kind) {
	case "home": return html`<${HomeCard} />`;
	case "container": {
		const row = store.home?.containers.find((r) => r.ref === ctx.ref);
		return row?.master ? html`<${HomeCard} />` : row ? html`<${ContainerCard} key=${row.ref} row=${row} />`
			: html`<${Card} title=${ctx.name ?? "Container"} foot=${html`<${Btn} kind="primary" hotkey="1" onClick=${() => act("browse", { ref: ctx.ref }, true)}>Open<//>`} />`;
	}
	case "setup": return html`<${SetupCard} />`;
	case "partOf": return html`<${PartOfCard} />`;
	case "area": return html`<${AreaCard} />`;
	case "display": return html`<${DisplayCard} key=${ctx.ref} ctx=${ctx} />`;
	case "mannequin": return html`<${MannequinCard} key=${ctx.ref} ctx=${ctx} />`;
	default: return null;
	}
}

// ---- Windows: move, resize, remember ----------------------------------------------------------------------------

// Each kind of window (the card, the manager, a question) is one frame the player can drag by its head and size by
// the corner grip. Where it was left is remembered per kind, as fractions of the screen (so a new resolution keeps
// it on screen) and sizes in rem (so it scales with the text). A double click on the head puts it back.
const WIN_MIN = { card: [22, 12], manager: [44, 27], ask: [22, 10] };  // rem: width, height
const RESIZE_H = { manager: true };  // the card and a question grow with their content; their height is a cap only

function rootRem() {
	return parseFloat(getComputedStyle(document.documentElement).fontSize) || 16;
}

function saveLayout(kind, entry) {
	const layout = { ...store.layout };
	if (entry) layout[kind] = entry; else delete layout[kind];
	set({ layout });
	send({ t: "layout", layout });
}

function resetLayout() {
	set({ layout: {} });
	send({ t: "layout", layout: {} });
}

function winStyle(kind) {
	const l = store.layout?.[kind];
	if (!l) return null;
	const style = {};
	if (typeof l.x === "number" && typeof l.y === "number") {
		const x = Math.min(Math.max(l.x, 0), 0.95);
		const y = Math.min(Math.max(l.y, 0.02), 0.9);
		Object.assign(style, { left: `${x * 100}vw`, top: `${y * 100}vh`, right: "auto", transform: "none", "--maxh": `${(0.97 - y) * 100}vh` });
	}
	if (l.w) style["--w"] = `${l.w}rem`;
	if (l.h) style["--h"] = `${l.h}rem`;
	return style;
}

function Win({ kind, leaving, behind, children }) {
	const ref = useRef(null);
	// A little room above the frame, so it never touches the screen's top (the logo is inside the window's head).
	const topRoom = () => innerHeight * 0.02;
	const begin = (e, mode) => {
		if (e.button !== 0 || leaving) return;
		const el = ref.current;
		if (!el) return;
		e.preventDefault();
		e.stopPropagation();
		const r = el.getBoundingClientRect();
		const rem = rootRem();
		const sx = e.clientX;
		const sy = e.clientY;
		const before = el.style.cssText;
		// Pin the frame where it stands, so a centred one sizes from its corner and not from its middle.
		Object.assign(el.style, { left: `${r.left}px`, top: `${r.top}px`, right: "auto", transform: "none" });
		el.style.setProperty("--maxh", `${innerHeight * 0.97 - r.top}px`);
		el.classList.add(mode === "move" ? "moving" : "sizing");
		const [minW, minH] = WIN_MIN[kind];
		const onMove = (ev) => {
			const dx = ev.clientX - sx;
			const dy = ev.clientY - sy;
			if (mode === "move") {
				const x = Math.min(Math.max(r.left + dx, 8), Math.max(8, innerWidth - r.width - 8));
				const minY = topRoom();
				const y = Math.min(Math.max(r.top + dy, minY), Math.max(minY, innerHeight - r.height - 8));
				el.style.left = `${x}px`;
				el.style.top = `${y}px`;
				el.style.setProperty("--maxh", `${innerHeight * 0.97 - y}px`);
			} else {
				const w = Math.min(Math.max(r.width + dx, minW * rem), innerWidth - r.left - 8);
				el.style.setProperty("--w", `${w / rem}rem`);
				if (RESIZE_H[kind]) {
					const h = Math.min(Math.max(r.height + dy, minH * rem), innerHeight * 0.97 - r.top);
					el.style.setProperty("--h", `${h / rem}rem`);
				}
			}
		};
		const onUp = (ev) => {
			document.removeEventListener("mousemove", onMove);
			document.removeEventListener("mouseup", onUp);
			el.classList.remove("moving", "sizing");
			if (Math.abs(ev.clientX - sx) < 3 && Math.abs(ev.clientY - sy) < 3) {
				// A click, not a drag: the frame stays exactly where it was (a lifted picker stays lifted).
				el.style.cssText = before;
				return;
			}
			const n = el.getBoundingClientRect();
			// A move sets a new resting place (a picker open across it stays where it was dropped); a resize keeps the
			// resting top, not where an open picker lifted it.
			const resting = mode === "size" && pin.current !== null ? pin.current : null;
			if (mode !== "size") { pin.current = null; lift.current = null; }
			const entry = { ...(store.layout[kind] ?? {}), x: n.left / innerWidth, y: resting ?? n.top / innerHeight };
			if (mode === "size") {
				const frame = el.firstElementChild;  // the window
				const box = frame.getBoundingClientRect();
				entry.w = Math.round((box.width / rem) * 4) / 4;
				if (RESIZE_H[kind]) entry.h = Math.round((box.height / rem) * 4) / 4;
			}
			saveLayout(kind, entry);
		};
		document.addEventListener("mousemove", onMove);
		document.addEventListener("mouseup", onUp);
	};
	// A saved place can leave part of the frame off screen (another resolution, a taller manager): pull it back in.
	const pin = useRef(null);
	const lift = useRef(null);
	const hadSaved = useRef(!!store.layout?.[kind]);
	useLayoutEffect(() => {
		const fit = () => {
			const el = ref.current;
			if (!el || el.classList.contains("moving") || el.classList.contains("sizing")) return;
			const saved = store.layout[kind];
			// Put back (or a double-click) cleared the saved place: the default place again, both ways.
			if (hadSaved.current && !saved) {
				pin.current = null;
				lift.current = null;
				for (const p of ["left", "top", "right", "transform", "--maxh"]) el.style.removeProperty(p);
			}
			hadSaved.current = !!saved;
			const anchored = typeof saved?.y === "number" && el.style.transform === "none";
			// A card, and a centred window holding an open search picker, stay where they are as their content changes (up
			// only for room).
			const searching = !!el.querySelector(".picker .search");
			const picking = kind === "card" || searching;
			if (!picking && pin.current !== null) {
				pin.current = null;
				lift.current = null;
				for (const p of ["left", "top", "right", "transform", "--maxh"]) el.style.removeProperty(p);
				for (const [p, v] of Object.entries(winStyle(kind) ?? {})) el.style.setProperty(p, v);
			}
			if (picking) {
				el.style.removeProperty("--maxh");  // measured at the normal cap
				// Sideways it keeps the window's own place (saved, else the stylesheet's), so closing the picker moves nothing.
				for (const p of ["left", "right", "transform"]) el.style.removeProperty(p);
				for (const [p, v] of Object.entries(winStyle(kind) ?? {})) if (p === "left" || p === "right" || p === "transform") el.style.setProperty(p, v);
				const r0 = el.getBoundingClientRect();
				// pin: where the window rests (first place, or where it was dropped); lift: where an open search has it, which
				// only rises for room as results come, and is dropped when the search closes.
				if (pin.current === null) pin.current = r0.top / innerHeight;
				const top = Math.max(topRoom(), Math.min(((searching ? lift.current : null) ?? pin.current) * innerHeight, innerHeight - r0.height - 8));
				const left = Math.min(Math.max(r0.left, 8), Math.max(8, innerWidth - r0.width - 8));
				lift.current = searching ? top / innerHeight : null;
				Object.assign(el.style, { left: `${left}px`, top: `${top}px`, right: "auto", transform: "none" });
				el.style.setProperty("--maxh", `${innerHeight - top - 8}px`);
				return;
			}
			if (anchored) el.style.removeProperty("--maxh");  // measured at the normal cap, not the room left below
			const r = el.getBoundingClientRect();
			const minY = topRoom();
			const want = anchored ? Math.min(Math.max(saved.y, 0.02), 0.9) * innerHeight : r.top;
			const wantX = anchored && typeof saved.x === "number" ? Math.min(Math.max(saved.x, 0), 0.95) * innerWidth : r.left;
			const x = Math.min(Math.max(wantX, 8), Math.max(8, innerWidth - r.width - 8));
			const y = Math.min(Math.max(want, minY), Math.max(minY, innerHeight - r.height - 8));
			if (anchored) el.style.setProperty("--maxh", `${innerHeight - y - 8}px`);
			if (Math.abs(x - r.left) <= 0.5 && Math.abs(y - r.top) <= 0.5) return;
			Object.assign(el.style, { left: `${x}px`, top: `${y}px`, right: "auto", transform: "none" });
			el.style.setProperty("--maxh", `${innerHeight - y - 8}px`);
		};
		fit();
		addEventListener("resize", fit);
		let queued = false;
		const observer = typeof MutationObserver === "function" ? new MutationObserver(() => {
			if (queued) return;
			queued = true;
			requestAnimationFrame(() => { queued = false; fit(); });
		}) : null;
		if (ref.current) observer?.observe(ref.current, { childList: true, subtree: true });
		return () => { removeEventListener("resize", fit); observer?.disconnect(); };
	});
	const onDown = (e) => {
		const handle = e.target.closest?.(".card-head, .manager-head, [data-drag]");
		if (!handle || e.target.closest("button, input, textarea, select, a, .chip")) return;
		begin(e, "move");
	};
	const onDouble = (e) => {
		if (!e.target.closest?.(".card-head, .manager-head, [data-drag]") || e.target.closest("button, input")) return;
		if (store.layout[kind]) saveLayout(kind, null);
	};
	return html`<div ref=${ref} class=${`win ${kind}-win` + (leaving ? " leaving" : "") + (behind ? " behind" : "")} style=${winStyle(kind)} onMouseDown=${onDown} onDblClick=${onDouble}>
		${children}
		${leaving ? null : html`<div class="grip" aria-hidden="true" onMouseDown=${(e) => begin(e, "size")}></div>`}</div>`;
}

const FADE_MS = 180;

// ---- Scrolling ----------------------------------------------------------------------------------------------------
// Each scrolling pane opens where the player left it (the user's rule, 2026-12-08: "remember where the user left off"):
// the manager's rail and detail per tab (Settings per section), a card's body per kind of card. Kept in store.prefs
// ("scroll.<where>.<pane>", PrismaView.json); a pane at the top keeps nothing.
const SCROLL_PANES = [".rail-list", ".detail", ".card-body"];
const scrollPlace = () => store.view === "manager"
	? `m.${store.tab}${store.tab === "settings" ? "." + (store.prefs["settings.section"] ?? "") : ""}`
	: `c.${store.ctx?.kind ?? "card"}`;
const paneKey = (el) => {
	const pane = SCROLL_PANES.find((s) => el.matches?.(s));
	return pane ? `scroll.${scrollPlace()}.${pane.slice(1)}` : null;
};
const scrollRestored = new WeakMap();  // pane -> the key it was restored for (Preact reuses a pane across tabs)
const scrollSeen = new WeakMap();      // pane -> when it first waited for its content
let scrollWait = 0;
function restoreScroll() {
	if (!store.open) return;
	let waiting = false;
	for (const el of document.querySelectorAll(SCROLL_PANES.join(","))) {
		const key = paneKey(el);
		if (!key || scrollRestored.get(el) === key) continue;
		const want = store.prefs[key] ?? 0;
		const room = el.scrollHeight - el.clientHeight;
		// The snapshot may still be on its way: wait for content up to 1.5 s, then go as far as there is.
		const first = scrollSeen.get(el)?.key === key ? scrollSeen.get(el).t : performance.now();
		if (!scrollSeen.has(el) || scrollSeen.get(el).key !== key) scrollSeen.set(el, { key, t: first });
		if (want > room && performance.now() - first < 1500) { waiting = true; continue; }
		el.scrollTop = Math.min(want, Math.max(0, room));
		scrollRestored.set(el, key);
	}
	if (waiting && !scrollWait) scrollWait = setTimeout(() => { scrollWait = 0; restoreScroll(); }, 100);
}
document.addEventListener("scroll", (e) => {
	const el = e.target;
	if (!(el instanceof Element) || !store.open) return;
	const key = paneKey(el);
	if (key && scrollRestored.get(el) === key) savePref(key, Math.round(el.scrollTop), 0);
}, true);

// The wheel scrolls three times as far as Ultralight's default ("waaaay too slow"), at least 90 px a notch, in the
// nearest pane that can scroll that way.
const WHEEL_SPEED = 3;
const scroller = (el, down) => {
	for (; el && el !== document.body; el = el.parentElement) {
		const y = getComputedStyle(el).overflowY;
		if ((y === "auto" || y === "scroll") && el.scrollHeight > el.clientHeight + 1
			&& (down ? el.scrollTop + el.clientHeight < el.scrollHeight - 1 : el.scrollTop > 0)) return el;
	}
	return null;
};
document.addEventListener("wheel", (e) => {
	if (e.ctrlKey || !e.deltaY) return;
	const el = scroller(e.target, e.deltaY > 0);
	if (!el) return;
	const px = e.deltaMode === 1 ? e.deltaY * 40 : e.deltaMode === 2 ? e.deltaY * el.clientHeight : e.deltaY;
	el.scrollTop += Math.sign(px) * Math.max(Math.abs(px) * WHEEL_SPEED, 90);
	e.preventDefault();
}, { passive: false, capture: true });

function App() {
	const [, tick] = useState(0);
	const [fading, setFading] = useState(false);
	const wasOpen = useRef(false);
	useEffect(() => {
		rerender = () => tick((n) => n + 1);
		rerender();  // messages that came before the first render are in the store already
		send({ t: "ready" });
	}, []);
	// Closing keeps the last view on screen while it fades out; opening again mid-fade fades it back in.
	useEffect(() => {
		if (wasOpen.current && !store.open) {
			setFading(true);
			const t = setTimeout(() => setFading(false), FADE_MS);
			wasOpen.current = false;
			return () => clearTimeout(t);
		}
		if (store.open) { wasOpen.current = true; setFading(false); }
		return undefined;
	}, [store.open]);
	// While the page fades out it keeps drawing what it showed: the last view and the last question.
	const last = useRef({ ask: null, alone: false });
	const ask = store.asks[0];
	if (store.open) last.current = { ask: ask ?? null, alone: !!ask?.alone };
	const drawn = store.open || fading;
	const alone = store.open ? !!ask?.alone : last.current.alone;
	const showCard = drawn && !alone;
	const ctx = store.ctx;
	// The frame is keyed by what it shows, so moving between a card and the manager (or to another thing) rises anew.
	const winKey = store.view === "manager" ? "manager" : `card:${ctx?.kind}:${ctx?.ref ?? ctx?.cell}`;
	return html`
		<div class="toasts">${store.toasts.map((t) => html`<div key=${t.id}
			class=${"toast" + (t.failed ? " failed" : "") + (t.leaving ? " leaving" : "")}>${t.text}</div>`)}</div>
		${drawn ? html`<div class=${"stage" + (store.open ? " in" : " out")}>
			${showCard ? html`<${Win} key=${winKey} behind=${!!(store.open && ask)} kind=${store.view === "manager" ? "manager" : "card"}>${store.view === "manager" ? html`<${Manager} />` : html`<${CardFor} />`}<//>` : null}
			${store.open && store.askGone && store.askGone !== ask ? html`<${AskView} key=${"gone" + store.askGone.id} ask=${store.askGone} leaving=${true} />` : null}
			${store.open && ask ? html`<${Ask} key=${ask.id} ask=${ask} />` : !store.open && last.current.ask ? html`<${AskView} key=${"last" + last.current.ask.id} ask=${last.current.ask} />` : null}</div>` : null}`;
}

// ---- Keyboard and gamepad ---------------------------------------------------------------------------------------

// DirectInput scan codes (the plugin's hotkey) as KeyboardEvent.code.
const DX = { 2: "Digit1", 3: "Digit2", 4: "Digit3", 5: "Digit4", 6: "Digit5", 7: "Digit6", 8: "Digit7", 9: "Digit8", 10: "Digit9", 11: "Digit0",
	16: "KeyQ", 17: "KeyW", 18: "KeyE", 19: "KeyR", 20: "KeyT", 21: "KeyY", 22: "KeyU", 23: "KeyI", 24: "KeyO", 25: "KeyP",
	30: "KeyA", 31: "KeyS", 32: "KeyD", 33: "KeyF", 34: "KeyG", 35: "KeyH", 36: "KeyJ", 37: "KeyK", 38: "KeyL",
	44: "KeyZ", 45: "KeyX", 46: "KeyC", 47: "KeyV", 48: "KeyB", 49: "KeyN", 50: "KeyM",
	59: "F1", 60: "F2", 61: "F3", 62: "F4", 63: "F5", 64: "F6", 65: "F7", 66: "F8", 67: "F9", 68: "F10", 87: "F11", 88: "F12",
	12: "Minus", 13: "Equal", 26: "BracketLeft", 27: "BracketRight", 39: "Semicolon", 40: "Quote", 43: "Backslash",
	51: "Comma", 52: "Period", 53: "Slash",
	41: "Backquote", 15: "Tab", 57: "Space", 199: "Home", 207: "End", 201: "PageUp", 209: "PageDown", 210: "Insert", 211: "Delete",
	14: "Backspace", 28: "Enter", 58: "CapsLock", 42: "ShiftLeft", 54: "ShiftRight", 29: "ControlLeft", 157: "ControlRight", 56: "AltLeft", 184: "AltRight",
	200: "ArrowUp", 208: "ArrowDown", 203: "ArrowLeft", 205: "ArrowRight",
	71: "Numpad7", 72: "Numpad8", 73: "Numpad9", 74: "NumpadSubtract", 75: "Numpad4", 76: "Numpad5", 77: "Numpad6", 78: "NumpadAdd",
	79: "Numpad1", 80: "Numpad2", 81: "Numpad3", 82: "Numpad0", 83: "NumpadDecimal", 156: "NumpadEnter", 181: "NumpadDivide", 55: "NumpadMultiply" };
// Mouse buttons the plugin takes as a hotkey (SKSE 258-263: middle, 4, 5...), by MouseEvent.button.
const MOUSE_DX = { 1: 258, 3: 259, 4: 260 };
const MOUSE_NAMES = { 258: "Middle mouse", 259: "Mouse 4", 260: "Mouse 5", 261: "Mouse 6", 262: "Mouse 7", 263: "Mouse 8" };

function scope() {
	const win = document.querySelector(".ask:not(.leaving)") ?? document.querySelector(".manager") ?? document.querySelector(".card");
	// An open inline confirmation takes the keys: number keys and arrows can't reach the verbs behind it.
	return win?.querySelector(".confirm-row") ?? win;
}

// Right unfolds the focused row's group, Left folds it (the chevron is the mouse's); false when there is nothing to do.
function twistFocused(open) {
	const el = document.activeElement;
	const twist = el?.dataset?.fold != null ? el : el?.closest?.(".tree-row")?.querySelector("button.twist");
	if (twist && (twist.getAttribute("aria-expanded") === "true") !== open) { twist.click(); return true; }
	if (open) return false;
	const row = el?.closest?.(".tree-row");
	const depth = Number(row?.dataset.depth ?? 0);
	if (!row || !depth) return false;
	const rows = [...(row.closest(".options")?.querySelectorAll(".tree-row") ?? [])];
	for (let i = rows.indexOf(row) - 1; i >= 0; i--) {
		if (Number(rows[i].dataset.depth ?? 0) < depth) { const opt = rows[i].querySelector(".opt"); if (opt) { opt.focus(); return true; } return false; }
	}
	return false;
}

// After a picker or question that had the card to itself closes, the focus goes back to what opened it on the card
// that comes back (its Add category, else the selected role or mode, else the card's first choice).
function refocusCard(selector) {
	requestAnimationFrame(() => {
		const root = document.querySelector(".manager .detail") ?? document.querySelector(".win:not(.behind) .card");
		const target = (selector && root?.querySelector(selector)) ?? root?.querySelector(".btn.category-trigger, .chip-open") ?? root?.querySelector(".seg button.on, .seg button[data-first]");
		if (target) target.focus();
		else focusFirst();
	});
}

function focusables(root) {
	return root ? [...root.querySelectorAll("button:not([disabled]):not([tabindex='-1']), input")].filter((el) => el.offsetParent !== null) : [];
}

function focusFirst() {
	const root = scope();
	if (!root) return;
	const primary = root.querySelector(".rail-list .item.on") ?? root.querySelector(".picker .search") ?? root.querySelector("[data-first]") ?? root.querySelector(".btn.primary")
		?? root.querySelector(".card-foot .btn:not([disabled])")
		?? focusables(root).find((e) => !e.classList.contains("close-x")) ?? focusables(root)[0];
	primary?.focus();
}

const ROWS = ".seg, .chips, .card-foot, .tabs, .verbs";

function move(dir, sideways, rows) {
	const root = scope();
	if (!root) return;
	let list = focusables(root);
	const active = document.activeElement;
	const from = rows && active && !root.matches(".confirm-row") ? active.closest(ROWS) : null;
	if (rows && active && list.includes(active)) {
		const i = list.indexOf(active);
		let k = i;
		do k = (k + dir + list.length) % list.length; while (k !== i && from && from.contains(list[k]));
		let next = list[k];
		const into = next?.closest(ROWS);
		if (into && into !== from && root.contains(into)) next = into.querySelector("button.on, .tab.on, [aria-pressed='true']:not([disabled]), .category-trigger, .chip-open") ?? focusables(into)[0] ?? next;
		if (k !== i && next) { next.focus(); next.scrollIntoView?.({ block: "nearest" }); return; }
	}
	if (sideways && active) {
		const group = active.closest(".seg, .chips, .verbs, .tabs, .card-foot, .confirm-row, .line");
		if (group) list = focusables(group);
		// The chips wrap over lines: Right on the last (Add category) stays put rather than jump back to the first chip's ×.
		if (group?.matches(".chips")) { const i = list.indexOf(active); if (i + dir < 0 || i + dir >= list.length) return; }
	}
	const i = list.indexOf(active);
	const next = list[i < 0 ? 0 : (i + dir + list.length) % list.length];
	next?.focus();
	next?.scrollIntoView?.({ block: "nearest" });
}

function returnToCard() {
	set({ view: "card" });
	requestAnimationFrame(() => { const nav = document.querySelector(".card-foot .btn.nav"); if (nav) nav.focus(); else focusFirst(); });
}

// In game the plugin forwards Esc (Prisma's focus menu keeps it from the page); a browser preview has only the key.
function inGame() {
	return typeof window.dovaSend === "function";
}

// Esc: a key wait first, then the newest picker, form or question, then the whole menu.
function escapeKey() {
	if (!store.open) return;
	if (capture) { capture.done(null); return; }
	if (layers.length) back();
	else closePage();
}

// Hover help: any element with data-tip shows it in one floating label after a short rest, kept inside the window.
let tipFor = null;
let tipTimer = 0;
let tipBox = null;
function hideTip() {
	clearTimeout(tipTimer);
	tipBox?.remove();
	tipBox = null;
	tipFor = null;
}
document.addEventListener("mouseover", (e) => {
	const target = e.target.closest?.("[data-tip]");
	if (target === tipFor) return;
	hideTip();
	if (!target?.dataset.tip) return;
	tipFor = target;
	tipTimer = setTimeout(() => {
		if (!target.isConnected) return;
		tipBox = document.createElement("div");
		tipBox.className = "hover-tip";
		tipBox.textContent = target.dataset.tip;
		document.body.appendChild(tipBox);
		const r = target.getBoundingClientRect();
		const w = tipBox.offsetWidth, h = tipBox.offsetHeight;
		const x = Math.min(Math.max(8, r.left + r.width / 2 - w / 2), window.innerWidth - w - 8);
		const y = r.bottom + 6 + h > window.innerHeight - 8 ? r.top - h - 6 : r.bottom + 6;
		tipBox.style.left = `${x}px`;
		tipBox.style.top = `${y}px`;
	}, 350);
});
document.addEventListener("mousedown", hideTip, true);
window.addEventListener("keydown", hideTip, true);

function back() {
	if (layers.length) {
		layers[layers.length - 1]();
		return;
	}
	if (store.view === "manager" && store.ctx && store.ctx.kind !== "manager" && store.ctx.kind !== "settings") {
		returnToCard();
		return;
	}
	closePage();
}

const CODE_DX = Object.fromEntries(Object.entries(DX).map(([dx, code]) => [code, Number(dx)]));

window.addEventListener("mousedown", () => document.body.classList.add("mouse"), true);

window.addEventListener("mousedown", (e) => {
	if (!capture || capture.pad || capture.keysOnly || MOUSE_DX[e.button] == null) return;
	e.preventDefault();
	capture.done(MOUSE_DX[e.button]);
}, true);

window.addEventListener("keydown", (e) => {
	document.body.classList.remove("pad", "mouse");
	if (!store.open) return;
	if (capture) {
		e.preventDefault();
		if (e.repeat) return;
		if (e.key === "Escape") { if (!inGame()) capture.done(null); return; }
		if (!capture.pad && CODE_DX[e.code] != null) capture.done(CODE_DX[e.code]);
		return;
	}
	const typing = e.target instanceof HTMLInputElement;
	if (e.repeat && e.key === "Enter" && !typing) { e.preventDefault(); return; }
	// Esc closes the open picker, form or question first; otherwise it closes the menu (Back is the on-screen way back).
	if (e.key === "Escape") { e.preventDefault(); if (!e.repeat && !inGame()) escapeKey(); return; }
	// A tab's letter (its underlined first letter) opens it, as K+letter does from the world.
	if (!typing && !e.repeat && !e.ctrlKey && !e.altKey && !e.metaKey && store.view === "manager" && !managerBusy() && /^[a-z]$/i.test(e.key)) {
		const t = tabsNow().find((x) => x.label[0].toLowerCase() === e.key.toLowerCase());
		if (t && tabsNow().length > 1) { e.preventDefault(); set({ tab: t.id }); return; }
	}
	if (e.key === "ArrowDown" || (e.key === "Tab" && !e.shiftKey)) { e.preventDefault(); move(1, false, e.key === "ArrowDown" && !typing); return; }
	if (e.key === "ArrowUp" || (e.key === "Tab" && e.shiftKey)) { e.preventDefault(); move(-1, false, e.key === "ArrowUp" && !typing); return; }
	if (!typing && (e.key === "ArrowRight" || e.key === "ArrowLeft") && twistFocused(e.key === "ArrowRight")) { e.preventDefault(); return; }
	if (!typing && (e.key === "ArrowRight" || e.key === "ArrowLeft") && crossPanes(e.target, e.key === "ArrowRight")) { e.preventDefault(); return; }
	if (!typing && e.key === "ArrowRight") { e.preventDefault(); move(1, true); return; }
	if (!typing && e.key === "ArrowLeft") { e.preventDefault(); move(-1, true); return; }
	if (typing && e.key === "Enter" && !e.repeat && e.target.closest(".picker")) {
		const hits = [...e.target.closest(".picker").querySelectorAll(".opt:not(:disabled)")].filter((o) => o.offsetParent);
		if (hits.length === 1) { e.preventDefault(); hits[0].click(); return; }
	}
	if (typing && e.key === "Enter" && !e.repeat && e.target.closest(".rail-search")) {
		const hits = [...e.target.closest(".rail").querySelectorAll(".rail-list .item")].filter((o) => o.offsetParent);
		if (hits.length === 1) { e.preventDefault(); crossPanes(hits[0], true); return; }
		if (hits.length) { e.preventDefault(); hits[0].focus(); return; }
	}
	if (!typing && !e.repeat && /^[0-9]$/.test(e.key)) {
		const target = scope()?.querySelector(`[data-key="${e.key}"]:not([disabled])`);
		if (target) { e.preventDefault(); target.focus(); target.click(); }
	}
});

// Right from the manager's rail opens the entry (selecting it first) and steps into its detail; Left from the first
// control of a detail group steps back to the selected entry. Arrow keys and the d-pad share it. True when handled.
function crossPanes(el, right) {
	if (openConfirm || !el?.closest) return false;
	const detailFirst = () => focusables(document.querySelector(".manager .detail"))[0];
	if (right && el.closest(".rail-list .item") && !el.classList.contains("on")) {
		el.click();
		requestAnimationFrame(() => detailFirst()?.focus());
		return true;
	}
	if (right && el.closest(".rail-list") && (!el.closest(".sections") || el.classList.contains("on"))) {
		const first = detailFirst();
		if (first) { first.focus(); return true; }
		return false;
	}
	if (!right && el.closest(".manager .detail")) {
		const group = el.closest(".seg, .chips, .verbs, .tabs, .card-foot, .confirm-row, .line");
		if (!group || focusables(group)[0] === el) {
			const back = document.querySelector(".manager .rail-list .item.on");
			if (back) { back.focus(); return true; }
		}
	}
	return false;
}

// Gamepad (Prisma UI's controls events): A accepts, B goes back, the d-pad moves, the bumpers switch tabs.
window.addEventListener("mousemove", () => document.body.classList.remove("pad"));

window.prismaUi?.controls?.addEventListener("gamepadbuttondown", (e) => {
	document.body.classList.add("pad");
	document.body.classList.remove("mouse");
	if (!store.open) return;
	const { action, w3cButtonIndex: b } = e.detail;
	if (capture) {
		if (capture.pad && PAD[b] != null) capture.done(PAD[b]);
		else if (!capture.pad && action === "cancel") capture.done(null);
		return;
	}
	if (action === "accept") {
		if (scope()?.contains(document.activeElement)) document.activeElement.click();
	} else if (action === "cancel") back();
	else if (b === 12) move(-1, false, true);
	else if (b === 13) move(1, false, true);
	else if ((b === 14 || b === 15) && twistFocused(b === 15)) return;
	else if ((b === 14 || b === 15) && crossPanes(document.activeElement, b === 15)) return;
	else if (b === 14) move(-1, true);
	else if (b === 15) move(1, true);
	else if ((b === 4 || b === 5) && store.view === "manager" && !store.asks.length && !managerBusy()) {
		const tabs = tabsNow();
		const i = Math.max(0, tabs.findIndex((t) => t.id === store.tab));
		set({ tab: tabs[(i + (b === 5 ? 1 : tabs.length - 1)) % tabs.length].id });
		requestAnimationFrame(() => document.querySelector(".tab.on")?.focus());
	}
});

// Right-click never reaches Ultralight as contextmenu (Prisma's limits page): nothing here needs it.

const mount = document.getElementById("root");
render(html`<${App} />`, mount);
// Any render, the root's or a tab's own (a Settings section), may bring a pane to restore.
new MutationObserver(restoreScroll).observe(mount, { childList: true, subtree: true });

// Keyboard and gamepad keep a place on the page: when a change takes away the element that had the focus (a removed
// chip, a closed picker, an inline confirm, a rename), the focus goes to the card's first choice again.
new MutationObserver(() => {
	if (store.open && document.activeElement === document.body) {
		requestAnimationFrame(() => { if (store.open && document.activeElement === document.body) focusFirst(); });
	}
}).observe(mount, { childList: true, subtree: true });
