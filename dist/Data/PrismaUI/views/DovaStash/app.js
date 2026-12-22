// Dova Stash on Prisma UI (docs/PRISMA-UI.md). One page: the card the hotkey opens, the home manager, questions and
// toasts. The plugin pushes its models' snapshots (dovaReceive) and gets every change back as an action (dovaSend).
// Preact + htm, no build step: Prisma's Ultralight runs ES2022.
"use strict";

const { h, render } = preact;
const { useState, useEffect, useLayoutEffect, useRef, useContext } = preactHooks;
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
	banner: null,      // persistent unfocused HUD warning banner ({signature, home, lines[], hotkey, gamepadHotkey})
	bannerGone: null,  // previous banner kept briefly while it fades out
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
		rememberHandoff();
		layers.length = 0;
		set({ open: false });
	}
}

// A verb that hands over to a game menu (Open, Browse, Dress by hand, a crafting station: act's `close`) keeps where the
// menu stood: the view, the manager's tab and selection, the card, and the verb pressed. The next open comes back
// exactly there, however long after (the user's rule, 2026-12-10: "when exiting menu and going back in, PUT ME BACK
// WHERE I LEFT OFF"; no time limit since 2026-12-11), unless it asks for something of its own (a quick-key chord's tab,
// Settings, the spotlight, another home) or the place is gone (the card's thing left the home's snapshot). Scroll, folds
// and filters come back as always (prefs); focus lands on the verb that left. A manager row gone falls to the list's first.
let handoff = null;
function rememberHandoff() {
	const verb = recentVerb()?.textContent?.trim() ?? "";
	handoff = { view: store.view, tab: store.tab, sel: store.view === "manager" ? store.prefs[`sel.${store.tab}`] ?? store.sel : store.sel,
		ctx: store.ctx, verb };
	handoff.listed = handoffListed(handoff);
}
function takeHandoff(ctx) {
	const h = handoff;
	handoff = null;
	if (!h || ctx.tab || ctx.part || (ctx.cell ?? 0) !== (h.ctx?.cell ?? 0)) return null;
	// A prompt, Settings or the spotlight, or a card on another thing than the one left: what was asked for opens.
	if (!["manager", "home", "container", "mannequin", "display"].includes(ctx.kind)) return null;
	if (ctx.ref && ctx.ref !== h.ctx?.ref && ctx.ref !== h.sel) return null;
	return handoffThere(h) ? h : null;
}
// Whether the card left is still there: the plugin pushes the home and its displays before `open`, so a container or a
// display listed when the menu was left and no longer listed (its setup changed, the template swapped) has gone, and
// what was asked for opens instead. One never listed (a container not set up, its bare Open card) stays itself.
function handoffListed(h) {
	if (h.view !== "card" || !h.ctx?.ref) return null;
	const cell = h.ctx.cell ?? 0;
	const rows = h.ctx.kind === "container" ? store.home?.cell === cell && store.home.containers
		: h.ctx.kind === "display" || h.ctx.kind === "mannequin" ? store.displays?.cell === cell && store.displays.rows : null;
	return rows ? rows.some((r) => r.ref === h.ctx.ref) : null;  // null: no snapshot of this home to tell by
}
const handoffThere = (h) => h.listed !== true || handoffListed(h) !== false;
// Focus on the verb that handed over (its words), else the view's first focus.
function focusVerb(words) {
	const root = scope();
	const verb = words && root ? [...root.querySelectorAll("button")].find((b) => b.textContent.trim() === words && !b.disabled && b.offsetParent) : null;
	if (verb) verb.focus(); else focusFirst();
}

function closePage() {
	layers.length = 0;
	send({ t: "close" });
	set({ open: false, asks: [] });
}

// A toast (docs/PRISMA-UI.md §4.3): `icon`, what it is about (a UI_ICONS name, the verb's); `idle`, nothing was done (the
// icon dimmed); `failed`, the action did not happen (the warning mark).
function toast(text, failed, icon, idle) {
	const id = ++toastId;
	set({ toasts: [...store.toasts, { id, text, failed, icon, idle }].slice(-3) });
	setTimeout(() => set({ toasts: store.toasts.map((t) => (t.id === id ? { ...t, leaving: true } : t)) }), 3700);
	setTimeout(() => set({ toasts: store.toasts.filter((t) => t.id !== id) }), 4000);
}

let bannerFadeTimer = 0;
function setBanner(data) {
	const next = data && Array.isArray(data.lines) && data.lines.length ? data : null;
	clearTimeout(bannerFadeTimer);
	if (next) {
		set({ banner: next, bannerGone: null });
		return;
	}
	if (!store.banner) {
		if (store.bannerGone) set({ bannerGone: null });
		return;
	}
	const prev = store.banner;
	set({ banner: null, bannerGone: prev });
	bannerFadeTimer = setTimeout(() => {
		if (store.bannerGone === prev) set({ bannerGone: null });
	}, 200);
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
			fontStyle.textContent = font.medium
				? `@font-face { font-family: "DovaSkin"; src: url("${regUrl}") format("truetype"); font-weight: 400; font-style: normal; }\n` +
					`@font-face { font-family: "DovaSkin"; src: url("data:font/ttf;base64,${font.medium}") format("truetype"); font-weight: 500; font-style: normal; }`
				: `@font-face { font-family: "DovaSkin"; src: url("${regUrl}") format("truetype"); font-weight: 400 500; font-style: normal; }`;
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
	// The press a key binding waits for, from the plugin (KeyBind): a key, a mouse button past right click, a pad button.
	case "captured": if (capture && (capture.pad ? PAD_NAMES[m.code] != null : m.code < 256 || MOUSE_NAMES[m.code] != null)) capture.done(m.code); break;
	// The hotkey or the quick-key modifier went down or up, as the game reads it (gameKey).
	case "held": gameKey(m.code, !!m.down); break;
	case "open": {
		layers.length = 0;
		gameDown.clear();
		store.promoted = null;
			store.changeFrom = null;
		store.awaitMaster = null;
		const back = takeHandoff(m.ctx);
		if (back) {
			set({ ctx: back.ctx, open: true, view: back.view, tab: back.tab, sel: back.sel, gs: null });
			requestAnimationFrame(() => requestAnimationFrame(() => focusVerb(back.verb)));
			break;
		}
		// The manager opened on no target (the hotkey's long press) selects what it showed last on that tab.
		const managerTab = m.ctx.tab ?? (m.ctx.kind === "settings" ? "settings" : store.prefs.tab ?? (store.tab === "settings" ? "containers" : store.tab));
		// `tab`: the long press of the hotkey and its letter chords (K+C, K+D...) open the manager on a tab.
		// The search chord over the game opens the spotlight (§4.5); a search left open in the manager starts closed again.
		set({ ctx: m.ctx, open: true, view: m.ctx.kind === "manager" || m.ctx.kind === "settings" ? "manager" : m.ctx.kind === "spotlight" ? "spotlight" : "card",
			sel: m.ctx.ref ?? (m.ctx.kind === "manager" ? store.prefs[`sel.${managerTab}`] ?? null : null), gs: null,
			tab: managerTab,
			...(m.ctx.part === "restock" || m.ctx.part === "keep" ? { openPart: RESTOCK_LANDING.part } : {}) });  // the Restock quick key with nothing to restock
		requestAnimationFrame(m.ctx.part === "restock" || m.ctx.part === "keep" ? landRestock : focusFirst);
		break;
	}
	case "close":
		layers.length = 0;
		set({ open: false, asks: [] });
		break;
	case "toast": toast(m.text, m.failed, m.icon, m.idle); break;
	case "banner": setBanner(m.data); break;
	case "ask":
		if (!store.asks.length) askReturn = document.activeElement?.closest?.("button") ?? null;
		// Asked with a menu open, right after a verb (Sell, Save as template): it opens at that verb (InlineAsk).
		if (!m.alone && store.open) m.anchor = recentVerb();
		set({ asks: [...store.asks, m] });
		if (m.alone) {
			set({ open: true });
		}
		requestAnimationFrame(() => { if (store.asks[0] === m) focusFirst(); });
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
// A filter with no icon (none of its own, nor its group's: SetFilterIcons, IconService::ForCategory) wears the sliders,
// the player's own filter, in the house style, as does the "Filters" group of those under none: every filter row and
// chip has its mark.
const filterMark = (p) => { const id = p.replace(/\.\*$/, ""); return (id === "user" || isFilterId(id)) && !iconOf(p); };
// A saved filter (the player's own, DESIGN §7.3) also wears the custom-filter badge at its mark's lower right, over its own
// icon, wherever a mark shows: chips, picker rows, keep rules, display choices, search results, Settings › Custom filters.
// A filter that no longer exists, or a category this load order lacks, wears the warning mark instead (its chip warned too).
function Mark({ p, quiet }) {
	if (p && !quiet && matchesNothing(p)) {
		return html`<span class="icon-slot chip-warn-mark" aria-hidden="true"><${UiIcon} name="warn" /></span>`;
	}
	const badged = !!p && !quiet && !!filterOf(p.replace(/\.\*$/, ""));
	const badge = badged ? html`<${FilterBadge} />` : null;
	const tip = badged ? "Custom filter" : undefined;
	// A filter with no icon of its own wears the sliders: that mark says it already (sliders on sliders would say it twice).
	if (p && !quiet && filterMark(p)) return html`<span class="icon-slot filter-mark" aria-hidden="true"><${UiIcon} name="tune" /></span>`;
	if (!store.icons?.size) return html`<span class=${"dot" + (p ? "" : " blank")} style=${p ? { background: quiet ? "transparent" : colourOf(p) } : null} aria-hidden="true"></span>`;
	const icon = p && !quiet ? iconOf(p) : null;
	return html`<span class=${"icon-slot" + (badged ? " badged" : "")} aria-hidden="true" data-tip=${tip}>${icon ? html`<img src=${icon.url} alt="" />`
		: p && !quiet ? html`<span class="dot" style=${{ background: colourOf(p) }}></span>` : null}${badge}</span>`;
}

// The custom-filter badge: two sliders (the filter's own sliders, the builder's Advanced), in the house style at about half
// the mark's size with the stroke doubled to read at the same weight, set out past the art's lower right corner so it
// covers little of it. The row's own text colour (on a selected row too): a kind of thing, never a warning.
function FilterBadge() {
	return html`<svg class="filter-badge" viewBox="0 0 32 32" aria-hidden="true"><path d="M3 10 H29 M3 22 H29" /><path class="fill" d="M17 4 H23 V16 H17 Z M9 16 H15 V28 H9 Z" /></svg>`;
}

// The displays' item icons (`itemIcons`: the player's inventory icon of what a display holds, PRISMA-UI §3.2) as data
// URLs, made once per displays message; a row's `holdsIcons` indexes them beside `holdsNames` (-1: none).
// The home message has its own list for the items keep rules name (`keepIcons`, keepItemIcon).
const itemIconCaches = new Map();
function itemIconUrl(i, list = store.displays?.itemIcons) {
	if (!(i >= 0) || !list?.[i]) return null;
	const key = list === store.home?.itemIcons ? "home" : "displays";
	let cache = itemIconCaches.get(key);
	if (cache?.of !== list) itemIconCaches.set(key, cache = { of: list, urls: list.map((svg) => "data:image/svg+xml," + encodeURIComponent(svg)) });
	return cache.urls[i];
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
function categoryRows(tree, query, counted = false, open = null, skip = null) {
	const q = query.trim().toLowerCase();
	const rows = [];
	const visit = (node, depth, shown) => {
		if (skip?.(node)) return false;
		if (counted && !(node.count > 0)) return false;
		const kids = (node.children ?? []).map((i) => tree.nodes[i]).filter((k) => !skip?.(k) && (!counted || k.count > 0));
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

function unresolvedOf(pattern) {
	if (typeof pattern !== "string" || !pattern) return null;
	const map = store.home?.unresolved;
	return map ? map[pattern.toLowerCase()] ?? null : null;
}

// A category of a mod that is not installed, an unknown one, or a filter that is gone.
const matchesNothing = (pattern) => !!unresolvedOf(pattern) || missingFilter(pattern);

function unresolvedTip(pattern) {
	if (typeof pattern !== "string" || !pattern) return undefined;
	const info = unresolvedOf(pattern);
	if (info?.reason) return info.reason;
	return missingFilter(pattern) ? TIPS.missingFilter : undefined;
}

function patternName(pattern) {
	if (pattern === "*") return "Everything";
	const id = pattern.replace(/\.\*$/, "");
	if (missingFilter(id)) return `${filterWords(id)} (missing filter)`;
	const info = unresolvedOf(pattern);
	if (info?.name) return info.name;
	return categoryTree()?.byId.get(id)?.name ?? id;
}

// A filter a rule or a container still names after it was deleted, or Filters.json lost it: the rule keeps it and
// skips it (core: it matches nothing) until a filter with that id is back (made again under its name, Restore, a
// template carrying it). Shown by its id's words, never dropped.
function missingFilter(pattern) {
	const id = pattern.replace(/\.\*$/, "");
	const tree = categoryTree();
	return isFilterId(id) && !!tree && !tree.byId.has(id);
}
const filterWords = (id) => { const w = id.slice(5).replace(/-/g, " ").trim(); return w ? w[0].toUpperCase() + w.slice(1) : id; };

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
	return html`<div class="held-list" data-display=${d.ref}>${names.map((n, i) => html`<div key=${i} class="held"><${HeldMark} icon=${d.holdsNames ? d.holdsIcons?.[i] : undefined} p=${cat(i)} /><span class="grow">${n}</span></div>`)}${more > 0 ? html`<div class="held muted">and ${more} more</div>` : null}</div>`;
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

// A button is a list row (style.css, the button set): no frame, no fill. One with a number key is marked .framed and
// its key sits in its top left corner. `icon`: the verb's icon (UI_ICONS), drawn before its word in the button's own colour.
// A question this verb asked (inlineAsk: its anchor) is drawn here in its place (InlineAsk); the button stays, hidden, so
// the focus comes back to it. Always two children, so the button is never remade when a question opens.
// `blocked`: why it can't run yet (a disabled action says why, PRISMA-UI §2): dimmed, the reason its tooltip, and still
// pressable, so its onClick can show what is missing (useBlocked).
function Btn({ onClick, kind = "", hotkey: n, disabled, children, expanded, buttonRef, ariaLabel, first, tip, icon, blocked }) {
	const hotkey = actionKey(n);
	const framed = hotkey && !/\b(primary|framed)\b/.test(kind) ? " framed" : "";
	const own = useRef(null);
	const ask = inlineAsk();
	const asked = !!ask && !!own.current && ask.anchor === own.current;
	const setRef = (el) => { own.current = el; if (typeof buttonRef === "function") buttonRef(el); else if (buttonRef) buttonRef.current = el; };
	return html`<button ref=${setRef} class=${"btn " + kind + framed + (icon ? " iconed" : "") + (asked ? " asked" : "") + (blocked ? " blocked" : "")} data-key=${hotkey} disabled=${disabled}
		aria-disabled=${blocked ? "true" : undefined} aria-label=${ariaLabel} data-tip=${blocked || tip} data-first=${first ? "" : undefined} aria-expanded=${expanded} onClick=${onClick}>
		${hotkey ? html`<kbd class="key" aria-hidden="true">${hotkey}</kbd>` : null}${icon ? html`<${UiIcon} name=${icon} />` : null}${children}</button>${asked ? html`<${InlineAsk} key=${ask.id} ask=${ask} />` : null}`;
}

// Every choice is one control: "Kind  All" opens a list of choices under it (no row of buttons; Ultralight draws no native
// <select> popup, so the list is the page's own). Esc or a click elsewhere closes it; the d-pad moves through it. It is as
// wide as its words, never its pane's width. `first`: the card's first focus (a mannequin's dressing).
// `buttonRef`: the trigger, for focus to return to. A choice's `onReselect` runs when the chosen one is picked again.
function Dropdown({ label, value, options, onChange, tip, shown = true, icon, first, buttonRef }) {
	const [open, setOpen] = useState(false);
	const ownTrigger = useRef(null);
	const trigger = buttonRef ?? ownTrigger;
	const list = useRef(null);
	const close = () => { setOpen(false); focusAfterRender(trigger); };
	useLayer(open, close);
	useLayoutEffect(() => roomFor(open && list.current), [open]);
	useLayoutEffect(() => { if (open) (list.current?.querySelector("[aria-selected='true']") ?? list.current?.querySelector("button"))?.focus(); }, [open]);
	useEffect(() => {
		if (!open) return undefined;
		const away = (e) => { if (!list.current?.contains(e.target) && !trigger.current?.contains(e.target)) setOpen(false); };
		window.addEventListener("mousedown", away, true);
		return () => window.removeEventListener("mousedown", away, true);
	}, [open]);
	const current = options.find((o) => o.value === value) ?? options[0];
	const iconed = options.some((o) => o.icon);  // a choice without an icon keeps the slot, so the names line up
	// Auto says what it comes to ("Auto · Prisma").
	const resolved = options.find((o) => o.inherited);
	// A pick puts focus back on the trigger at once, so whatever the choice opens (a picker, a question) takes it after.
	const pick = (o) => { setOpen(false); trigger.current?.focus(); if (o.value !== value) onChange(o.value); else o.onReselect?.(); };
	return html`<div class="dropdown">
		<button ref=${trigger} class="dropdown-trigger" aria-haspopup="listbox" aria-expanded=${open} aria-label=${label || undefined} data-first=${first ? "" : undefined} data-tip=${tip ?? (icon ? label : undefined)} onClick=${() => setOpen(!open)}>
			${icon ? html`<span class="trigger-icon"><${UiIcon} name=${icon} /></span>` : shown ? html`<span class="muted">${label}</span>` : null}<span class="grow">${current?.label}${resolved && resolved !== current ? html` <span class="muted">· ${resolved.label}</span>` : null}</span>
			<span class="chevron" aria-hidden="true"></span></button>
		${open ? html`<div class="dropdown-list" role="listbox" aria-label=${label} ref=${list}>${options.map((o) => html`<button key=${String(o.value)} role="option"
			aria-selected=${o.value === value} class=${o.value === value ? "on" : ""} data-tip=${o.tip} onClick=${() => pick(o)}>
			${o.icon ? html`<${KindIcon} kind=${o.icon} />` : iconed ? html`<span class="kind-tile blank" aria-hidden="true"></span>` : null}<span class="grow">${o.label}</span>${o.count != null ? html`<span class="muted num">${grouped(o.count)}</span>` : null}</button>`)}</div>` : null}</div>`;
}

// What keeps a verb from running, shown when it is pressed anyway (PRISMA-UI §2: a disabled action says why). `reason`:
// {key, text, focus} for the first thing missing, or null. `stop()` (first thing in the verb) returns true when it can't run:
// it focuses what is missing and marks it (`flag`, the reason drawn by FlagReason) until the reason changes.
function useBlocked(reason) {
	const [flag, setFlag] = useState(null);
	useEffect(() => { if (flag && (flag.key !== reason?.key || flag.text !== reason?.text || flag.row !== reason?.row)) setFlag(null); }, [reason?.key, reason?.text, reason?.row]);
	const stop = () => {
		if (!reason) return false;
		setFlag(reason);
		requestAnimationFrame(() => reason.focus?.());
		return true;
	};
	return [flag, stop];
}
// The reason under the field it marks: a short muted line in the warning colour, fading in.
function FlagReason({ flag, cls = "" }) {
	return flag ? html`<div class=${"flag-reason " + cls} role="alert">${flag.text}</div>` : null;
}

// An open list that would run past the foot of the card's body (a short card: the filter builder's Type) makes the body
// that much taller while it is open, up to the card's own limit (past that the body scrolls), so the list is never cut
// off. Returns the effect's cleanup.
function roomFor(el) {
	const body = el?.closest?.(".card-body");
	if (!body || !/(auto|scroll)/.test(getComputedStyle(body).overflowY)) return undefined;
	const lack = Math.ceil(el.getBoundingClientRect().bottom + 8 - body.getBoundingClientRect().bottom);
	if (lack <= 0) return undefined;
	const pad = parseFloat(getComputedStyle(body).paddingBottom) || 0;
	body.style.paddingBottom = `${pad + lack}px`;
	return () => { body.style.paddingBottom = ""; };
}

// 10005 -> "10,005".
function grouped(n) {
	return String(n).replace(/\B(?=(\d{3})+(?!\d))/g, ",");
}

function DisplayUse({ d, on, onChange, first }) {
	const mannequin = d.kind === "mannequin";
	const manual = manualOnly(d);
	const blocked = fillBlocked(d);
	const label = blocked ? "Include when enabled" : manual ? (mannequin ? "Allow Redress" : "Allow Fill now") : "Auto-fill";
	const tip = d.learned ? TIPS.autoFillLearned : blocked ? TIPS.includeWhenEnabled :
		manual ? (mannequin ? TIPS.manualDress : TIPS.manualFill) : mannequin ? TIPS.autoDress : TIPS.autoFill;
	return html`<${ConfirmToggle} label=${label} on=${on} tip=${tip} first=${first} mark=${learnedMark(d)} onChange=${onChange}
		question=${d.learned ? { text: "Forget the learned placement?", note: "Items stay in place. The display will follow its fill rules.", label: "Forget", icon: "forget" } : null} />`;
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
	if (!row || (row.closest(".ask-row") ?? row).contains(e.target) || e.target.closest?.(".dropdown, .grip")) return;
	if (e.target.closest?.(".card-head, .manager-head, [data-drag]") && !e.target.closest("button, input")) return;
	e.preventDefault();
	e.stopPropagation();
	swallowClick = true;
	openConfirm.cancel();
}, true);
window.addEventListener("click", (e) => { if (swallowClick) { swallowClick = false; e.preventDefault(); e.stopPropagation(); } }, true);

// The one confirmation: the verb (red only when something is lost), any other answers, then Cancel, focused. Esc and a
// click outside cancel it; while it is open it takes the keys (scope()). `onCancelClick`: the Cancel button's own answer,
// when it differs from Esc's (a plugin question tells its last button from no answer).
function ConfirmActions({ label, onYes, onCancel, danger = true, more = [], cancelLabel = "Cancel", onCancelClick, icon, tip }) {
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
	return html`<span class="confirm-row" ref=${rowRef}>${label != null ? html`<${Btn} kind=${danger ? "danger framed" : "framed"} icon=${icon ?? answerIcon(label)} tip=${tip} onClick=${onYes}>${label}<//>` : null}
		${more.map((m) => html`<${Btn} kind="framed" icon=${m.icon ?? answerIcon(m.label)} tip=${m.tip} disabled=${m.disabled} onClick=${m.onClick}>${m.label}<//>`)}
		<${Btn} buttonRef=${cancel} first=${true} icon=${answerIcon(cancelLabel)} onClick=${onCancelClick ?? onCancel}>${cancelLabel}<//></span>`;
}

// The verb pressed last (a click, or Enter or its number key, which click it): a question asked right after it, by the
// page (confirmBox) or the plugin (Host::Ask, Sell's), opens in that verb's place.
let lastVerb = null;
window.addEventListener("click", (e) => { const b = e.target.closest?.("button"); if (b) lastVerb = { el: b, at: performance.now() }; }, true);
function recentVerb(ms = 4000) {
	const v = lastVerb;
	return v && v.el.isConnected && performance.now() - v.at < ms ? v.el : null;
}

// A question opens in place, at the verb that asked (docs/PRISMA-UI.md §4.4): that verb's Btn draws it instead of itself
// (InlineAsk). A question with no verb on screen to sit at (no menu open, or its verb gone) keeps its own window (Ask).
function inlineAsk() {
	const ask = store.asks[0];
	if (!ask || ask.alone || ask.windowed || !store.open || !ask.anchor?.isConnected) return null;
	return ask;
}

// While a question or a name edit is open, the rest of its window waits: dimmed, no clicks, no focus (inert), every
// sibling on the way up from it to the window but the window's own head (its drag handle and X). Nothing moves.
function useInert(ref, active = true) {
	const marked = useRef(new Set());
	useLayoutEffect(() => {
		const el = active ? ref.current : null;
		const root = el?.closest(".manager") ?? el?.closest(".card");
		const now = new Set();
		for (let e = el; root && e && e !== root && e.parentElement; e = e.parentElement) {
			for (const s of e.parentElement.children) {
				if (s !== e && !(e.parentElement === root && s.matches(".card-head, .manager-head"))) now.add(s);
			}
		}
		for (const s of marked.current) if (!now.has(s)) undim(s);
		for (const s of now) { s.classList.add("ask-dim"); s.classList.remove("ask-undim"); s.setAttribute("inert", ""); }
		marked.current = now;
	});
	useLayoutEffect(() => () => { for (const s of marked.current) undim(s); marked.current.clear(); }, []);
}
function undim(s) {
	s.classList.remove("ask-dim");
	s.removeAttribute("inert");
	s.classList.add("ask-undim");
	setTimeout(() => s.classList.remove("ask-undim"), 220);
}

// A confirmation in place: the verb's row turns into the short question (muted detail after it) and its answers, Cancel
// focused (ConfirmActions). `takeRow`: the verb sits in a row of others (a card's foot, a line): the row gives itself to
// the question while it is open and fades back after. The question never widens its window (style.css .inline-ask).
function InlineConfirm({ id, text, note, takeRow, ...answers }) {
	const el = useRef(null);
	useInert(el);
	useLayoutEffect(() => {
		const host = takeRow ? el.current?.parentElement : null;
		const cs = host ? getComputedStyle(host) : null;
		// A card's foot stacked as a verb list (Card's `stacked`) gives itself to the question whole, as its one row did.
		const stackedFoot = !!host?.matches(".card-foot.stacked > .foot-verbs");
		if (!cs || (!stackedFoot && !host.matches(".learned-items > .list-row") && (!/flex/.test(cs.display) || !cs.flexDirection.startsWith("row")))) return undefined;
		host.classList.add("ask-host");
		// A card's foot is one row: its Manage home steps aside too, so the question has the foot's whole width.
		const foot = host.matches(".foot-verbs") ? host.parentElement : null;
		foot?.classList.add("ask-host");
		return () => {
			foot?.classList.remove("ask-host");
			foot?.classList.add("ask-back");
			setTimeout(() => foot?.classList.remove("ask-back"), 220);
			host.classList.remove("ask-host");
			host.classList.add("ask-back");
			setTimeout(() => host.classList.remove("ask-back"), 220);
		};
	}, []);
	const own = useRef(0);
	if (!own.current) own.current = ++inlineIds;
	const qid = id ?? `q-${own.current}`;
	return html`<div class="ask-row inline-ask" ref=${el} role="alertdialog" aria-labelledby=${qid} aria-describedby=${note ? qid + "-note" : undefined}>
		<span class="ask-text"><span id=${qid} class="question-line">${text}</span>${note ? html` <span id=${qid + "-note"} class="muted">${note}</span>` : null}</span>
		<${ConfirmActions} ...${answers} /></div>`;
}
let inlineIds = 0;

// A question from store.asks at its verb: the first line is the question, the rest its muted detail; the first button
// the verb, the last Cancel (the plugin's last answer), any others between.
function InlineAsk({ ask }) {
	const [first, ...rest] = String(ask.text ?? "").split("\n");
	const n = ask.buttons.length;
	const answer = (b) => answerAsk(ask, b);
	return html`<${InlineConfirm} id=${`q-${ask.id}`} text=${first} note=${rest.join(" ")} takeRow=${true}
		label=${n > 1 ? ask.buttons[0] : null} icon=${ask.icons?.[0]} tip=${ask.tips?.[0]} danger=${!!ask.danger} onYes=${() => answer(0)}
		more=${ask.buttons.slice(1, -1).map((label, i) => ({ label, icon: ask.icons?.[i + 1], tip: ask.tips?.[i + 1], onClick: () => answer(i + 1) }))}
		cancelLabel=${ask.buttons[n - 1]} onCancelClick=${() => answer(n - 1)} onCancel=${() => answer(null)} />`;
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
	// Everywhere (the manager's search over every tab): a globe, its rim, a meridian and the equator.
	everywhere: html`<circle cx="16" cy="16" r="11" /><path d="M16 5 C10 10 10 22 16 27 C22 22 22 10 16 5 M5 16 H27" />`,
	// Settings (a setting in search results, PRISMA-UI §4.5; "as in Settings"): a gear, eight teeth round a hole. The
	// sliders are `tune`, the player's own filter, and nothing else.
	settings: html`<path d="M13.5 6.8 L14.3 3.6 L17.7 3.6 L18.5 6.8 L20.8 7.8 L23.5 6 L26 8.5 L24.2 11.2 L25.2 13.5 L28.4 14.3 L28.4 17.7 L25.2 18.5 L24.2 20.8 L26 23.5 L23.5 26 L20.8 24.2 L18.5 25.2 L17.7 28.4 L14.3 28.4 L13.5 25.2 L11.3 24.2 L8.5 26 L6 23.5 L7.8 20.8 L6.8 18.5 L3.6 17.7 L3.6 14.3 L6.8 13.5 L7.8 11.2 L6 8.5 L8.5 6 L11.2 7.8 Z" /><circle cx="16" cy="16" r="4" />`,
	// Kind: four different shapes in a grid, one per kind.
	kind: html`<path d="M4 4 H14 V14 H4 Z" /><circle class="fill" cx="23" cy="9" r="5.5" /><path class="fill" d="M9 17 L15.5 28 H2.5 Z" /><path d="M23 17.5 L28.5 23 L23 28.5 L17.5 23 Z" />`,
	// A display's state (the Displays rail and its Status filter, displayState): one ring, its inside says how full.
	// The shape carries it, not the colour. Used: a dot (empty), the lower half (partly filled), solid (full). Not used:
	// the bare ring; Off (turned off on its card): struck through; Can't fill: an exclamation mark. Status, the filter's
	// own icon (and All): an empty, a half and a full ring in a row.
	status: html`<circle cx="5.5" cy="16" r="3.75" /><circle cx="16" cy="16" r="3.75" /><path class="fill" d="M12.25 16 A3.75 3.75 0 0 0 19.75 16 Z" /><circle class="fill" cx="26.5" cy="16" r="4.5" />`,
	full: html`<circle class="fill" cx="16" cy="16" r="10.75" />`,
	partial: html`<circle cx="16" cy="16" r="10" /><path class="fill" d="M6 16 A10 10 0 0 0 26 16 Z" />`,
	empty: html`<circle cx="16" cy="16" r="10" /><circle class="fill" cx="16" cy="16" r="3.5" />`,
	unused: html`<circle cx="16" cy="16" r="10" />`,
	struck: html`<circle cx="16" cy="16" r="10" /><path d="M9 23 L23 9" />`,
	// Learned (placed by hand): the ring with the bookmark Remember uses inside it.
	learned: html`<circle cx="16" cy="16" r="10" /><path d="M12.5 10.5 H19.5 V21.5 L16 18.5 L12.5 21.5 Z" />`,
	blocked: html`<circle cx="16" cy="16" r="10" /><path d="M16 10 V17.5" /><path class="fill" d="M14.75 20.25 H17.25 V22.75 H14.75 Z" />`,
	// Look for displays again: two arrows chasing round a ring (Reset and Restore turn one arrow back).
	refresh: html`<path d="M6.3 18.6 A10 10 0 0 1 23.1 8.9 M23.1 3.9 V8.9 H18.1" /><path d="M25.7 13.4 A10 10 0 0 1 8.9 23.1 M8.9 28.1 V23.1 H13.9" />`,
	// A chip row's add trigger: a plus; while its picker is open, a check (Done) or a cross (Back: nothing saved yet).
	add: html`<path d="M16 7 V25 M7 16 H25" />`,
	done: html`<path d="M7 16.5 L13 22.5 L25 10.5" />`,
	close: html`<path d="M9 9 L23 23 M23 9 L9 23" />`,
	// Verb icons: one per action concept, drawn before the verb's word (Btn `icon`; docs/PRISMA-UI.md §2, verb icons).
	// The container is an open-topped box: an arrow into it deposits, out of it retrieves.
	deposit: html`<path d="M6 15 V27 H26 V15 M6 15 L3 11 M26 15 L29 11" /><path d="M16 4 V20 M11 15 L16 20 L21 15" />`,
	retrieve: html`<path d="M6 15 V27 H26 V15 M6 15 L3 11 M26 15 L29 11" /><path d="M16 21 V5 M11 10 L16 5 L21 10" />`,
	// Sort all: three arrows into a three-bay chest (the press kit's auto_sort.svg).
	sort: html`<path d="M16 3 V9 M8.75 9 H23.25 M8.75 9 V14 M16 9 V14 M23.25 9 V14 M6.5 12 L8.75 14.25 L11 12 M13.75 12 L16 14.25 L18.25 12 M21 12 L23.25 14.25 L25.5 12" /><path d="M5 18 H27 V27 H5 Z M12.5 18 V27 M19.5 18 V27" />`,
	// Restock: a potion with an arrow up out of it (back into your pockets).
	restock: html`<path d="M13 4 H19 M14 4 V9 L8 15 V27 H24 V15 L18 9 V4" /><path d="M16 23.5 V15.5 M12.5 19 L16 15.5 L19.5 19" />`,
	// Open: a chest with its lid up (chest.svg), its lock solid.
	open: html`<path d="M5 17 H27 V27 H5 Z M5 17 L7.5 13.5 H24.5 L27 17" /><path d="M7.5 13.5 L5 4 H27 L24.5 13.5" /><path class="fill" d="M14.5 17 H17.5 V21 H14.5 Z" />`,
	// Rename: a pencil over a line of text.
	rename: html`<path d="M7 25 V20.5 L20 7.5 L24.5 12 L11.5 25 Z M17 10.5 L21.5 15" /><path d="M16 25 H26" />`,
	// Undo (Restore name, Buy back): an arrow turning back.
	undo: html`<path d="M11 7 L6 12 L11 17 M6 12 H19.5 A6.5 6.5 0 0 1 19.5 25 H11" />`,
	// Sell: a septim, a coin with its diamond.
	sell: html`<circle cx="16" cy="16" r="10" /><path d="M16 10 L22 16 L16 22 L10 16 Z" />`,
	// Master: the Dova Stash mark (the logo without its frame; the rail marks the master with the logo too).
	master: html`<path d="M19 7.5 L7 15.5 H25 L13 7.5 M7 15.5 V24.5 H25 V15.5 M13 15.5 V24.5 M19 15.5 V24.5" />`,
	// Manage home: the longhouse with crossed gable horns (any_home.svg).
	home: html`<path d="M5 17 L17 5 M27 17 L15 5 M8 14 V26 M24 14 V26 M4 26 H28 M13.5 26 V19 H18.5 V26" />`,
	// Change (the master, a quota's category): two arrows trading places.
	swap: html`<path d="M5 11 H25 M20 6 L25 11 L20 16 M27 21 H7 M12 16 L7 21 L12 26" />`,
	// Remove: a minus (add's opposite); a cross stays Cancel's.
	remove: html`<path d="M7 16 H25" />`,
	// Forget (what a container learned): the bookmark that remembers, struck through. Not the minus: Remove from setup
	// stands on the same card (the user's rule: two actions never share an icon, docs/DESIGN-RULES.md).
	forget: html`<path d="M9 5 H23 V27 L16 21 L9 27 Z" /><path d="M5 25 L27 7" />`,
	// Clear categories (beside a chip row's +): an eraser on its line, rubbing the row out.
	clear: html`<path d="M17 5 L27 15 L16 26 H10 L5 21 Z M11 11 L21 21" /><path d="M16 26 H28" />`,
	// Turn off, Off: the power sign.
	off: html`<path d="M16 4 V15 M10 7.5 A10 10 0 1 0 22 7.5" />`,
	// A display: an arrow down onto a rack's board fills it, up off it takes down.
	fill: html`<path d="M16 3 V16 M11 11 L16 16 L21 11" /><path d="M4 21 H28 V24 H4 Z M8 21 V19 M24 21 V19" />`,
	takeDown: html`<path d="M16 17 V4 M11 9 L16 4 L21 9" /><path d="M4 21 H28 V24 H4 Z M8 21 V19 M24 21 V19" />`,
	// A mannequin: a hanger dresses it by hand, a cuirass (mannequin.svg's) redresses it, a bookmark remembers its outfit.
	hanger: html`<path d="M13.5 8 A2.5 2.5 0 1 1 16 10.5 V13 L4 21 V23 H28 V21 L16 13" />`,
	dress: html`<path d="M11 6 H21 L26 9 V16 L23 17 L22 14 V26 H10 V14 L9 17 L6 16 V9 Z" /><path d="M13.5 6 L16 9 L18.5 6 M16 9 V26 M10 19 H22" />`,
	remember: html`<path d="M9 5 H23 V27 L16 21 L9 27 Z" />`,
	// Templates: the template page (templates.svg); saving one is an arrow leaving a chest (export.svg).
	template: html`<path d="M8 4 H20 L24 8 V28 H8 Z M20 4 V8 H24" /><path d="M12 13 H20 M12 17 H18 M12 21 H20" />`,
	share: html`<path d="M5 15 V27 H21 V15 M5 15 L3 12 M21 15 L23 12" /><path d="M11 21 L26 6 M18 6 H26 V14" />`,
	// Restore (a backup): the clock turned back; Reset (to defaults, the layout): the same arrow without hands.
	restore: html`<path d="M5.5 16 A10.5 10.5 0 1 0 8.6 8.6 M8.5 3.5 V8.5 H13.5" /><path d="M16 10 V16.5 L20 19" />`,
	reset: html`<path d="M5.5 16 A10.5 10.5 0 1 0 8.6 8.6 M8.5 3.5 V8.5 H13.5" />`,
	// Hide (a template): the eye struck through.
	hide: html`<path d="M3.5 16 Q16 4.5 28.5 16 Q16 27.5 3.5 16 Z" /><circle cx="16" cy="16" r="4" /><path d="M6 26 L26 6" />`,
	// Back: an arrow left.
	back: html`<path d="M6 16 H26 M13 9 L6 16 L13 23" />`,
	// More (Other ways: the card's other choices, one step in): a chevron right, in the verb's icon slot.
	more: html`<path d="M12 7 L21 16 L12 25" />`,
	// Filters (DESIGN §7.3). Three sliders, their knobs solid (a filter of your own, tuned row by row): the category
	// picker's Advanced, in its search field, opens the builder. Not a funnel: that reads as filtering a list's results.
	tune: html`<path d="M4 8 H28 M4 16 H28 M4 24 H28" /><path class="fill" d="M18 4 H22 V12 H18 Z M9 12 H13 V20 H9 Z M20 20 H24 V28 H20 Z" />`,
	// A chest, lid over body: a container, where a custom filter is used (Settings › Custom filters).
	chest: html`<path d="M4 13 H28 V27 H4 Z M6 6 H26 L28 13 H4 Z" /><path d="M14 17 H18 V21 H14 Z" />`,
	// A chain link broken in two, its break marked: a filter taken off one place (Remove from here), the filter kept.
	unlink: html`<path d="M14 10 L18 6 Q22 2 26 6 Q30 10 26 14 L22 18 M18 22 L14 26 Q10 30 6 26 Q2 22 6 18 L10 14" /><path d="M10 4 V8 M4 10 H8 M22 28 V24 M28 22 H24" />`,
	// A tag with its hole: a filter's name.
	tag: html`<path d="M5 5 H15 L27 17 L17 27 L5 15 Z" /><circle cx="10.5" cy="10.5" r="1.5" />`,
	// A pin: what it takes stays pinned here, over what was learned.
	beats: html`<path d="M12 5 H20 L19 13 L23 18 H9 L13 13 Z" /><path d="M16 18 V27" />`,
	// Delete (a filter of your own: it is gone from every home): a bin with its lid.
	trash: html`<path d="M6 9 H26" /><path d="M13 9 V5 H19 V9" /><path d="M9 9 L10.5 27 H21.5 L23 9" />`,
	// States, for toasts only (never on a verb): a warning (a failure, a warning) is the mark in a triangle; a hint the
	// letter i in a ring.
	warn: html`<path d="M16 4.5 L28.5 26.5 H3.5 Z" /><path d="M16 12 V18.5" /><path class="fill" d="M15 21 H17 V23 H15 Z" />`,
	info: html`<circle cx="16" cy="16" r="11.5" /><path d="M16 14 V22.5" /><path class="fill" d="M15 9 H17 V11 H15 Z" />`,
};

// A toast's icon (§4.3): the warning mark for a failure, else the verb's icon the plugin named, the info mark when none.
function toastIcon(t) {
	return t.failed ? "warn" : UI_ICONS[t.icon] ? t.icon : "info";
}

// The icon of a question's answer the plugin or confirmBox names only by its word (Host::Ask, ConfirmActions).
const ANSWER_ICONS = { Yes: "done", No: "close", Cancel: "close", Sell: "sell", "Look inside": "open", "Turn off": "off",
	"Clear categories": "clear", "Remove from setup": "remove", Forget: "forget", "Clear all": "clear", "Remove area": "remove",
	Remove: "remove", Clear: "clear", "Empty to master": "deposit", "Reset setup": "reset", "Reset settings": "reset", Delete: "trash" };
function answerIcon(label) {
	return ANSWER_ICONS[label] ?? (/^Look inside /.test(label ?? "") ? "open" : /^Forget /.test(label ?? "") ? "forget" : undefined);
}

function UiIcon({ name }) {
	return html`<svg class=${"ui-icon" + (STATE_MARKS.has(name) ? " mark-" + name : "")} viewBox="0 0 32 32" aria-hidden="true">${UI_ICONS[name]}</svg>`;
}

// The add trigger at the end of a chip row: an icon named by its tooltip ("Add category"); open, it is the picker's
// exit, its icon and name following `exit` ("Done", or "Cancel" before anything is saved).
function AddTrigger({ label, exit = "Done", expanded, buttonRef, onClick }) {
	const name = expanded ? exit : label;
	return html`<${Btn} buttonRef=${buttonRef} kind="category-trigger" expanded=${expanded} ariaLabel=${name} tip=${name} onClick=${onClick}>
		<${UiIcon} name=${!expanded ? "add" : exit === "Cancel" ? "close" : "done"} /><//>`;
}

// Back (the user's rule, 2026-12-10: "when moving from one sub menu to another, it makes sense to then have a back
// button"): only on a view that took the place of the one before it, at the right end of its head line (the title row,
// a heading, the filter builder's name), the arrow and the word. Its tip names where it goes. It does what Esc and
// gamepad B do there: the view before comes back as it was left, focus on what opened this one.
function BackBtn({ to, onClick, buttonRef, kind = "" }) {
	return html`<${Btn} kind=${("back " + kind).trim()} buttonRef=${buttonRef} icon="back" tip=${`Back to ${to} · Esc`} onClick=${onClick}>Back<//>`;
}

// An icon button (the button set's icon kind): the icon alone, square, named by its tooltip. `on`: a switch, in the accent
// while on.
function IconBtn({ icon, label, tip, onClick, cls = "", on, buttonRef, disabled }) {
	return html`<button ref=${buttonRef} class=${"btn icon " + cls + (on ? " on" : "")} aria-label=${label} data-tip=${tip ?? label}
		aria-pressed=${on == null ? undefined : !!on} disabled=${disabled} onClick=${onClick}><${UiIcon} name=${icon} /></button>`;
}

// A search field reads as its magnifying glass, not as words; what it searches is its name and its tooltip. A list's
// filters sit in the same field as icon buttons at its right end (one line for the whole head); `action`, more icon
// buttons there (the category picker's Advanced and its Done).
function SearchBox({ value, onInput, label, inputRef, cls = "search", filters, action }) {
	const shown = filters?.filter(Boolean) ?? [];
	const actions = [].concat(action ?? []).flat().filter(Boolean);
	const n = shown.length + actions.length;
	return html`<div class="search-box" style=${n ? `--filters: ${n}` : ""}><label data-tip=${label}><${UiIcon} name="search" /><input ref=${inputRef} class=${cls} value=${value} aria-label=${label}
		onInput=${(e) => onInput(e.target.value)} /></label>${n ? html`<div class="search-filters">${shown.map((x) => html`<${FilterMenu} key=${x.label} section=${x} />`)}${actions}</div>` : null}</div>`;
}

// A picker's exit where the picker has a search field: Done (a check), or Cancel (a cross) while nothing is saved yet, at
// the field's right end beside its Advanced, so it never stands alone on a line of its own. A picker is the first step
// from its card, so its way out is never Back (BackBtn).
// With a draft (Categories) the check is Apply, lit (`apply`), and Discard changes (a cross) comes in before it.
function PickerExit({ label, buttonRef, onClick, apply }) {
	const back = label === "Cancel" || label === DISCARD;
	return html`<button key="exit" ref=${buttonRef} class=${"search-filter picker-exit" + (back ? " discard" : " commit") + (apply ? " apply" : "")}
		aria-label=${apply ? APPLY : label} data-tip=${apply ? `${APPLY} · Ctrl+Enter` : `${label} · Esc`} onClick=${onClick}>
		<${UiIcon} name=${back ? "close" : "done"} /></button>`;
}

// One filter in a search field: its icon opens its choices, each with a box, its icon and its count. Several can be
// chosen (`x.value` lists them; none is All, and All clears the others); the list stays open while choosing, Esc or a
// click away closes it. The button shows the one chosen choice's own icon, or its own icon for several, in the accent
// while not All; its tooltip names the choices. The empty list's Clear resets them.
function FilterMenu({ section: x }) {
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
	const chosen = x.options.filter((o) => o.value !== "all" && x.value.includes(o.value));
	const on = chosen.length > 0;
	const tip = on ? `${x.label}: ${chosen.map((o) => o.label).join(", ")}` : x.label;
	const iconed = x.options.some((o) => o.icon || o.uiIcon);
	const one = chosen.length === 1 ? chosen[0] : null;
	const art = one?.uiIcon ? html`<${UiIcon} name=${one.uiIcon} />`
		: one?.icon && KIND_ICONS[one.icon] ? html`<svg class="ui-icon" viewBox="0 0 32 32" aria-hidden="true">${KIND_ICONS[one.icon]}</svg>` : html`<${UiIcon} name=${x.icon} />`;
	const isOn = (o) => (o.value === "all" ? !on : chosen.includes(o));
	const toggle = (o) => x.onChange(o.value === "all" ? [] : isOn(o) ? chosen.filter((c) => c !== o).map((c) => c.value) : [...chosen.map((c) => c.value), o.value]);
	return html`<button ref=${trigger} class=${"search-filter" + (on ? " on" : "")} aria-haspopup="listbox" aria-expanded=${open} aria-label=${tip} data-tip=${on ? tip : x.tip ?? tip}
			onClick=${() => setOpen(!open)}>${art}</button>
		${open ? html`<div class="dropdown-list filter-list" role="listbox" aria-multiselectable="true" aria-label=${x.label} ref=${list}>${x.options.map((o) => html`<button key=${String(o.value)} role="option"
				aria-selected=${isOn(o)} disabled=${o.disabled && !isOn(o)} class=${isOn(o) ? "on" : ""} data-tip=${o.tip} onClick=${() => { if (!(o.value === "all" && !on)) toggle(o); }}>
				<span class=${"box" + (isOn(o) ? " on" : "")} aria-hidden="true"></span>${o.icon ? html`<${KindIcon} kind=${o.icon} />` : o.uiIcon ? html`<span class="kind-tile" aria-hidden="true"><${UiIcon} name=${o.uiIcon} /></span>` : iconed ? html`<span class="kind-tile blank" aria-hidden="true"></span>` : null}<span class="grow">${o.label}</span>${o.count != null ? html`<span class="muted num">${grouped(o.count)}</span>` : null}</button>`)}</div>` : null}`;
}

function Search({ value, onInput, placeholder, action }) {
	const ref = useRef(null);
	useLayoutEffect(() => ref.current?.focus(), []);
	return html`<${SearchBox} inputRef=${ref} value=${value} label=${placeholder} onInput=${onInput} action=${action} />`;
}

// ---- Filters (DESIGN §7.3) ------------------------------------------------------------------------------------

// The player's own categories, "user.<slug>": in the tree under the group they name (Books > Journals), else under
// "Filters"; made and changed behind Advanced (the sliders) in the category picker's search field. `spec` is the builder's form
// of one (none: a filter written by hand that the builder can't show).
const isFilterId = (id) => /^user\./i.test(id ?? "");
function filterOf(id) {
	return isFilterId(id) ? store.home?.filters?.find((f) => f.id === id) ?? null : null;
}
// Where a filter is used (DESIGN §7.3, core FilterUsage): the plugin's [{kind, name, home, here, ref}], worked out afresh
// from every home's setup and the keep rules for every home. A filter is an object: taking it off one place never
// deletes it, and it can be deleted only once nothing uses it.
const filterUses = (id) => filterOf(id)?.uses ?? [];
const USE_WORDS = { container: "Container", sell: "Sell chest", display: "Display" };
// A place as one name: this home's container or display by the name the page shows it by; another home's with that home.
function useName(u) {
	if (u.kind === "everyHome") return "Every home's keep rules";
	if (u.kind === "keep") return `${u.home} keep rules`;
	if (u.kind === "file") return `${u.home} setup file`;
	const row = u.here && u.ref ? store.home?.containers?.find((c) => refKey(c.ref) === refKey(u.ref)) : null;
	const name = row?.label || u.name || USE_WORDS[u.kind] || "Container";
	return u.here ? name : `${name} in ${u.home}`;
}
const placesText = (n) => `${grouped(n)} ${n === 1 ? "place" : "places"}`;
// "Notes chest, Book Shelf 12, Whitepeak keep rules": four at most, then "and 3 more".
function useNames(uses) {
	const names = uses.map(useName);
	return names.length > 4 ? `${names.slice(0, 3).join(", ")} and ${grouped(names.length - 3)} more` : names.join(", ");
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
// `text`: typed, and a comma lists several ("journal, diary": any of them; with "excludes", none of them). `multi`: picked
// from a list, several held the same way ("books.notes, misc.gems"). Category (a shipped category and what lies below it)
// comes first; "Record type" is the game's record (Book, Misc item), kept for filters made with it.
const FILTER_FIELDS = [
	{ value: "category", label: "Category", multi: true },
	{ value: "name", label: "Name", text: true, ops: [{ value: "is", label: "contains" }, { value: "not", label: "excludes" }] },
	{ value: "keyword", label: "Keyword", text: true },
	{ value: "plugin", label: "Plugin", text: true },
	{ value: "enchanted", label: "Enchanted", choices: [{ value: "true", label: "Yes" }, { value: "false", label: "No" }] },
	{ value: "weaponType", label: "Weapon type", choices: [{ value: "OneHandSword", label: "Sword" }, { value: "OneHandDagger", label: "Dagger" },
		{ value: "OneHandAxe", label: "War axe" }, { value: "OneHandMace", label: "Mace" }, { value: "TwoHandSword", label: "Greatsword" },
		{ value: "TwoHandAxe", label: "Battleaxe or warhammer" }, { value: "Bow", label: "Bow" }, { value: "Crossbow", label: "Crossbow" },
		{ value: "Staff", label: "Staff" }, { value: "HandToHand", label: "Hand to hand" }] },
	{ value: "armorType", label: "Armor type", choices: [{ value: "Light", label: "Light" }, { value: "Heavy", label: "Heavy" }, { value: "Clothing", label: "Clothing" }] },
	{ value: "type", label: "Record type", choices: FILTER_TYPES },
];
const filterField = (f) => FILTER_FIELDS.find((x) => x.value === f) ?? FILTER_FIELDS[0];
const listedField = (f) => !!(filterField(f).text || filterField(f).multi);  // a comma in its value lists several
const listValues = (v) => String(v ?? "").split(",").map((x) => x.trim()).filter(Boolean);
const MATCH_OPTIONS = [{ value: "all", label: "All" }, { value: "any", label: "Any" }];
const FILTER_TIPS = {
	open: "Your own filter: by category, name, keyword or plugin",
	name: "Filter name",
	values: "Several: separate with commas",
	match: "All conditions, or any one of them",
	add: "Add condition",
	beats: "Beats learned: what it takes comes here even when another container learned it",
	remove: "Remove condition",
	del: "Delete filter",
	here: "Take it off this one only: the filter stays, everywhere else keeps it",
	category: "Category, with what lies below it",
};

// The categories a new filter starts from: only unapplied ticks from the picker (a group as the group, "books.*" as
// Books). Never Everything or a filter (a filter tests shipped categories only). Blank when none.
function seedCategories(patterns) {
	return [...new Set((patterns ?? []).filter((p) => p !== "*" && !isFilterId(p)).map((p) => p.replace(/\.\*$/, "")))];
}

// The builder's draft: one list of rows, All or Any, a text row's commas standing for several values. `extra`: the
// groups of a saved filter that don't fold into that (written by hand), kept and shown as they are. `seeded`: the
// categories a new one took from the picker's ticks (Save puts the filter in their place, Categories' apply).
function newDraft(patterns) {
	const seeded = seedCategories(patterns);
	return { id: "", name: "", overLearned: false, any: false, seeded,
		rows: [{ field: "category", op: "is", value: seeded.join(", ") }, { field: "name", op: "is", value: "" }], extra: [] };
}
function draftOf(spec) {
	const [first = { any: false, conditions: [] }, ...rest] = spec.groups;
	const any = !!first.any;
	const rows = [];
	// Rows of one text field that one comma row says: positive ones under Any, negative ones under All.
	const merges = (c) => listedField(c.field) && (any ? c.op === "is" : c.op === "not");
	for (const c of first.conditions) {
		const same = merges(c) && rows.find((r) => r.field === c.field && r.op === c.op);
		if (same) same.value += ", " + c.value; else rows.push({ ...c });
	}
	const extra = [];
	for (const g of rest) {
		const c0 = g.conditions[0];
		if (!any && g.any && c0 && listedField(c0.field) && g.conditions.every((c) => c.field === c0.field && c.op === "is")) {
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
		const values = listedField(r.field) ? listValues(r.value) : [String(r.value ?? "").trim()].filter(Boolean);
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
// `ref`: the container the filter is for: the answer then carries the backtest (FilterPreviewList).
function useFilterPreview(spec, ref) {
	const from = useRef(filterPreviewSeq);
	const key = JSON.stringify([spec.groups, spec.overLearned]);
	useEffect(() => {
		if (!spec.groups.length) return undefined;
		const timer = setTimeout(() => act("previewFilter", { filter: spec, seq: ++filterPreviewSeq, ...(ref ? { ref } : {}) }), 250);
		return () => clearTimeout(timer);
	}, [key]);
	const p = store.filterPreview;
	return spec.groups.length && p && p.seq > from.current ? p : null;
}

// The backtest under the builder's name: what Sort all and Deposit would bring to this container with the filter bound
// here, one line per stack (its inventory icon, name, count, where it is), and muted what stays where it is (a learned or
// hand-set route beats the filter), why in its tooltip. Scrolls past eight lines; the plugin sends the first 50.
function FilterPreviewList({ preview, pinned }) {
	const urls = (preview.icons ?? []).map((svg) => "data:image/svg+xml," + encodeURIComponent(svg));
	const lines = preview.lines ?? [];
	const tipOf = (l) => (l.comes ? undefined : l.why + (l.beats && !pinned ? " · Beats learned brings it" : ""));
	return html`<div class="filter-preview" role="list" aria-label="What would move here">
		${!lines.length ? html`<div class="filter-preview-empty muted">Nothing would move</div>` : null}
		${lines.map((l, i) => html`<div key=${i} role="listitem" class=${"filter-preview-line" + (l.comes ? "" : " stays")} data-tip=${tipOf(l)}>
			<span class="icon-slot" aria-hidden="true">${l.icon >= 0 && urls[l.icon] ? html`<img src=${urls[l.icon]} alt="" />` : null}</span>
			<span class="grow name">${l.name}</span><span class="num">${grouped(l.count)}</span>
			<span class="muted from">${l.comes ? (l.from ? `from ${l.from}` : "from you") : l.beats && !pinned ? html`<${UiIcon} name="beats" />` : "stays"}</span></div>`)}
		${preview.more ? html`<div class="filter-preview-more muted">and ${grouped(preview.more)} more</div>` : null}</div>`;
}

// A Category row's value: the shipped tree (never the filters), collapsed by default with live search like CategoryPicker;
// several can be ticked and the list stays open while ticking. The trigger names them. Esc or a click away closes it.
function CategoryValue({ value, onChange, flagged }) {
	const [open, setOpen] = useState(false);
	const [query, setQuery] = useState("");
	const [folds, toggleOne, resetFolds] = useFolds();
	const toggleFold = foldOne(folds, toggleOne);
	const trigger = useRef(null);
	const list = useRef(null);
	const close = () => { setOpen(false); focusAfterRender(trigger); };
	useLayer(open, close);
	useEffect(() => { if (!open) { setQuery(""); resetFolds(); } }, [open]);
	useLayoutEffect(() => roomFor(open && list.current), [open, folds, query]);
	useEffect(() => {
		if (!open) return undefined;
		const away = (e) => { if (!list.current?.contains(e.target) && !trigger.current?.contains(e.target)) setOpen(false); };
		window.addEventListener("mousedown", away, true);
		return () => window.removeEventListener("mousedown", away, true);
	}, [open]);
	const tree = categoryTree();
	const chosen = listValues(value);
	const skip = (n) => isFilterId(n.id) || n.id === "user";
	const kidsOf = (id) => (tree?.byId.get(id)?.children ?? []).map((i) => tree.nodes[i]).filter((k) => !skip(k));
	const stateOf = (r) => chosen.includes(r.id) ? "on"
		: chosen.some((id) => r.id.startsWith(id + ".")) ? "part"
		: r.group && chosen.some((id) => id.startsWith(r.id + ".")) ? "some" : "";
	const q = query.trim().toLowerCase();
	let rows = open && tree ? categoryRows(tree, query, false, folds, skip) : [];
	const hits = q ? rows.filter((r) => r.match !== false) : [];
	if (hits.length === 1 && stateOf(hits[0]) !== "part") rows = [{ ...hits[0], depth: 0, flat: true }];
	const focusOn = (id) => {
		if (document.activeElement?.matches?.(".category-value input.search")) return;
		requestAnimationFrame(() => list.current?.querySelector(`.opt[data-id="${CSS.escape(id)}"]`)?.focus());
	};
	const commit = (next, focusId) => {
		onChange([...new Set(next)].join(", "));
		if (focusId) focusOn(focusId);
	};
	const exclude = (wide, tid) => {
		const adds = [];
		for (let node = tree?.byId.get(wide); node && node.id !== tid;) {
			const kids = kidsOf(node.id);
			const next = kids.find((k) => tid === k.id || tid.startsWith(k.id + "."));
			if (!next) return;
			for (const k of kids) if (k !== next) adds.push(k.id);
			node = next;
		}
		commit([...chosen.filter((x) => x !== wide && x !== tid && !x.startsWith(tid + ".")), ...adds], tid);
	};
	const include = (r) => {
		const next = [...chosen.filter((x) => !x.startsWith(r.id + ".")), r.id];
		const parentId = r.id.includes(".") ? r.id.slice(0, r.id.lastIndexOf(".")) : null;
		const siblings = parentId ? kidsOf(parentId) : [];
		if (parentId && siblings.length && siblings.every((k) => next.includes(k.id))) {
			commit([...next.filter((x) => !x.startsWith(parentId + ".")), parentId], parentId);
			return;
		}
		commit(next, r.id);
	};
	const toggle = (r) => {
		const st = stateOf(r);
		if (st === "part") {
			const wide = chosen.filter((id) => r.id.startsWith(id + ".")).sort((a, b) => a.length - b.length)[0];
			if (wide) exclude(wide, r.id);
		} else if (st === "on") {
			commit(chosen.filter((x) => x !== r.id), r.id);
		} else {
			include(r);
		}
	};
	const quietDot = (r) => !q && r.depth > 0 && !iconOf(r.id) && markOf(r.id) === markOf(r.id.split(".")[0]);
	const names = chosen.map((id) => tree?.byId.get(id)?.name ?? id).join(", ");
	return html`<div class="dropdown category-value">
		<button ref=${trigger} class=${"dropdown-trigger" + (flagged ? " flagged" : "")} aria-haspopup="listbox" aria-expanded=${open} aria-label="Category" data-tip=${names ? `Includes subcategories of ${names}` : FILTER_TIPS.category}
			onClick=${() => setOpen(!open)}><span class="grow">${names || html`<span class="muted">Choose</span>`}</span><span class="chevron" aria-hidden="true"></span></button>
		${open ? html`<div class="dropdown-list filter-list" role="group" aria-label="Category" ref=${list}>
			<${Search} value=${query} onInput=${setQuery} placeholder="Category" />
			<div class="options">${rows.map((r) => {
				const st = stateOf(r);
				if (r.match === false && st !== "on" && st !== "part") return html`<${TreeRow} key=${r.id} row=${r} searching=${true} inline=${true}><div class="opt path">${r.name}</div><//>`;
				if (q && r.match === false) return html`<${TreeRow} key=${r.id} row=${r} searching=${true} inline=${true}><div class="opt covered-row">
					<${Mark} p=${r.id} /><span class="name">${r.name}<span class="muted"> · chosen</span></span></div><//>`;
				const checked = st === "on" || st === "part";
				return html`<${TreeRow} key=${r.id} row=${r} toggle=${toggleFold} searching=${!!q} inline=${r.flat || !!q}><button class="opt" role="checkbox" data-id=${r.id}
					aria-checked=${st === "some" ? "mixed" : checked} onClick=${() => toggle(r)}>
					<span class=${"box " + (checked ? "on" : st)} aria-hidden="true"></span><${Mark} p=${r.id} quiet=${quietDot(r)} />
					<span class="name">${r.name}</span></button><//>`;
			})}${!rows.length ? html`<div class="picker-empty muted">No matching categories</div>` : null}</div></div>` : null}</div>`;
}

// One condition as a phrase: field and operator as quiet words, the value in its box, a minus to take it out. Four grid cells.
// `flagged`: its value is what keeps Save from running (useBlocked).
function FilterRow({ c, onChange, onRemove, flagged }) {
	const f = filterField(c.field);
	const setField = (field) => {
		const next = filterField(field);
		onChange({ field, op: "is", value: next.text ? (f.text ? c.value : "") : next.multi ? "" : field === "type" ? "BOOK" : next.choices[0].value });
	};
	return html`<div class="filter-field"><${Dropdown} label="Field" shown=${false} value=${c.field} options=${FILTER_FIELDS} onChange=${setField} /></div>
		<div class="filter-op"><${Dropdown} label="Operator" shown=${false} value=${c.op} options=${f.ops ?? IS_OPS} onChange=${(op) => onChange({ op })} /></div>
		<div class="filter-value">${f.text ? html`<input class=${"field" + (flagged ? " flagged" : "")} value=${c.value} aria-label=${f.label} data-tip=${FILTER_TIPS.values} onInput=${(e) => onChange({ value: e.target.value })} />`
			: f.multi ? html`<${CategoryValue} value=${c.value} flagged=${flagged} onChange=${(value) => onChange({ value })} />`
			: html`<${Dropdown} label=${f.label} shown=${false} value=${c.value} options=${f.choices} onChange=${(value) => onChange({ value })} />`}</div>
		<${IconBtn} cls="filter-x" icon="remove" label=${`${FILTER_TIPS.remove}: ${f.label}`} tip=${FILTER_TIPS.remove} onClick=${onRemove} />`;
}

// Advanced (the sliders) in the picker's search field: opens the builder in place of the tree (the builder's Back
// closes it again).
function FilterToggle({ open, onClick, buttonRef }) {
	return html`<button ref=${buttonRef} class=${"search-filter" + (open ? " on" : "")} aria-expanded=${open} aria-label=${open ? "Back to categories" : "Advanced"}
		data-tip=${open ? "Back to categories · Esc" : FILTER_TIPS.open} onClick=${onClick}><${UiIcon} name="tune" /></button>`;
}

// The builder (DESIGN §7.3): the name where the search was, the conditions, one line of controls under them, on the
// rows' own columns (+ under the fields, All / Any under the operators, the rest under the values).
// `id`: the filter changed, else a new one for this container (`filterRef`).
// `kept`: the picker's {id: draft}: Back (or Esc) to the tree keeps the edits made here, and Advanced (or the same
// filter's pencil) brings them back, so leaving loses nothing and asks nothing; closing the picker drops them.
// `here`: the container or display (its ref) the builder was opened from, for Remove from here; `inSettings`: opened under
// its row in Settings › Custom filters, a first step with no Back (Esc or its row closes it), where the uses are listed.
function FilterBuilder({ id, patterns, filterRef, enableStorage, onClose, onDone, kept, here, inSettings }) {
	const saved = id ? filterOf(id) : null;
	const [draft, setDraft] = useState(() => kept?.[id ?? ""] ?? (saved?.spec ? draftOf(saved.spec) : newDraft(patterns)));
	const first = useRef(draft);
	useEffect(() => { if (kept && draft !== first.current) kept[id ?? ""] = draft; }, [draft]);
	// Its Esc layer goes on after the picker's, also when a chip opens the two at once (a child's effects run first).
	const [ready, setReady] = useState(false);
	useEffect(() => setReady(true), []);
	useLayer(ready, onClose);
	const box = useRef(null);
	const nameField = useRef(null);
	// Both a saved card width and a narrow manager pane can leave too little room for four columns.
	useLayoutEffect(() => {
		const el = box.current;
		el.classList.toggle("compact", el.clientWidth < 23 * rootRem());
	}, [store.layout]);
	// Seeded from the picker's ticks: straight into the blank Name row (what narrows them); else the filter's name.
	useLayoutEffect(() => {
		const value = draft.seeded?.length ? box.current?.querySelectorAll(".filter-value")[1]?.querySelector("input") : null;
		(value ?? nameField.current)?.focus();
	}, []);
	const spec = filterSpec(draft);
	const preview = useFilterPreview(spec, filterRef ?? null);
	// The count unfolds what Sort all and Deposit would do with the filter bound here (the backtest), folded at first.
	const [showing, setShowing] = useState(false);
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
	// What keeps Save from running, first thing first. Empty value rows are left out on save (the blank Name row a new
	// filter opens with), so one only stops it when no condition is left.
	const clash = spec.name && (store.home?.filters ?? []).find((f) => f.id !== saved?.id && f.name.trim().toLowerCase() === spec.name.toLowerCase());
	const emptyRow = Math.max(0, draft.rows.findIndex((r) => !String(r.value ?? "").trim()));
	const toName = () => nameField.current?.focus();
	const reason = problem === "broken" ? { key: "file", text: "Restore Filters.json first", focus: () => box.current?.querySelector(".filter-problem .btn")?.focus() }
		: !spec.name ? { key: "name", text: "Name the filter first", focus: toName }
		: clash ? { key: "name", text: `A filter named ${clash.name} already exists`, focus: toName }
		: !spec.groups.length ? (draft.rows.length ? { key: "row", row: emptyRow, text: "Fill in the empty value", focus: () => focusRow(emptyRow, "row") }
			: { key: "add", text: "Add a condition", focus: () => focusRow(0, "add") })
		: null;
	const [flag, stop] = useBlocked(reason);
	const save = () => {
		if (stop()) return;
		// A new filter can be the first and only routing rule. Commit pending Storage with its binding, after Save succeeds.
		act("saveFilter", saved ? { filter: spec } : { filter: { ...spec, id: "" }, ref: filterRef, enableStorage });
		// A new filter takes the place of the ticks it was seeded from (not yet applied): the container takes it, not them.
		// `made`: its name, for a picker that adds it itself once it is saved (SelectorPicker's keep rules).
		onDone(undefined, saved ? [] : draft.seeded ?? [], saved ? null : spec.name);
	};
	// The bin asks in place of the builder's last line (its bin, Save); the conditions above stay as they are, dimmed. A
	// filter in use is not deleted (DESIGN §7.3): the line says where it is used, and offers Remove from here when the
	// builder came from one of those places. Delete is asked only from the bin, once nothing uses it: taking the last use
	// off here closes the line, so a second click on Remove from here never lands on Delete.
	const [deleting, setDeleting] = useState(false);
	const delButton = useRef(null);
	const del = () => setDeleting(true);
	const uses = saved ? filterUses(saved.id) : [];
	const hereUse = here ? uses.find((u) => u.here && u.ref && refKey(u.ref) === refKey(here)) : null;
	const stopAsking = () => { setDeleting(false); focusAfterRender(delButton); };
	const delAsk = !deleting || !saved ? null : uses.length
		? html`<${InlineConfirm} key="used" text=${`Used in ${placesText(uses.length)}`} note=${inSettings ? "Take it off each first." : useNames(uses)}
			label=${hereUse ? "Remove from here" : null} icon="unlink" tip=${FILTER_TIPS.here} danger=${false}
			onYes=${() => { act("removeFilterUse", { ref: here, id: saved.id }); if (uses.length === 1) stopAsking(); }} onCancel=${stopAsking} />`
		: html`<${InlineConfirm} key="unused" text=${`Delete ${saved.name}?`} note="Nothing uses it." label="Delete" icon="trash"
			onYes=${() => { setDeleting(false); act("deleteFilter", { id: saved.id }); onDone(saved.id); }} onCancel=${stopAsking} />`;
	const delTip = uses.length ? `Used in ${placesText(uses.length)}: delete it once nothing uses it` : FILTER_TIPS.del;
	const items = preview?.items ?? 0;
	const extraRows = (gi, g) => g.conditions.map((c, ci) => html`<${FilterRow} key=${`${gi}-${ci}`} c=${c}
		onChange=${(patch) => setDraft((d) => ({ ...d, extra: d.extra.map((x, k) => (k !== gi ? x : { ...x, conditions: x.conditions.map((y, l) => (l === ci ? { ...y, ...patch } : y)) })) }))}
		onRemove=${() => setDraft((d) => ({ ...d, extra: d.extra.map((x, k) => (k !== gi ? x : { ...x, conditions: x.conditions.filter((_, l) => l !== ci) })).filter((x) => x.conditions.length) }))} />`);
	return html`<div class="filter-builder" ref=${box} onKeyDown=${(e) => { if (e.target.tagName === "INPUT" && e.key === "Enter" && !e.repeat && !e.target.closest(".category-value")) save(); }}>
		<div class="line builder-head"><div class="search-box"><label class=${flag?.key === "name" ? "flagged" : ""} data-tip=${FILTER_TIPS.name}><${UiIcon} name="tag" /><input ref=${nameField} class="search" value=${draft.name} aria-label=${FILTER_TIPS.name} placeholder="Name"
			onInput=${(e) => { const name = e.target.value; setDraft((d) => ({ ...d, name })); }} />
			${preview ? (preview.lines ? html`<button class="filter-count num" aria-expanded=${showing} data-tip=${showing ? "Hide what would move" : "What would move here"}
				onClick=${(e) => { e.preventDefault(); setShowing(!showing); }}>${grouped(items)} ${items === 1 ? "item" : "items"}<span class="chevron" aria-hidden="true"></span></button>`
				: html`<span class="filter-count num" data-tip=${preview.names?.length ? preview.names.join(", ") + (items > preview.names.length ? ", ..." : "") : undefined}>${grouped(items)} ${items === 1 ? "item" : "items"}</span>`) : null}</label></div>${inSettings ? null : html`<${BackBtn} to="categories" onClick=${onClose} />`}</div>
		${flag?.key === "name" ? html`<${FlagReason} flag=${flag} cls="under-search" />` : null}
		${problem ? html`<div class="line filter-problem"><span class="reason err grow">${problem === "broken" ? "Filters.json can't be read" : "Filters.json is missing"}</span>
			${backup ? html`<${Btn} tip=${`Copy of ${backup}`} icon="restore" onClick=${() => act("restoreFilters")}>Restore<//>` : null}</div>` : null}
		${showing && preview?.lines ? html`<${FilterPreviewList} preview=${preview} pinned=${draft.overLearned} />` : null}
		<div class="filter-rows">${draft.rows.map((c, i) => html`<${FilterRow} key=${i} c=${c} flagged=${flag?.key === "row" && flag.row === i} onChange=${(patch) => setRows((rows) => rows.map((r, j) => (j === i ? { ...r, ...patch } : r)))}
			onRemove=${() => remove(i)} />${flag?.key === "row" && flag.row === i ? html`<${FlagReason} key=${"flag" + i} flag=${flag} />` : null}`)}
			${draft.extra.map((g, gi) => html`<div key=${"sep" + gi} class="filter-sep" data-tip=${g.any ? "And any of" : "And all of"}></div>${extraRows(gi, g)}`)}
			<div key="add" class="filter-add-cell"><${IconBtn} cls="filter-add" icon="add" label=${FILTER_TIPS.add} onClick=${add} /></div>
			<div key="match" class="filter-match">${draft.rows.length > 1 ? html`<${Dropdown} label="Match" shown=${false} tip=${FILTER_TIPS.match} value=${draft.any ? "any" : "all"} options=${MATCH_OPTIONS}
				onChange=${(v) => setDraft((d) => ({ ...d, any: v === "any" }))} />` : null}</div>
			<div key="foot" class="filter-foot">${delAsk ?? html`
			<${IconBtn} cls="filter-beats" icon="beats" label="Beats learned" tip=${FILTER_TIPS.beats} on=${draft.overLearned}
				onClick=${() => setDraft((d) => ({ ...d, overLearned: !d.overLearned }))} />
			<span class="grow"></span>
			${saved ? html`<${IconBtn} buttonRef=${delButton} cls=${"filter-delete" + (uses.length ? " in-use" : "")} icon="trash" label=${FILTER_TIPS.del} tip=${delTip} onClick=${del} />` : null}
			${flag && flag.key !== "name" && flag.key !== "row" ? html`<${FlagReason} flag=${flag} cls="in-foot" />` : null}
			<${Btn} kind="primary" icon="done" blocked=${reason?.text} onClick=${save}>Save<//>`}</div></div></div>`;
}

// The category tree with checks: roots as "<root>.*", children by id, "*" first.
// `focus`: a chip's pencil opened it on this category (its pattern): the groups above it unfold, it takes the focus.
function CategoryPicker({ patterns, seed, onToggle, onClose, onCommit, everything = true, learnedBy, filterRef, enableStorage, edit, exit, focus }) {
	const [query, setQuery] = useState("");
	const [open, toggleOne] = useFolds(focus ? focus.replace(/\.\*$/, "").split(".").slice(0, -1).map((_, i, parts) => parts.slice(0, i + 1).join(".")) : undefined);
	const toggle = foldOne(open, toggleOne);
	// The Advanced builder in place of the tree: {id} of the filter changed, {id: null} for a new one.
	const [advanced, setAdvanced] = useState(() => (filterRef && edit ? { id: edit } : null));
	const advancedButton = useRef(null);
	// The builder's Back (Esc, B) brings the tree back as it was left: search, folds, ticks, scroll; focus on what opened
	// it (Advanced, else that filter's pencil). Its edits wait in `kept` for the next Advanced.
	const kept = useRef({});
	const treeAt = useRef(0);
	const openAdvanced = (to, from) => { treeAt.current = box.current?.querySelector(".options")?.scrollTop ?? 0; setAdvanced({ ...to, from }); };
	const closeAdvanced = () => {
		const from = advanced?.from;
		setAdvanced(null);
		requestAnimationFrame(() => ((from ? box.current?.querySelector(`.row-edit[data-filter="${CSS.escape(from)}"]`) : null) ?? advancedButton.current)?.focus());
	};
	useLayoutEffect(() => { const list = !advanced && box.current?.querySelector(".options"); if (list) list.scrollTop = treeAt.current; }, [advanced]);
	// The exit (Done) sits in the search field, so it goes while the builder shows: it would close the picker past an
	// unsaved filter.
	useLayer(true, onClose);
	const only = useRef(null);
	const box = useRef(null);
	const all = everything && patterns.includes("*");
	useLayoutEffect(() => { if (all) only.current?.focus(); }, [all]);
	useLayoutEffect(() => {
		const id = focus?.replace(/\.\*$/, "");
		const row = focus && !advanced ? [focus, id + ".*", id].map((p) => box.current?.querySelector(`.opt[data-pattern="${p}"]`)).find(Boolean) : null;
		if (row) { row.focus(); row.scrollIntoView?.({ block: "nearest" }); }
	}, []);
	const tree = categoryTree();
	if (!tree) return null;
	if (advanced) return html`<div key="builder" class="picker" ref=${box}><${FilterBuilder} key=${advanced.id ?? ""} id=${advanced.id} patterns=${seed ?? []} filterRef=${filterRef} here=${filterRef}
		kept=${kept.current} enableStorage=${enableStorage} onClose=${closeAdvanced} onDone=${onCommit ?? onClose} /></div>`;
	if (all) return html`<div class="picker"><div class="options"><button ref=${only} class="opt" role="checkbox" aria-checked=${true} onClick=${() => { setQuery(""); onToggle("*"); }}>
		<span class="box on"></span><span class="name">Everything</span></button></div>${exit ?? null}</div>`;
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
	// A colour dot that only repeats its group's stays empty; an icon always shows, its group's too (a filter, a category
	// with no icon of its own: the user's "Missing icons here", 2026-12-11).
	const quietDot = (r) => (r.pattern === "*" && !iconOf("*")) || (!q && r.depth > 0 && !isFilterId(r.id) && !iconOf(r.pattern) && markOf(r.pattern) === markOf(r.pattern.split(".")[0]));
	// What this container learned per category: a hint at what it already takes.
	const learned = (pattern) => learnedBy ? Object.entries(learnedBy).filter(([id]) => patternMatches(pattern, id)).reduce((n, [, c]) => n + c, 0) : 0;
	return html`<div key="tree" class="picker" ref=${box}>
		<${Search} value=${query} onInput=${setQuery} placeholder="Category"
			action=${[filterRef ? html`<${FilterToggle} key="advanced" open=${false} buttonRef=${advancedButton} onClick=${() => openAdvanced({ id: null })} />` : null, exit]} />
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
				</button>${filterRef && filterOf(r.id)?.spec ? html`<button class="row-edit" data-filter=${r.id} aria-label=${`Edit ${r.name}`} data-tip="Edit filter" onClick=${() => openAdvanced({ id: r.id }, r.id)}><${UiIcon} name="rename" /></button>` : null}<//>`;
		})}${!rows.length ? html`<div class="picker-empty muted">No matching categories</div>` : null}</div></div>`;
}

// A flat list of patterns (a display's choices). `onEdit(id)`: a saved filter's pencil opens the builder (Categories).
function ChoicePicker({ patterns, choices, onToggle, onClose, exit, onEdit }) {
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
				<span class="box on"></span>${dots || isFilterId(c.pattern) ? html`<${Mark} p=${c.pattern} />` : null}<span class="name">${choiceLabel(c)}</span></button>
				${many ? html`<button class="twist" tabIndex="-1" aria-expanded=${shown} aria-label=${`${shown ? "Fold" : "Unfold"} ${choiceLabel(c)}`} onClick=${() => toggleOnly(c.pattern)}><span class="chevron" aria-hidden="true"></span></button>` : null}</div>
				${shown ? narrower.map((o) => html`<div key=${"only:" + o.pattern} class="tree-row" data-depth="1"><button class="opt only" data-only=${o.pattern} onClick=${() => narrow(c.pattern, o.pattern)}>
					<span class="box-slot"></span>${dots ? html`<${Mark} p=${o.pattern} />` : null}<span class="name">Only ${choiceLabel(o)}</span></button></div>`) : null}</div>`;
		}
		if (state === "part") return html`<div key=${c.pattern} class="opt covered covered-row"><span class="box-slot"></span>
			${dots || isFilterId(c.pattern) ? html`<${Mark} p=${c.pattern} />` : null}<span class="name">${choiceLabel(c)}</span><span class="count">Included</span></div>`;
		return html`<div key=${c.pattern} class="choice-group"><div class="tree-row choice-row" data-depth="0"><button class="opt" role="checkbox" data-pattern=${c.pattern} aria-checked=${state === "on"}
			onClick=${() => onToggle(c.pattern)}><span class=${"box " + state}></span>
			${dots || isFilterId(c.pattern) ? html`<${Mark} p=${c.pattern} />` : null}<span class="name">${choiceLabel(c)}</span></button>${onEdit && filterOf(c.pattern)?.spec
				? html`<button class="row-edit" data-filter=${c.pattern} aria-label=${`Edit ${choiceLabel(c)}`} data-tip="Edit filter" onClick=${() => onEdit(c.pattern)}><${UiIcon} name="rename" /></button>` : null}</div></div>`;
	})}</div>${exit ?? null}</div>`;
}

// A picker's exit where it has no search field (a display's choices, Everything alone): the list's last row, as the
// fill menu's verbs end its list.
function PickerFoot({ label, buttonRef, onClick, apply }) {
	const back = label === "Cancel" || label === DISCARD;
	return html`<button ref=${buttonRef} class=${"btn opt-foot picker-exit" + (back ? " discard" : " commit") + (apply ? " apply" : "")}
		data-tip=${apply ? `${APPLY} · Ctrl+Enter` : undefined} onClick=${onClick}><${UiIcon} name=${back ? "close" : "done"} />${apply ? "Apply" : label}</button>`;
}

// The category picker is a draft (the user's rule, 2026-12-10: "selections ... should only apply when 'checked' via the
// check icon"): its ticks change `{add, remove}` over the saved patterns and nothing is sent until ✓ (Apply) sends them
// in one action (`onApply`); Esc, Discard changes, Back and closing the card drop it. docs/PRISMA-UI.md §2.
const DISCARD = "Discard changes";
const APPLY = "Apply changes";
const NO_DRAFT = { add: [], remove: [] };

// `onClear`: an eraser after the + clears every category (a container's Clear categories, asked in place). It shows from
// two chips up: one chip's own × already clears it, so one more icon there would only repeat it.
// `filters`: a display's choices offer the player's filters too (core DisplayCategoryChoices): the sliders at the end of the
// picker's last row open the builder in place of the choices, with Back, as the category picker's Advanced does; a new
// filter is added once the display's choices offer it.
// `place`: the display these are (its ref), so a filter's builder opened here offers Remove from here (a container's is
// `filterRef`).
function Categories({ patterns, choices, onToggle, onApply, open, setOpen, disabled, learnedBy, headDone, refocus, none, exitLabel = "Done", filterRef, enableStorage, onClear, filters, place }) {
	const trigger = useRef(null);
	const control = useRef(null);
	const [building, setBuilding] = useState(null);  // a display's builder: {id} of the filter changed, {id: null} for a new one
	const advButton = useRef(null);
	const builderKept = useRef({});
	const expectFilter = useAdoptFilter((id) => { if (!patterns.includes(id)) onApply?.([id], []); }, (id) => !!choices?.some((c) => c.pattern === id), choices);
	const clearButton = useRef(null);
	const [clearing, setClearing] = useState(false);
	const shown = open && !disabled;
	const [editing, setEditing] = useState(null);  // the filter whose chip opened the picker, straight into its builder
	const [focusing, setFocusing] = useState(null);  // the category whose chip's pencil opened the picker, focused in its tree
	useEffect(() => { if (!shown) { setEditing(null); setFocusing(null); setBuilding(null); builderKept.current = {}; } }, [shown]);
	const close = () => { setOpen(false); if (headDone) refocusCard(refocus); else focusAfterRender(trigger); };
	const [draft, setDraft] = useState(NO_DRAFT);  // the open picker's ticks, not yet applied (NO_DRAFT above)
	useEffect(() => { if (!shown) setDraft(NO_DRAFT); }, [shown]);
	// What the picker shows checked: the saved patterns with the draft over them.
	const picked = shown ? [...patterns.filter((p) => !draft.remove.includes(p)), ...draft.add.filter((p) => !patterns.includes(p))] : patterns;
	const changed = draft.add.length + draft.remove.length > 0;
	const toggleDraft = (p) => setDraft((d) => (d.add.includes(p) ? { ...d, add: d.add.filter((x) => x !== p) }
		: d.remove.includes(p) ? { ...d, remove: d.remove.filter((x) => x !== p) }
		: patterns.includes(p) ? { ...d, remove: [...d.remove, p] } : { ...d, add: [...d.add, p] }));
	// ✓: the whole draft in one action, then the picker closes. `gone`: a filter just deleted (the builder), never added.
	// onApply returning false keeps the picker (and its draft) behind a question (a mannequin's set or outfit).
	// `replaced`: the categories a new filter was seeded from (FilterBuilder): ticked but not yet applied, they give way to it.
	const apply = (gone, replaced = []) => {
		const add = draft.add.filter((p) => p !== gone && !patterns.includes(p) && !replaced.includes(p.replace(/\.\*$/, "")));
		const remove = draft.remove.filter((p) => patterns.includes(p));
		if ((add.length || remove.length) && onApply?.(add, remove) === false) return;
		close();
	};
	const chips = useRef(null);
	const removeAt = (pattern, i) => { onToggle(pattern); requestAnimationFrame(() => (chips.current?.querySelectorAll(".chip .x")[i] ?? trigger.current)?.focus()); };
	const Picker = choices ? ChoicePicker : CategoryPicker;
	const full = choices ? choices.length > 0 && choices.every((c) => choiceState(patterns, c.pattern)) : patterns.includes("*");
	const chipDots = !choices || new Set(choices.map((c) => markOf(c.pattern))).size > 1;
	// Open, the + gives way to the picker's own exit: in its search field (the category tree), else its last row. With a
	// draft it is Apply (lit) and Discard changes (Cancel while the role waits for its first category); the ✓ keeps the ref.
	const exitIn = !shown || headDone ? null : !choices && !picked.includes("*") ? "search" : "foot";
	const Exit = exitIn === "search" ? PickerExit : PickerFoot;
	const backOnly = exitLabel === "Cancel" && !changed;
	const back = changed || backOnly ? html`<${Exit} key="back" buttonRef=${backOnly ? trigger : undefined} label=${exitLabel === "Cancel" ? "Cancel" : DISCARD} onClick=${close} />` : null;
	const commit = backOnly ? null : html`<${Exit} key="commit" buttonRef=${trigger} label="Done" apply=${changed} onClick=${() => apply()} />`;
	const advanced = choices && filters ? html`<${FilterToggle} key="advanced" open=${false} buttonRef=${advButton} onClick=${() => setBuilding({ id: null })} />` : null;
	const exit = !exitIn ? null : exitIn === "search" ? [back, commit] : changed || advanced ? html`<div class="picker-foot">${changed ? [commit, back] : back ?? commit}${advanced}</div>` : back ?? commit;
	// Back (Esc, B) from a display's builder: its choices as they were left, focus on what opened it.
	const closeBuilder = () => {
		const from = building?.from;
		setBuilding(null);
		requestAnimationFrame(() => ((from ? control.current?.querySelector(`.row-edit[data-filter="${CSS.escape(from)}"]`) : null) ?? advButton.current)?.focus());
	};
	// A new filter starts from unapplied ticks made in this open picker, else blank.
	const seed = draft.add.filter((p) => !isFilterId(p));
	const chipCount = patterns.filter((p) => !patterns.some((q) => covers(q, p))).length;
	const clearable = !!onClear && !disabled && !shown && chipCount >= 2;
	useEffect(() => { if (clearing && !clearable) setClearing(false); });
	if (clearing && clearable) return html`<div class="category-control"><div class="chips" ref=${chips}><${InlineConfirm} text=${`Clear ${chipCount} categories?`}
		label="Clear" icon="clear" onYes=${() => { setClearing(false); onClear(); focusAfterRender(trigger); }} onCancel=${() => { setClearing(false); focusAfterRender(clearButton); }} /></div></div>`;
	return html`<div class="category-control" ref=${control}>
		${shown ? null : html`<div class="chips" ref=${chips}>${(shown ? [] : patterns.filter((p) => !patterns.some((q) => covers(q, p)))).map((pattern, i) => {
			const choice = choices?.find((c) => c.pattern === pattern);
		const name = choice ? choiceLabel(choice) : patternName(pattern);
			const content = html`${(chipDots && (pattern !== "*" || iconOf("*"))) || isFilterId(pattern) ? html`<${Mark} p=${pattern} />` : null}${name}`;
			// The chip itself edits (the user, 2026-12-10: no pencil, a "Click to edit" tip): a filter's builder, else the picker
			// on this category; × still takes it off the container.
			const filterChip = !choices && !!filterRef && !!filterOf(pattern)?.spec;
			const warnReason = unresolvedTip(pattern);
			const warnCls = warnReason ? " chip-warn" : "";
			const edit = () => { if (filterChip) setEditing(pattern); else if (!choices && pattern !== "*") setFocusing(pattern); setOpen(true); };
			const x = html`<button class="x" aria-label=${`Remove ${name} category`} onClick=${() => removeAt(pattern, i)}>×</button>`;
			if (!disabled && full && !shown) return html`<span key=${pattern} class=${"chip split" + warnCls}><button ref=${trigger} class="chip-open" aria-label=${`Change ${name}`} aria-expanded=${false}
				data-tip=${warnReason ? `${warnReason} · Click to change` : "Click to change"} onClick=${() => setOpen(true)}>${content}<span class="chevron" aria-hidden="true"></span></button>${x}</span>`;
			return disabled ? html`<span key=${pattern} class=${"chip static" + warnCls} data-tip=${warnReason}>${content}</span>`
				: html`<span key=${pattern} class=${"chip split" + warnCls} data-pattern=${pattern}><button class="chip-open" aria-label=${`Edit ${name}`} data-tip=${warnReason ? `${warnReason} · Click to edit` : "Click to edit"} onClick=${edit}>${content}</button>${x}</span>`;
		})}
		${none && !shown && !patterns.length ? html`<span class="chips-none">${none}</span>` : null}
		${(!disabled && !full) || clearable ? html`<span class="chips-tail">${!disabled && !full ? html`<${AddTrigger} buttonRef=${trigger} label="Add category" expanded=${false} onClick=${() => setOpen(true)} />` : null}
		${clearable ? html`<button ref=${clearButton} class="btn category-trigger clear-categories" aria-label="Clear categories" data-tip="Clear categories" onClick=${() => setClearing(true)}><${UiIcon} name="clear" /></button>` : null}</span>` : null}</div>`}
		${shown && building ? html`<div key="builder" class="picker"><${FilterBuilder} key=${building.id ?? ""} id=${building.id} patterns=${seed} kept=${builderKept.current} here=${place ?? filterRef}
			onClose=${closeBuilder} onDone=${(gone, seeded, made) => { setBuilding(null); if (made) expectFilter(made); apply(gone, seeded); }} /></div>`
		: shown ? html`<${Picker} patterns=${picked} seed=${seed} choices=${choices} learnedBy=${learnedBy} onToggle=${toggleDraft} onClose=${close} onCommit=${apply} filterRef=${filterRef} enableStorage=${enableStorage} edit=${editing} focus=${focusing} exit=${exit}
			onEdit=${choices && filters ? (id) => setBuilding({ id, from: id }) : undefined} />` : null}
	</div>`;
}

// Closes the page, as Esc does from the top: the window's own X (the hotkey card's corner, the manager's head).
function CloseX({ extra = "" }) {
	return html`<button class=${"btn close-x" + extra} aria-label="Close" data-tip="Close · Esc" onClick=${closePage}>
		<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M3.5 3.5L12.5 12.5M12.5 3.5L3.5 12.5" /></svg></button>`;
}

// A card in the manager's detail pane hides its X (style.css): the manager's own X closes it.
// A question opens at the verb that asked it (InlineAsk), never in place of the card's body.
const InCard = preact.createContext(false);
function Card({ title, meta, wide, children, foot, nav, titleNode, action }) {
	const hasFoot = foot && (Array.isArray(foot) ? foot.some(Boolean) : true);
	// Two verbs or more stand one under another, as the master's do (the user's ask, 2026-12-10: "new line listed like
	// how options in the master chest are"): the same .verb-list, in key order, Manage home under them. One verb keeps
	// Manage home beside it.
	const stacked = Array.isArray(foot) && foot.flat(Infinity).filter((v) => v && typeof v === "object").length >= 2;
	const head = titleNode ?? (title ? html`<h2 class="title">${title}</h2>` : null);
	return html`<${InCard.Provider} value=${true}><section class=${"card" + (wide ? " wide" : "") + (hasFoot || nav ? " footed" : "")}>
		${head || meta || action ? html`<header class="card-head"><div class="title-row"><img class="brand" src="img/logo.png" alt="" />${head}
			${meta ? html`<div class="meta">${meta}</div>` : null}${action ?? null}<${CloseX} extra=${action ? "" : " alone"} /></div></header>` : null}
		${children ? html`<div class="card-body">${children}</div>` : null}
		${hasFoot || nav ? html`<footer class=${"card-foot" + (nav ? " has-nav" : "") + (nav && !hasFoot ? " nav-only" : "") + (stacked ? " stacked" : "")}><div class=${"foot-verbs" + (stacked ? " verb-list" : "")}>${foot}</div>${nav}</footer>` : null}</section><//>`;
}

// A name edited in place (the user's ask, 2026-12-10: "just place a pencil icon next to the name"): a pencil after the
// name; pressed (or F2), the name itself takes typing where it stands, at its own size, with Save, Restore name (when
// `onRestore`: the game's name differs) and Cancel after it as icons. Enter saves, Esc cancels. A click elsewhere ends
// the edit and keeps a changed name, as a file manager's rename does: what was typed is never thrown away by a stray
// click. The rest of the window waits, dimmed (useInert). `suffix`: muted words after the name ("· Here").
function InPlaceName({ value, label, onSave, onRestore, restoreTip, tag = "h2", cls = "title", canEdit = true, suffix }) {
	const [editing, setEditing] = useState(false);
	const [text, setText] = useState(value);
	const box = useRef(null);
	const field = useRef(null);
	const mirror = useRef(null);
	const pencil = useRef(null);
	const close = () => { setEditing(false); focusAfterRender(pencil); };
	const save = () => { const next = text.trim(); close(); if (next && next !== value) onSave(next); };
	const saveNow = useRef(save);
	saveNow.current = save;
	useLayer(editing, close);
	useInert(box, editing);
	useLayoutEffect(() => { if (editing) { field.current?.focus(); field.current?.select(); } }, [editing]);
	// The field is exactly as wide as what is typed (a hidden copy in the same type measures it), so nothing shifts.
	useLayoutEffect(() => { if (editing && field.current && mirror.current) field.current.style.width = `${Math.ceil(mirror.current.getBoundingClientRect().width) + 2}px`; });
	useEffect(() => {
		if (!editing) return undefined;
		const away = (e) => {
			if (box.current?.contains(e.target) || e.target.closest?.(".grip")) return;
			e.preventDefault(); e.stopPropagation(); swallowClick = true; saveNow.current();
		};
		window.addEventListener("mousedown", away, true);
		return () => window.removeEventListener("mousedown", away, true);
	}, [editing]);
	const Tag = tag;
	if (!editing) return html`<${Tag} class=${cls + " named"} ref=${box}>${value}${suffix ? html`<span class="muted">${suffix}</span>` : null}${canEdit ? html`<button ref=${pencil} class="btn icon name-edit"
		data-rename="" aria-label=${`Rename ${value}`} data-tip="Rename · F2" onClick=${() => { setText(value); setEditing(true); }}><${UiIcon} name="rename" /></button>` : null}<//>`;
	return html`<${Tag} class=${cls + " named editing"} ref=${box}><span class="name-mirror" ref=${mirror} aria-hidden="true">${text || " "}</span><input ref=${field}
		class="name-input" aria-label=${label} value=${text} onInput=${(e) => setText(e.target.value)} onKeyDown=${(e) => { if (e.key === "Enter" && !e.repeat) { e.preventDefault(); save(); } }} />
		<${IconBtn} cls="name-edit" icon="done" label="Save name" tip="Save · Enter" disabled=${!text.trim()} onClick=${save} />
		${onRestore ? html`<${IconBtn} cls="name-edit" icon="undo" label="Restore name" tip=${restoreTip ?? "Restore name"} onClick=${() => { close(); onRestore(); }} />` : null}
		<${IconBtn} cls="name-edit" icon="close" label="Cancel" tip="Cancel · Esc" onClick=${close} /><//>`;
}

function ManageHome({ tab, sel }) {
	return html`<${Btn} kind="nav" icon="home" onClick=${() => { set({ view: "manager", tab, sel }); requestAnimationFrame(focusFirst); }}>Manage home<//>`;
}

function Line({ label, children }) {
	return html`<div class="line">${label ? html`<span class="label">${label}</span>` : null}<div class="grow">${children}</div></div>`;
}

// ---- Container ----------------------------------------------------------------------------------------------

function roleOf(row) {
	return row.master ? "master" : row.ignored ? "off" : row.sell ? "sell" : row.managed ? "sorted" : null;
}

// The home shortcut, rail and action all follow the same snapshot, including partial recoveries.
function canRecover(row) {
	return !row.available && row.wasAvailable && row.managed && !row.ignored && Number.isInteger(row.recoverable) && row.recoverable > 0;
}
// Keep the same identifier on the shortcut, the rail and the question. Number in home order,
// including already emptied containers, so recovering one never renumbers its neighbours.
function recoveryName(row) {
	const home = store.home;
	const same = home.containers.filter((c) => c.label === row.label);
	if (same.length < 2) return row.label;
	const area = (c) => c.area || c.extraAreaName || home.hereArea || home.name;
	const local = same.filter((c) => area(c) === area(row));
	// Put distinguishing text first so it survives ellipsis in a narrow rail.
	return [local.length > 1 && String(local.findIndex((c) => c.ref === row.ref) + 1),
		local.length < same.length && area(row), row.label].filter(Boolean).join(" · ");
}
const recoveryAmount = (count) => `${grouped(count)}\u00a0${count === 1 ? "item" : "items"}`;
function containerStatus(row) {
	if (canRecover(row)) return `${recoveryAmount(row.recoverable)} to recover`;
	return row.wasAvailable ? "Previously available" : row.reason;
}
function containerIssue(row, inManager = false) {
	if (!row.wasAvailable) return row.reason ?? "Out of reach";
	return [!inManager && "Previously available", row.reason,
		row.ignored ? "Storage stays off." : "Sorting skips this container until it returns."].filter(Boolean).join(" · ");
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

// The game and a template can spell the same plugin name with different capitalization.
function containerByRef(home, ref) {
	if (!home || !ref) return null;
	const key = refKey(ref);
	return home.containers.find((row) => refKey(row.ref) === key);
}

function masterCandidates(home, current) {
	return home.containers.filter((r) => !r.master && r.ref !== current.ref && r.available && !r.remote &&
		(r.extraArea ?? null) === (current.extraArea ?? null));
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
	// Every choice asks, in place of the row chosen: the master is where everything lands, so it never moves on one
	// stray click. The other rows stay where they are, dimmed.
	const chosen = asking ? rows.find((r) => r.ref === asking) : null;
	return html`<div class="list change-list" ref=${list}>
		${rows.length ? html`<div class="list-head" aria-hidden="true"><span class="grow">Container</span><span>Takes now</span></div>` : null}
		${rows.map((r) => {
		const loses = lossesOf(r);
		const note = r.warning || r.note;
		if (r === chosen) return html`<div key=${r.ref} class="list-row change-ask"><${InlineConfirm} text=${`Make ${nameOf(r)} the master?`}
			note=${[`${current.label} keeps its items.`, lossText(r) ? lossText(r) + "." : "", note ?? ""].filter(Boolean).join(" ")}
			label="Make master" icon="master" danger=${!!lossText(r)} onYes=${() => take(r)} onCancel=${() => setAsking(null)} /></div>`;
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

// Keyed by the offered count so a refresh that changes the offer cancels the question.
function RecoverContents({ row }) {
	const [asking, setAsking] = useState(false);
	const trigger = useRef(null);
	const count = row.recoverable;
	const amount = recoveryAmount(count);
	if (!asking) return html`<${Btn} kind="recover-contents" buttonRef=${trigger} icon="retrieve" tip=${`Move ${amount} to your inventory`}
		onClick=${() => setAsking(true)}>Recover contents<//>`;
	return html`<${InlineConfirm} takeRow=${true} text=${`Move ${amount} to your inventory?`} note=${`${recoveryName(row)} keeps its assignments.`}
		label="Recover" icon="retrieve" danger=${false} onCancel=${() => { setAsking(false); focusAfterRender(trigger); }}
		onYes=${() => { setAsking(false); act("recoverContents", { ref: row.ref, count }); requestAnimationFrame(focusFirst); }} />`;
}

function ContainerCard({ row, inManager, railArea }) {
	const [categoriesOpen, setCategoriesOpen] = useState(false);
	const [pending, setPending] = useState(false);  // Storage chosen on a container with nothing to route: it is set up by its first category
	const roleButton = useRef(null);  // the Storage switch: focus comes back to it after a role changes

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
	const learnedItems = learnedOpen ? (home?.learned ?? []).filter((l) => l.container === ref) : [];
	// Remove, Forget and Clear all ask in place at their verb (InlineAsk; the user's rule: a destructive verb always asks).
	// Terse: the verb already says what happens; the detail is what goes (or what stays).
	const items = row.items ?? 0;
	const toMaster = items > 0 && !row.master && masterNow && masterNow.ref !== ref && masterNow.available && row.available;
	const removeFromSetup = () => confirmBox(`Remove ${name}?\n${[items ? `${plural(items, "item", "items")} inside${toMaster ? "" : ", they stay"}.` : row.items == null ? "Contents stay." : "",
		lossText(row) ? lossText(row).replace("routing: ", "") + "." : ""].filter(Boolean).join(" ")}`,
	"Remove", () => act("remove", { ref }), null, !!lossText(row), {
		tip: items ? "Remove it; its items stay in it" : undefined,
		more: toMaster ? [{ label: "Empty to master", icon: "deposit", tip: `Move its ${plural(items, "item", "items")} to ${masterNow.label} and remove it`,
			onYes: () => act("removeToMaster", { ref }) }] : [] });
	const forgetLearned = () => confirmBox(`Forget ${plural(row.learned, "learned item", "learned items")}?\nThey go by category again.`,
		"Forget", () => act("forgetLearned", { ref }));
	const clearDeclined = () => confirmBox(`Clear ${plural(row.declined?.length ?? 0, "declined suggestion", "declined suggestions")}?\nThey may be suggested again.`,
		"Clear all", () => act("clearDeclined", { ref, category: "" }));
	// A picker (categories, Retrieve) opens under the row that opened it, a question at its verb and a name where it
	// stands: the card stays as it is (the user's rules, 2026-12-08 "just have it expand below", 2026-12-10).
	// Master and Sell chest are verbs (Make master, Make sell chest): a home has one of each, so they are assignments, not a
	// state the Storage switch shows. Each asks in place at its verb (confirmBox) when it has something to say.
	const setRole = (r) => {
		// Master clears the container's categories and what it learned (Controller::MakeMaster): asked only when there is any.
		if (r === "master") {
			setCategoriesOpen(false); setPending(false);
			if (!(loses.length || row.warning || row.note)) { makeMaster(); return; }
			const replacing = masterNow && masterNow.ref !== ref;
			confirmBox(`${replacing ? `Replace ${masterNow.label} as master` : `Make ${name} the master`}?\n${[lossText(row) ? lossText(row) + "." : "", row.warning || row.note || ""].filter(Boolean).join(" ")}`,
				replacing ? "Replace" : "Make master", makeMaster, () => focusAfterRender(roleButton), !!lossText(row), { icon: "master" });
			return;
		}
		// Storage picked but no category yet: nothing was saved, so any other role just drops it.
		if (pending) { setPending(false); setCategoriesOpen(false); if (r === "off") return; }
		// A sell chest sells by itself only with timed selling on: asked then; otherwise selling waits for Sell (which asks).
		if (r === "sell") {
			setCategoriesOpen(false);
			const sell = () => { focusAfterRender(roleButton); act("setSell", { ref, on: true }); };
			if (sellHours() === 0) sell();
			else confirmBox(`Make ${name} the sell chest?\n${sellHours() ? `Auto-sells after ${sellHours()} h.` : "Sells what goes in."}`, "Make sell chest", sell, null, false, { icon: "sell" });
			return;
		}
		if (r === "off") {
			if (role === "off" || role === null) return;  // not in the setup: Off already
			// The switch already confirmed that sorting and learning should stop here.
			setCategoriesOpen(false); setPending(false); act("setIgnored", { ref, on: true });
			return;
		}
		// r === "sorted" (Storage). With nothing to route it shows as chosen with the picker open; the first category sets it up.
		if (role === null || (role === "off" && !row.patterns.length && !row.forms && !row.learned)) { setPending(true); setCategoriesOpen(true); return; }
		// Off keeps the sell flag underneath, unseen in the snapshot, so it is cleared first.
		if (row.sell || role === "off") act("setSell", { ref, on: false });
		if (role === "off") act("setIgnored", { ref, on: false });
	};
	const makeMaster = () => {
		setCategoriesOpen(false);
		if (!inManager) { store.promoted = row.ref; }
		makeMasterOf(row);
	};
	// The name is renamed in place, by the pencil after it (or F2): no Rename verb, no view of its own.
	const titleNode = html`<${InPlaceName} key=${ref} value=${row.label} label="Container name" canEdit=${inManager || (role !== null && role !== "off")}
		onSave=${(next) => act("setLabel", { ref, label: next === row.gameName ? "" : next })}
		onRestore=${renamed ? () => act("setLabel", { ref, label: "" }) : null} restoreTip=${renamed ? `Restore ${row.gameName}` : undefined} />`;
	const meta = [row.master ? "Master" : role === "sell" ? "Sell chest" : role === null && inManager && !unavailable ? "Not set up" : "", row.area && row.area === railArea ? "" : row.area || (inManager ? "" : home?.hereArea), row.remote ? "Remote" : ""].filter(Boolean).join(" · ");

	const key = keyCounter(inManager);
	// A new container's categories come with Storage (it opens the picker); an unbuilt one shows them only in the manager.
	const showCategories = (role === "sorted" || role === "sell" || (pending && categoriesOpen)) && (!unavailable || inManager);
	// In the manager the master's verbs above lead (Deposit is the primary); Open steps back.
	const openKind = inManager || role === null || role === "off" ? "" : "primary";
	// Once there is a master, only Change master (on the master's card) picks another: a stray click never moves it.
	const masterTaken = row.extraArea ? home?.containers?.some((c) => c.master && c.extraArea === row.extraArea) : !!masterNow;
	// Like the master, the sell chest is changed from its own card: no other container offers Make sell chest while one is set.
	const sellTaken = home?.containers?.some((c) => c.ref !== ref && c.sell && !c.ignored && !c.master && (c.extraArea ?? null) === (row.extraArea ?? null));
	const foot = unavailable && !inManager ? null : html`
		${inManager && canRecover(row) ? html`<${RecoverContents} key=${row.recoverable} row=${row} />` : null}
		${!unavailable && (inManager || role !== null) ? html`<${Btn} kind=${openKind} hotkey=${key()} icon="open" onClick=${() => act("browse", { ref }, true)}>Open<//>` : null}
		${role === "sell" && row.available && home?.sell?.items && (home.sell.byChest ? home.sell.byChest[ref] > 0 : true) ? html`<${Btn} hotkey=${key()} icon="sell" onClick=${() => act("sellNow", { ref })}>${home.sell.byChest?.[ref] > 0 ? (home.sell.byChest[ref] === 1 ? "Sell 1 item" : `Sell ${home.sell.byChest[ref]} items`) : "Sell now"}<//>` : null}
		${!row.master && !unavailable && role !== "sell" && !sellTaken ? html`<${Btn} hotkey=${key()} tip=${TIPS.roleSell} icon="sell" onClick=${() => setRole("sell")}>Make sell chest<//>` : null}
		${role === "sell" && !unavailable ? html`<${Btn} hotkey=${key()} tip=${TIPS.stopSelling} icon="off" onClick=${() => { focusAfterRender(roleButton); setRole("sorted"); }}>Stop selling<//>` : null}
		${!row.master && !unavailable && !masterTaken ? html`<${Btn} hotkey=${key()} tip=${TIPS.roleMaster} icon="master" onClick=${() => setRole("master")}>Make master<//>` : null}
		${!row.master && (row.managed || row.learned) && (inManager || role === "off") ? html`<${Btn} hotkey=${key()} tip=${TIPS.removeContainer} icon="remove"
			onClick=${removeFromSetup}>Remove from setup<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="containers" sel=${ref} />`;
	const includeBody = unavailable || row.warning || !row.master || inManager;

	// The role is one switch, the card's first focus (the user's ask, 2026-12-10: "Off or on"): Storage on sorts into it
	// (a sell chest is Storage that sells), off is Off. A container not in the setup reads off; Storage picked but not yet
	// saved (waiting for its first category) reads on.
	const storageOn = pending || role === "sorted" || role === "sell";
	const roleControl = html`<${ConfirmToggle} buttonRef=${roleButton} label="Use as storage?" first=${true} on=${storageOn} tip=${TIPS.storage}
		question=${storageOn && !pending ? { text: `Turn off ${name}?`, note: "Stops sorting and learning here. Items and categories stay.", label: "Turn off", icon: "off", danger: false } : null}
		onChange=${(on) => setRole(on ? "sorted" : "off")} />`;
	const r = true;
	const changeMaster = row.master && inManager && r && masterCandidates(home, row).length
		? html`<${Btn} kind="head-action change-master" icon="swap" onClick=${() => set({ changingMaster: true })}>Change master<//>` : null;
	return html`<${Card} titleNode=${titleNode} meta=${r && !changeMaster ? meta : ""} foot=${r ? foot : null} nav=${r ? nav : null} action=${changeMaster}>
		${includeBody ? html`
		${unavailable && r ? html`<div class="reason">${containerIssue(row, inManager)}</div>` : null}
		${row.master && inManager && !unavailable ? html`<${HomeVerbs} retrieve=${true} />` : null}
		${row.warning && r ? html`<div class="reason">${row.warning}</div>` : null}
			${row.note && r && !inManager && !unavailable && role !== null && row.note !== row.warning ? html`<div class="reason">${row.note}</div>` : null}
		${!row.master && !unavailable ? roleControl : null}
		${showCategories && r ? html`<${Categories} patterns=${row.patterns} onClear=${() => act("clearCategories", { ref })} open=${categoriesOpen} setOpen=${(on) => { setCategoriesOpen(on); if (!on) setPending(false); }} disabled=${unavailable} learnedBy=${inManager ? row.learnedBy : null} filterRef=${ref} exitLabel=${pending ? "Cancel" : "Done"}
			enableStorage=${pending}
			onToggle=${(pattern) => { if (pending) { setPending(false); act("setSell", { ref, on: false }); act("setIgnored", { ref, on: false }); } act("toggleCategory", { ref, pattern }); }}
			onApply=${(add, remove) => { if (pending) { setPending(false); act("setSell", { ref, on: false }); act("setIgnored", { ref, on: false }); } act("changeCategories", { ref, add, remove }); }} />` : null}
		${row.learned && inManager && r ? html`<button ref=${learnedButton} class="btn disclosure" data-learned="" aria-expanded=${learnedOpen} data-tip=${TIPS.learned} onClick=${() => setLearnedOpen(!learnedOpen)}>
			<span class="grow">Learned</span><span class="muted num">${plural(row.learned, "item", "items")}</span><span class="chevron" aria-hidden="true"></span></button>
			${learnedOpen && learnedItems.length ? html`<div class="list learned-items">${learnedItems.map((l) => html`<div key=${l.item} class="list-row" data-item=${l.item}>
				<span class="grow">${hi(l.name)}</span>${l.stale ? html`<span class="reason">${l.stale}</span>` : null}
				<${Btn} icon="forget" onClick=${() => confirmBox(`Forget where ${l.name} goes?\nSorting will use its category again.`, "Forget", () => act("removeLearned", { item: l.item }))}>Forget<//></div>`)}</div>` : null}
			${learnedOpen ? html`<div class="line">${row.learnedText && !learnedItems.length ? html`<span class="grow value wrap muted">${row.learnedText}</span>` : html`<span class="grow"></span>`}
				${learnedItems.some((l) => l.unused) ? html`<${Btn} icon="forget" onClick=${() => confirmBox("Forget unused learned items?\nThey go by category again.", "Forget unused", () => act("forgetStale", {}))}>Forget unused<//>` : null}
				<${Btn} tip=${TIPS.forgetLearned} icon="forget" onClick=${forgetLearned}>${learnedItems.length > 1 ? "Forget all" : "Forget"}<//></div>` : null}` : null}
		${inManager && r && row.forms && !row.declined?.length ? html`<${Line} label="Items"><span class="num">${row.forms}</span><//>` : null}
		${inManager && r && row.declined?.length ? html`<button ref=${routingButton} class="btn disclosure" aria-expanded=${routingOpen} onClick=${() => setRoutingOpen(!routingOpen)}>
			<span class="grow">Routing</span>${routingOpen ? null : html`<span class="muted num">${[row.forms ? plural(row.forms, "item", "items") : "", row.declined?.length ? `${row.declined.length} declined` : ""].filter(Boolean).join(" · ")}</span>`}<span class="chevron" aria-hidden="true"></span></button>` : null}
		${row.forms && inManager && r && routingOpen ? html`<${Line} label="Items"><span class="num">${row.forms}</span><//>` : null}
		${inManager && r && routingOpen && row.declined?.length ? html`<${Line} label="Declined"><div class="chips">${row.declined.map((d) => html`
			<button class="chip" data-tip=${TIPS.askAgain} onClick=${() => act("clearDeclined", { ref, category: d.category })}>${d.name}<span class="x">↺</span></button>`)}
			${row.declined.length > 1 ? html`<${Btn} tip=${TIPS.askAgainAll} icon="clear" onClick=${clearDeclined}>Clear all<//>` : null}</div><//>` : null}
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
	// Opened low in a scrolling pane (the master's card in Manage home): the list scrolls into view, not under the edge.
	useEffect(() => {
		if (open) requestAnimationFrame(() => options.current?.closest(".picker")?.scrollIntoView?.({ block: "nearest" }));
	}, [open]);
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
	// A large amount asks in place of its row; the rest of the list stays where it is, dimmed.
	const cancelAsk = () => {
		const key = asking;
		setAsking(null);
		requestAnimationFrame(() => Array.from(options.current?.querySelectorAll("[data-row]") ?? []).find((button) => button.dataset.row === key)?.focus());
	};
	return html`<div class="retrieve">
		${html`<button ref=${trigger} class="btn disclosure" data-key=${open ? undefined : actionKey(hotkey)} aria-expanded=${open} onClick=${toggle}>
			${hotkey && !open ? html`<kbd class="key" aria-hidden="true">${actionKey(hotkey)}</kbd>` : null}<${UiIcon} name="retrieve" /><span class="grow">Retrieve</span>${open ? null : html`<span class="muted num">${grouped(home.total)} ${home.total === 1 ? "item" : "items"}</span>`}<span class="chevron" aria-hidden="true"></span></button>`}
		${open ? html`<div class="picker">${searchable ? html`<${Search} value=${query} onInput=${setQuery} placeholder="Category" />` : null}
			<div class="options" ref=${options}>${rows.map((row) => {
			const { pattern, name, count } = row;
			if (row.match === false) return html`<div key=${row.key} class="retrieve-option"><${TreeRow} row=${row} searching=${true} inline=${true}><div class="opt path">${name}</div><//></div>`;
			if (row.group) return html`<div key=${row.key} class="retrieve-option"><${TreeRow} row=${row} inline=${true}>
				<button class="opt fold-opt" data-fold="" aria-expanded=${row.open} onClick=${() => openOne(row.id)}><span class="twist" aria-hidden="true"><span class="chevron"></span></span>
				<${Mark} p=${pattern} />
				<span class="name">${name}</span>${row.open ? null : html`<span class="count num muted">${count}</span>`}</button><//></div>`;
			const retrieve = () => act("op", { op: "Retrieve", pattern }, true);
			if (row === askRow) return html`<div key=${row.key} class="retrieve-option retrieve-ask"><${TreeRow} row=${row} toggle=${toggleFold} searching=${searching} inline=${row.flat || searching}>
				<${InlineConfirm} text=${`Retrieve ${grouped(count)} items?`} note=${name} label="Retrieve" icon="retrieve" danger=${false} onYes=${retrieve} onCancel=${cancelAsk} /><//></div>`;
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
	// Quiet (the home card's verb list): the rows alone, so they line up with the list's other verbs.
	if (quiet) return html`${canSell ? html`<${Btn} kind="framed" hotkey=${hotkey} icon="sell" onClick=${() => act("sellNow")}>Sell <span class="muted num">${sell.items} ${sell.items === 1 ? "item" : "items"} · ${sell.gold} g</span><//>` : null}${sell.buyBack ? html`<${Btn} kind="framed" hotkey=${buyBackKey} icon="undo" onClick=${() => act("buyBack")}>Buy back <span class="muted num">${sell.buyBack.items} ${sell.buyBack.items === 1 ? "item" : "items"} · ${sell.buyBack.gold} g</span><//>` : null}`;
	return html`<div class="sell-block">
		${canSell ? html`<${Btn} kind="framed" icon="sell" onClick=${() => act("sellNow")}>Sell <span class="muted num">${sell.items} ${sell.items === 1 ? "item" : "items"} · ${sell.gold} g</span><//>
			${sell.what ? html`<span class="note muted">${sell.what}</span>` : null}
			${sell.stays && !quiet ? html`<div class="note muted">${sell.stays}</div>` : null}`
		: quiet ? null : html`<div class="muted">${!sell.reachable ? "No sell chest here" : "Nothing to sell"}${sell.stays && sell.reachable ? ` · ${sell.stays}` : ""}</div>`}
		${sell.buyBack ? html`<div class="line sale-row"><span class="grow"><span class="muted num">${sell.buyBack.items} sold · ${sell.buyBack.gold} g</span>
			${sell.buyBack.what ? html`<span class="sub-line muted">${sell.buyBack.what}</span>` : null}</span>
			<${Btn} icon="undo" onClick=${() => act("buyBack")}>Buy back<//></div>` : null}</div>`;
}

function restocks(home) {
	const any = (k) => (k?.restock ?? []).some((q) => (q.count ?? 0) > 0);
	if (home?.keep || home?.globalKeep) return any(home?.keep) || ((!home?.keep || home.keep.inherit !== false) && any(home?.globalKeep));
	return store.ctx?.kind === "home" && !!store.ctx.restock;
}

// Restock with nothing to restock: the row stays, dimmed, says why at its right end and opens Manage home › Home at the
// keep rules' Restock section, its add control focused (the user's asks, 2026-12-10: "list restock here as well"; "Add a
// hint explaining nothing is setup and pressing 3 will direct them to setting this up"). The Restock quick key lands
// there too (Controller::OnQuickKey opens the manager with ctx.part "restock"). The landing is the control marked
// data-landing="restock-add"; until the Restock section has it, the quotas' *Add quota*, else the part's heading.
const RESTOCK_LANDING = { part: "keep", to: ["[data-landing='restock-add']", ".fold-body .keep [aria-label='Add quota']", ".fold > [data-fold='keep']"] };
function landRestock() {
	const to = RESTOCK_LANDING.to.map((sel) => document.querySelector(sel)).find(Boolean);
	if (to) to.focus(); else focusFirst();
}
function openKeepRules() {
	set({ view: "manager", tab: "home", openPart: RESTOCK_LANDING.part });
	requestAnimationFrame(landRestock);
}
// The dimmed row's hint: what is missing and that its key goes there (its number; with a gamepad, pressing it).
function RestockGap({ hotkey }) {
	const key = actionKey(hotkey);
	return html`<span class="muted num restock-gap">No restock targets<span class="on-keys"> · ${key ? `${key} to set up` : "press to set up"}</span><span class="on-pad"> · press to set up</span></span>`;
}

// Go straight to the affected container, even low in a long rail. The action still asks before moving anything.
function openRecovery(ref) {
	set({ view: "manager", tab: "containers", sel: ref, gs: null });
	requestAnimationFrame(() => {
		const action = document.querySelector(".manager .detail .recover-contents");
		if (action) landAt(action); else focusFirst();
	});
}

// The verbs read in their keys' order, top down (1 Deposit, 2 Sort all, 3 Restock, 4 Open master, 5 Sell by default; a
// rebind reorders them): one list, a row each, all one size (the user's ask, 2026-12-08: no big tiles). Deposit is the
// primary verb, the card's first focus. `open`: the master's Open row (the card). `retrieve`: the Retrieve row, on the
// master's card in the manager only (the hotkey card has none: the user's ask).
function HomeVerbs({ keys = {}, open = null, retrieve = false }) {
	const home = store.home;
	const byKey = (a, b) => (a.key ?? 99) - (b.key ?? 99);
	const verbs = [{ key: keys.deposit, el: html`<${Btn} key="deposit" kind="primary" hotkey=${keys.deposit} icon="deposit" onClick=${() => act("op", { op: "Deposit" }, true)}>Deposit<//>` },
		{ key: keys.sort, el: html`<${Btn} key="sort" kind="framed" hotkey=${keys.sort} icon="sort" onClick=${() => act("op", { op: "SortAll" }, true)}>Sort all<//>` },
		{ key: keys.restock, el: restocks(home)
			? html`<${Btn} key="restock" kind="framed" hotkey=${keys.restock} icon="restock" onClick=${() => act("op", { op: "Restock" }, true)}>Restock<//>`
			: html`<${Btn} key="restock" kind="framed unset" hotkey=${keys.restock} icon="restock" onClick=${openKeepRules}>Restock <${RestockGap} hotkey=${keys.restock} /><//>` },
		open ? { key: keys.open, el: open } : null,
		{ key: keys.sell, el: html`<${SellBlock} key="sell" sell=${home.sell} quiet=${true} hotkey=${keys.sell} buyBackKey=${keys.buyBack} />` }]
		.filter(Boolean).sort(byKey);
	return html`<div class="verb-list home-verbs">${verbs.map((v) => v.el)}
		${retrieve ? html`<${RetrieveRow} />` : home.containers.filter(canRecover).map((row) => html`
			<${Btn} key=${row.ref} kind="recovery-notice wrap" icon="retrieve" onClick=${() => openRecovery(row.ref)}>
				<span>${recoveryName(row)}</span> <span class="num">${containerStatus(row)}</span><//>`)}
	</div>`;
}

// The home card's number keys are the quick keys (DESIGN §11.1), so K+3 does what the card's 3 does. Quick keys off: the
// default numbers. A verb bound off the number row shows none; Buy back never has one (a stray digit never fills your
// pockets).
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
	const keys = { deposit: digit("quickDeposit"), sort: digit("quickSortAll"), restock: digit("quickRestock") };
	if (home.sell?.reachable && home.sell.items > 0) keys.sell = digit("quickSell");
	if (master?.available) keys.open = digit("quickOpenMaster");
	return keys;
}

function HomeCard() {
	const home = store.home;
	const ctx = store.ctx;
	if (!home) return null;
	// The master aimed at when the card opened, while it still is one (a change of master moves the card with it).
	const aimed = containerByRef(home, ctx?.ref);
	const master = aimed?.master ? aimed : home.containers[home.masterRow];
	const meta = home.hereArea ?? "";
	const keys = homeKeys(home, master);
	const open = master?.available ? html`<${Btn} key="open" kind="framed" hotkey=${keys.open} icon="open" onClick=${() => act("browse", { ref: master.ref }, true)}>Open ${master.label}<//>` : null;
	const nav = html`<${ManageHome} tab="containers" sel=${master?.ref ?? null} />`;
	const changeBack = master && store.promoted === master.ref && masterCandidates(home, master).length
		? html`<${Btn} kind="head-action"
			icon="swap" onClick=${() => { store.changeFrom = "card"; set({ view: "manager", tab: "containers", sel: master.ref, changingMaster: true }); }}>Change master<//>` : null;
	return html`<${Card} title=${home.name} meta=${meta} nav=${nav} action=${changeBack}>
		${master && !master.available ? html`<div class="reason">${master.label}: ${containerIssue(master)}</div>` : null}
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
		// The file stays as it is: restore a saved setup, or reset (the broken file is kept as .bak). Each asks at its verb.
		const latest = home.backups.find((b) => !b.history) ?? home.backups[0];
		return html`<${Card} title=${home.name} meta=${home.hereArea}>
			<div class="reason err">Setup file broken</div>
			${latest ? html`<${Btn} kind="primary" icon="restore" onClick=${() => confirmBox(`Restore ${latest.date}?\nThe broken file is kept as .bak.`, "Restore",
				() => act("restoreBackup", { path: latest.path }, true), null, false, { icon: "restore" })}>Restore ${latest.date}<//>` : null}
			<${Btn} icon="reset" onClick=${() => confirmBox("Reset the setup?\nThe broken file is kept as .bak.", "Reset setup", () => act("resetHome", {}, true))}>Reset setup<//>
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
	// A reset home's last setup comes first (DESIGN §6.2, §6.6); else the best template. The rest
	// (templates, starting from a chest) are the other ways in, one click deeper.
	const lead = backup ? null : best;
	const rest = backup ? templates : others;
	// The best template where it may not fit, or any template using missing category mods, asks at its verb first.
	const useOne = (t) => {
		const notes = [];
		if (t === best && ctx?.mayNotFit) notes.push("It may not fit this home.");
		if (t.warningDetail) notes.push(t.warningDetail);
		return notes.length ? confirmBox(`Use ${t.name}?\n${notes.join("\n")}`, "Use anyway",
			() => act("useTemplate", { source: t.source }, true), null, false, { icon: "template" })
			: act("useTemplate", { source: t.source }, true);
	};
	const restore = () => act("restoreBackup", { path: backup.path }, true);
	const hasMore = !!(lead || backup) && !!(rest.length || canMaster || home.addArea);
	const folded = hasMore && !more;
	const back = hasMore && more && !fitAsk ? html`<${BackBtn} kind="head-action" to=${home.name} onClick=${() => { setMore(false); focusAfterRender(moreButton); }} />` : null;
	const areaOnly = !!home.addArea && !best && !backup && !ctx?.ref;
	const areaForm = home.addArea ? html`<div class="line"><input ref=${areaField} class="field grow" aria-label="Area name" value=${areaName} placeholder=${home.addArea.name}
			onInput=${(e) => setAreaName(e.target.value)} onKeyDown=${(e) => e.key === "Enter" && !e.repeat && addArea()} />
			<${Btn} kind="framed" icon="add" onClick=${addArea}>Add to ${home.addArea.home}<//>${areaOpen ? html`<${Btn} icon="close" onClick=${closeArea}>Cancel<//>` : null}</div>` : null;
	if (areaOpen && home.addArea) return html`<${Card} title=${home.name}>${areaForm}<//>`;
	return html`<${Card} title=${home.name} meta=${more ? "" : home.hereArea} action=${back}>
		${fitAsk ? html`<div class="setup-template"><div class="ask-row"><span class="muted grow">May not fit this home</span><${ConfirmActions} label=${`Use ${best?.name ?? "template"} anyway`} icon="template" danger=${false} onYes=${useBest} onCancel=${() => { setFitAsk(false); focusAfterRender(bestButton); }} /></div></div>`
			: more ? null : lead ? html`<div class="setup-template"><${Btn} buttonRef=${bestButton} kind="primary wrap credited" hotkey=${next()} icon="template" onClick=${() => useOne(lead)}><span class="grow">${lead.name === home.name ? "Use template" : `Use ${lead.name}`}
					${credit ? html`<span class="sub-line">${credit}</span>` : null}
					${lead.warnings?.length ? html`<span class="sub-line warn">${lead.warnings.join(" · ")}</span>` : null}</span><//></div>`
			: backup ? html`<div class="setup-template"><${Btn} kind="primary wrap credited" hotkey=${next()} icon="restore" onClick=${restore}><span class="grow">Restore last setup
					<span class="sub-line num">${backup.date}</span></span><//></div>` : null}
		${hasMore && !fitAsk && !more ? html`<${Btn} buttonRef=${moreButton} hotkey=${next()} expanded=${false} onClick=${(e) => { markOpener(e); setMore(true); requestAnimationFrame(() => document.querySelector(".card .card-body .btn")?.focus()); }} icon="more">Other ways<//>` : null}
		${folded || fitAsk ? null : html`<div class="setup-ways">${rest.map((t) => {
			const by = t.author && t.author !== "Dova Stash" ? t.author : "";
			return html`<${Btn} key=${t.source} buttonRef=${t === best ? bestButton : undefined} kind="wrap credited" hotkey=${next()} icon="template" onClick=${(e) => stray(e) || useOne(t)}><span class="grow">Use ${t.name}
				${by ? html`<span class="sub-line muted">${by}</span>` : null}
				${t.warnings?.length ? html`<span class="sub-line warn">${t.warnings.join(" · ")}</span>` : null}</span><//>`;
		})}
		${ctx?.ref ? (target && !target.available ? html`<div class="reason">${target.label}: ${containerIssue(target)}</div>`
			: html`<${Btn} kind="wrap" hotkey=${next()} icon="master" onClick=${(e) => stray(e) || act("makeMaster", { ref: ctx.ref }, true)}>Make ${ctx.name} the master<//>`) : null}
		${home.addArea && !areaOnly ? html`<${Btn} buttonRef=${areaButton} hotkey=${next()} icon="add" onClick=${(e) => stray(e) || setAreaOpen(true)}>Add to ${home.addArea.home}<//>` : null}</div>`}
		${home.addArea && !fitAsk && !folded && areaOnly ? areaForm : null}
	<//>`;
}

function PartOfCard() {
	const ctx = store.ctx;
	return html`<${Card} title=${ctx.name}>
		<${Btn} kind="primary wrap" hotkey="1" icon="template" onClick=${() => act("usePartOf", {}, true)}>Use ${ctx.template}<//>
	<//>`;
}

function AreaCard() {
	const ctx = store.ctx;
	const [name, setName] = useState(ctx.name ?? "");
	const add = () => act("addArea", { label: name.trim() === ctx.name ? "" : name.trim() }, true);
	// `size`: the field is as wide as the name (the card is sized to what it shows), never the browser's 20 characters.
	const titleNode = html`<input class="title-edit" aria-label="Area name" value=${name} size=${Math.max(8, name.length + 1)} onInput=${(e) => setName(e.target.value)}
		onKeyDown=${(e) => e.key === "Enter" && !e.repeat && add()} />`;
	return html`<${Card} titleNode=${titleNode}>
		<${Btn} kind="primary wrap" hotkey="1" icon="add" onClick=${add}>Add to ${ctx.home}<//>
	<//>`;
}

// ---- Doors (DESIGN §8.7) ----------------------------------------------------------------------------------------

// A door's mark: three states, so one dropdown (a switch could not tell Never from Automatic). Never is offered for a
// plain door only while it is set (there Automatic does nothing either); the manager does not know which a door is.
function doorMarks(load, mark) {
	return [{ value: "auto", label: "Automatic", tip: load === false ? TIPS.doorAutoPlain : TIPS.doorAuto },
		{ value: "always", label: "When used", tip: TIPS.doorAlways },
		...(load === false && mark !== "never" ? [] : [{ value: "never", label: "Never", tip: TIPS.doorNever }])];
}

// The mark as the home's snapshot has it ("auto" when the door is not listed; the card's own `mark` until that home's
// snapshot is there), the one just picked until the snapshot that saved it arrives.
function useDoorMark(ref, ctx) {
	const saved = ctx && store.home?.cell !== ctx.cell ? ctx.mark ?? "auto" : store.home?.doors?.find((d) => d.ref === ref)?.mark ?? "auto";
	const [picked, setPicked] = useState(null);
	useEffect(() => setPicked(null), [store.home?.serial]);
	const pick = (mark) => { setPicked(mark); act("setDoorRestock", { ref, mark }); };
	return [picked ?? saved, pick];
}

function DoorCard({ ctx }) {
	const [mark, pick] = useDoorMark(ctx.ref, ctx);
	const meta = [ctx.load ? "Door" : "", ctx.area].filter(Boolean).join(" · ");
	return html`<${Card} title=${ctx.name} meta=${meta} nav=${html`<${ManageHome} tab="home" />`}>
		<${Dropdown} label="Restock" first=${true} tip=${TIPS.doorRestock} value=${mark} options=${doorMarks(!!ctx.load, mark)} onChange=${pick} />
		${!ctx.restocks && mark !== "never" ? html`<div class="reason">No restock targets</div>` : null}
	<//>`;
}

function DoorRow({ door }) {
	const [mark, pick] = useDoorMark(door.ref);
	return html`<${Row} label=${door.name}><${Dropdown} label=${`Restock at ${door.name}`} shown=${false} value=${mark} options=${doorMarks(undefined, mark)} onChange=${pick} /><//>`;
}

// ---- Displays ---------------------------------------------------------------------------------------------------

// A display's name as the manager lists it: two of one name get their area, else a number ("Weapon Rack 2").
// Precomputes all names in O(D) once per rows array instead of O(D^2) per call.
const _displayNameCache = new WeakMap();
function displayNameMap(rows, areaShown = false) {
	let pair = _displayNameCache.get(rows);
	if (!pair) {
		const byName = new Map();
		for (const r of rows) {
			const k = r.caseRef ?? r.ref;
			let group = byName.get(r.name);
			if (!group) { group = new Map(); byName.set(r.name, group); }
			if (!group.has(k)) group.set(k, r);
		}
		const plain = new Map(), withArea = new Map();
		for (const [name, group] of byName) {
			const list = [...group.values()];
			if (list.length < 2) {
				for (const [k] of group) { plain.set(k, name); withArea.set(k, name); }
				continue;
			}
			const areaCount = new Map();
			for (const r of list) if (r.area) areaCount.set(r.area, (areaCount.get(r.area) ?? 0) + 1);
			list.forEach((r, idx) => {
				const k = r.caseRef ?? r.ref;
				if (r.area && areaCount.get(r.area) === 1) {
					plain.set(k, `${name} · ${r.area}`);
					withArea.set(k, name);
				} else {
					const numbered = `${name} ${idx + 1}`;
					plain.set(k, numbered);
					withArea.set(k, numbered);
				}
			});
		}
		pair = { plain, withArea };
		_displayNameCache.set(rows, pair);
	}
	return areaShown ? pair.withArea : pair.plain;
}
function displayName(row, rows, areaShown = false) {
	return displayNameMap(rows, areaShown).get(row.caseRef ?? row.ref) ?? row.name;
}

// Index each case slot before grouping by display. Held items take precedence over a target
// of the same name in that slot, never over another slot's placement.
function displayItems(row) {
	const slots = row.isCase ? row.slots : [row];
	return slots.flatMap((r, index) => {
		const held = r.empty || (!r.holdsNames && r.holds === "full") ? [] : heldNames(r);
		return [...held.map((name, i) => ({ name, icon: r.holdsIcons?.[i], p: r.holdsCategories?.[i] ? r.holdsCategories[i] + ".*" : null, state: "on" })),
			...(r.pieces ?? []), ...(r.targets ?? []), ...(r.madeFor ?? []).map((name) => ({ name }))]
			.map((p) => ({ ...p, ref: r.ref, slot: slots.length > 1 ? index + 1 : null }));
	});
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
			pieces: s.flatMap((r) => r.pieces ?? []), targets: s.flatMap((r) => r.targets ?? []), madeFor: s.flatMap((r) => r.madeFor ?? []),
			holds: names.join(", ") || (all("full") ? "full" : ""), categoriesText: s.map((r) => r.categoriesText).filter(Boolean).join(", "),
		});
	}
	return out;
}

// The display as the Displays model has it (fresh after every action), else as the hotkey found it.
function displayOf(ctx) {
	const row = store.displays?.cell === cellId() ? store.displays.rows.find((r) => r.ref === ctx.ref) : null;
	// A shield plaque brings its own picker (what one of its slots takes).
	const choices = row?.choices ?? (row?.fit && store.displays?.choices?.[row.fit]) ?? ctx.choices ?? [];
	return {
		plaque: row ? !!row.plaque : !!ctx.plaque,
		ref: ctx.ref, name: row && (ctx.label ?? row.name) === row.name ? displayName(row, store.displays.rows, true) : ctx.label ?? row?.name ?? ctx.name, kindName: row?.kindName ?? (ctx.unique ? "Unique" : ""), area: row?.area ?? "", kind: row?.kind ?? ctx.displayKind,
		used: row ? row.used : (ctx.used ?? ctx.picker), full: row ? row.full : ctx.full, holds: row?.holds ?? "", holdsNames: row?.holdsNames, holdsCategories: row?.holdsCategories, holdsIcons: row?.holdsIcons,
		available: row?.available ?? true, madeFor: row?.madeFor ?? [], targets: row?.targets ?? [], here: row?.here ?? true, loaded: row?.loaded ?? true,
		ignored: !!row?.ignored, takes: row?.takes ?? "", empty: row ? !!row.empty : false, marked: !!row?.marked, markIcon: row?.markIcon, inCase: row ? !!row.caseRef : !!ctx.inCase, unique: row ? !!row.unique : !!ctx.unique, auto: !!row?.auto,
		categories: row ? row.categories : ctx.categories ?? [], choices,
		set: row?.set, setName: row?.setName ?? ctx.set, only: row?.only, hasSet: row ? !!row.set : ctx.hasSet,
		outfit: row ? (row.only && !row.set ? 1 : 0) : ctx.outfit, wearing: row ? !row.empty : ctx.wearing,
		outfitId: row?.outfit ?? "", outfitName: row?.outfitName ?? "", custom: !!row?.custom,
		// Learned (placed by hand), and its pieces with where each is (a mannequin's outfit's too).
		learned: row ? !!row.learned : !!ctx.learned, putBack: !!row?.putBack, pieces: row?.pieces ?? [],
	};
}

// The display kinds' icons: Dova Stash's own (the game has no icon for a weapon rack or a mannequin), in the press kit's
// line style (presskit/src/icons: square caps, mitred joins, outlines with solid cut-outs), drawn small on a 32 grid.
// Lines and solid parts are currentColor, so the theme (the player's skin, PRISMA-UI §3.3) colours them; no tile behind.
// The world's marks are this art too (Interface/DovaStash/mark-<kind>.dds): after a change, run
// `node tools/prisma-preview/mark-icons.js`.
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

// Which displays Dova Stash fills (core::DisplayFill): one switch per kind of display (1 << DisplayKind), and Uniques. Every
// display goes by exactly one switch (core::FillSwitchOf): a display made for its own items (a row's `unique`: an item
// plaque or a display case that shows certain items) by Uniques, in every home whether the setup lists it or not; any
// other by its kind's switch (a rack slot under a glass lid by Display cases). Settings › Displays and a home's Fill
// menu share both the switches and the timing choices.
const FILL_UNIQUES = 32;
const FILL_KINDS = [
	{ kind: "rack", bit: 1, label: "Weapon racks", short: "Racks",
		tip: "Use your best weapons and shields, one of each, on racks and shield plaques." },
	{ kind: "mannequin", bit: 2, label: "Mannequins", short: "Mannequins",
		tip: "Dress mannequins in a matching set or the outfit you choose." },
	{ kind: "item", bit: 4, label: "Item plaques", short: "Plaques",
		tip: "Fill plaques that accept a range of items. Plaques made for specific items follow Uniques." },
	{ kind: "case", bit: 8, label: "Display cases", short: "Cases",
		tip: "Fill cases and racks under glass. Cases made for specific items follow Uniques." },
	{ kind: "bookshelf", bit: 16, label: "Bookshelves", short: "Bookshelves",
		tip: "Put your books on the shelves you use." },
];
const FILL_UNIQUE = { kind: "uniques", bit: FILL_UNIQUES, label: "Uniques", short: "Uniques",
	tip: "Use plaques and cases made for specific items, like masks and claws, even when the setup leaves them out." };
// The switches in the order both lists show them.
const FILL_SWITCHES = [FILL_UNIQUE, ...FILL_KINDS];
const FILL_ALL = 63;
// The switch a display goes by (core::FillSwitchOf).
const fillSwitch = (kind, unique) => (unique && (kind === "item" || kind === "case") ? FILL_UNIQUES : FILL_KINDS.find((k) => k.kind === kind)?.bit ?? 0);
// Whether the switches fill a display of this kind (`unique`: made for its own items).
const fillTakes = (mask, kind, unique) => !!(mask & fillSwitch(kind, unique));
const FILL_TIMING = [
	{ value: false, label: "Auto-fill during sorting", tip: "Deposit and Sort all fill these displays. You can also fill them yourself at any time." },
	{ value: true, label: "Fill now only", tip: "Skip these during Deposit and Sort all. Use Fill now on a display or Redress on a mannequin." },
];
const manualOnly = (d) => fillTakes(store.displays?.homeManualFill ?? store.displays?.globalManualFill ?? 0, d.inCase ? "case" : d.kind, d.unique);

// Both masks belong to the home, even for types absent in the current room. Only show differences.
function fillChanges(displays, mode, manual) {
	const enabled = displays.globalFill;
	const timing = displays.globalManualFill ?? 0;
	const changes = new Map();
	for (const k of FILL_SWITCHES) {
		if (!(((mode ^ enabled) | (manual ^ timing)) & k.bit)) continue;
		const only = !!(timing & k.bit);
		const next = enabled & k.bit ? FILL_TIMING[only ? 1 : 0].label : mode & k.bit ? "By hand"
			: only ? "Fill now only if enabled" : "Auto-fill if enabled";
		changes.set(k, next);
	}
	return changes;
}

function FillResetNote({ changes }) {
	if (!changes.size) return "These choices already match. This home will follow future changes in Settings › Displays.";
	return html`This home will follow Settings › Displays.
		<span class="fill-changes">${[...changes].map(([k, next]) => html`<span class="fill-change" key=${k.kind}>
			<span>${k.label}</span><span>${next}</span></span>`)}</span>`;
}

// Turning a type off leaves its timing intact, ready for the next time it's enabled.
function FillRule({ k, mode, manual, onEnable, onTiming, defaultValue }) {
	const enabled = !!(mode & k.bit);
	const { dim } = settingDim(useContext(SettingsSection), k.label);
	const change = defaultValue ? `Changed for this home. Default is ${defaultValue}.` : "";
	return html`<div class=${"fill-rule" + (defaultValue ? " fill-local" : "")}>
		<${Toggle} kind=${k.kind} label=${k.label} on=${enabled} ariaLabel=${change ? `${k.label}. ${change}` : undefined}
			tip=${change ? `${change} ${k.tip}` : k.tip}
			onChange=${(on) => onEnable(on ? mode | k.bit : mode & ~k.bit)} />
		<div class=${"fill-timing" + dim}>${enabled ? html`<${Dropdown} label=${k.label + " fill timing"} shown=${false} options=${FILL_TIMING} value=${!!(manual & k.bit)}
			tip=${FILL_TIMING[manual & k.bit ? 1 : 0].tip} onChange=${(only) => onTiming(only ? manual | k.bit : manual & ~k.bit)} />`
			: html`<span class="muted fill-state">By hand</span>`}</div></div>`;
}
// The set in a few words: "All", "None", "Uniques · Racks", "3 kinds"; `shown` limits it to the switches a home has.
function fillText(mask, shown = FILL_SWITCHES) {
	const on = shown.filter((k) => mask & k.bit);
	if (!on.length) return "None";
	if (on.length === shown.length) return "All";
	return on.length <= 2 ? on.map((k) => k.short).join(" · ") : `${on.length} kinds`;
}

// Why the home's switches leave this display out, or null. A learned display is the player's: Put back works whatever
// the switches say.
function fillBlocked(d) {
	if (d.learned) return null;
	const ds = store.displays;
	const mode = ds ? (ds.homeFill ?? ds.globalFill) : FILL_ALL;
	if (!mode) return "Display filling is off in this home";
	// A rack slot inside a display case goes by the Display cases switch.
	const kind = d.inCase ? "case" : d.kind;
	if (kind && !fillTakes(mode, kind, d.unique)) {
		return `Filling is off for ${(d.unique && (kind === "item" || kind === "case") ? "uniques" : FILL_KINDS.find((k) => k.kind === kind)?.label ?? "this kind").toLowerCase()}`;
	}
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

// Piece by piece (the plugin's DisplayRow::pieces): what a learned display holds as the player placed it, or a mannequin's
// outfit. Each piece with its own icon and full name, and where it is now: on the display, on you or in a container
// (available), or missing (said plainly and quietly: it is simply not here, and Put back or Redress skips it). No
// tooltip-only names. More than five fold under one row with the count, folded or open as the player left it.
const pieceWhere = (p) => (p.state === "on" ? "On it" : p.state === "have" ? (!p.where ? "Available" : p.where === "on you" ? "On you" : `In ${p.where}`) : "Missing");
function pieceCounts(d) {
	const pieces = d.pieces ?? [];
	const n = (state) => pieces.filter((p) => p.state === state).length;
	return { total: pieces.length, on: n("on"), have: n("have"), missing: n("missing") };
}
function pieceSummary(c) {
	return [c.on ? `${c.on} on it` : "", c.have ? `${c.have} available` : "", c.missing ? `${c.missing} missing` : ""].filter(Boolean).join(" · ");
}
function Pieces({ d, label }) {
	const pieces = d.pieces ?? [];
	// A search can reveal a single folded list without changing how other displays open.
	const [open, setExpanded] = useState(() => store.prefs["pieces.open"] === true || (d.ref === revealPiece?.ref && pieces.some((p) => p.name === revealPiece.name)));
	const setOpen = (next) => { setExpanded(next); savePref("pieces.open", next, false); };
	const button = useRef(null);
	const fold = pieces.length > 5;
	useLayer(fold && open, () => { setOpen(false); focusAfterRender(button); });
	if (!pieces.length) return null;
	const list = html`<div class="held-list piece-list" data-display=${d.ref}>${pieces.map((p, i) => html`<div key=${i} class=${"held piece " + (p.state ?? "target")} data-piece=${p.state}>
		<${HeldMark} icon=${p.icon} p=${null} /><span class="grow">${p.name}</span>${p.state ? html`<span class="piece-where">${pieceWhere(p)}</span>` : null}</div>`)}</div>`;
	if (!fold) return html`<div class="pieces"><div class="line"><span class="label">${label}</span></div>${list}</div>`;
	return html`<button ref=${button} class="btn disclosure setting piece-summary" aria-expanded=${open} onClick=${() => setOpen(!open)}>
			<span class="grow">${label}</span><span class="muted num">${pieceSummary(pieceCounts(d))}</span><span class="chevron" aria-hidden="true"></span></button>
		${open ? list : null}`;
}

// A learned display's Put back (the plugin's FillDisplay on a learned display): what it says it will do, or why it can't.
function putBack(d) {
	const c = pieceCounts(d);
	const lacking = c.have + c.missing;
	if (!lacking) return null;
	return { text: c.have && c.missing ? `Put back · ${c.have} of ${lacking} available` : "Put back",
		blocked: c.have ? null : lacking === 1 ? "It is not on you or in your stash" : "None of them is on you or in your stash" };
}

// The Auto-fill switch's mark on a learned display: it is off because the player placed what it holds.
const learnedMark = (d) => (d.learned ? html`<span class="learned-mark" data-learned="" data-tip=${TIPS.learnedDisplay}>Learned</span>` : null);

function DisplayCard({ ctx, inManager }) {
	const d = displayOf(ctx);
	const [picker, setPicker] = useState(false);
	const [requested] = useState(() => revealPiece?.ref === d.ref ? revealPiece.name : null);
	const [holdsOpen, setHoldsOpen] = useState(() => !!requested && heldNames(d).includes(requested));
	const ref = d.ref;
	// Learned (placed by hand): Auto-fill is off for it, what it holds is listed piece by piece, Put back restores it.
	const learned = !!d.learned;
	const autoOn = d.used && !learned;
	const back = learned && d.available && !dressWhy(d) ? putBack(d) : null;
	const why = autoOn && !d.full ? fillWhy(d) : null;
	const canTake = d.available && d.full && d.kind === "item";
	// From the hotkey a plaque's one item rides on its verb ("Take down Golden Claw") instead of a Holds line.
	const takeName = !inManager && canTake && d.holds && heldCount(d) === 1 ? heldNames(d)[0] : "";
	const canFill = autoOn && !d.full && !why;
	const holdsButton = useRef(null);
	const held = heldCount(d);
	// A search can land on an unplaced target as well as a held item. Read availability from
	// the current snapshot, never guess it from a name or the slot's fullness.
	const target = requested && !heldNames(d).includes(requested) && !d.pieces.some((p) => p.name === requested)
		? d.targets.find((p) => p.name === requested) ?? (d.madeFor.includes(requested) ? { name: requested } : null) : null;
	const holdsShown = !!d.holds && !d.empty && !takeName && (inManager || d.used || canTake) && d.kind === "bookshelf" && held >= 3;  // folded under an open picker too: opening one never unfolds the books
	useLayer(holdsOpen && holdsShown, () => { setHoldsOpen(false); focusAfterRender(holdsButton); });
	useEffect(() => { if (holdsOpen && !holdsShown) setHoldsOpen(false); });
	const placeName = !inManager && canFill && d.kind === "item" && d.madeFor.length === 1 ? d.madeFor[0] : "";
	const foot = html`
		${canFill ? html`<${Btn} kind="primary wrap" hotkey=${inManager ? undefined : "1"} tip=${TIPS.fillNow} icon="fill" onClick=${() => act("fillDisplay", { ref })}>${placeName ? html`Place ${placeName}` : "Fill now"}<//>` : null}
		${back ? html`<${Btn} kind="primary wrap" hotkey=${inManager ? undefined : "1"} tip=${TIPS.putBack} blocked=${back.blocked} icon="fill"
			onClick=${() => { if (!back.blocked) act("fillDisplay", { ref }); }}>${back.text}<//>` : null}
		${canTake ? html`<${Btn} kind="primary wrap" hotkey=${inManager ? undefined : "1"} icon="takeDown"
			onClick=${() => act("takeDown", { ref }, !inManager)}>${takeName ? `Take down ${takeName}` : "Take down"}<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="displays" sel=${ref} />`;
	// "Weapon Rack" says Rack already: the kind shows only when the name doesn't ("Book Shelf 2" says Bookshelf too).
	// A shield plaque is a set of racks the name already says: no kind.
	const bare = (t) => t.toLowerCase().replace(/[\s-]+/g, "");
	const kind = d.kindName && !d.plaque && !bare(d.name).includes(bare(d.kindName)) ? d.kindName : "";
	if (!inManager && dressWhy(d)) return html`<${Card} title=${d.name} meta=${[kind, areaMeta(d)].filter(Boolean).join(" · ")} nav=${nav}>
		<div class="reason">${dressWhy(d)}</div><//>`;
	const left = inManager ? null : fillBlocked(d);
	const note = inManager ? (d.used && !d.full ? dressWhy(d) : null) ?? (ctx.barHidden ? fillBlocked(d) : null) : why;
	return html`<${Card} title=${d.name} meta=${[kind, areaMeta(d)].filter(Boolean).join(" · ")} foot=${foot} nav=${nav}>
		${!d.available ? html`<div class="reason">${dressWhy(d) ?? "Not built yet"}</div>` : note || left ? html`<div class="muted note">${note || left}</div>` : null}
		${left ? null : html`<${DisplayUse} d=${d} first=${!inManager && !canFill && !canTake && !back} on=${autoOn}
			onChange=${(on) => { if (!on) setPicker(false); act("setDisplayUsed", { ref, on }); }} />`}
		${learned ? html`<${Pieces} d=${d} label="Placed by hand" />` : null}
		${autoOn && d.choices.length && !left ? html`<${Categories} patterns=${d.categories} choices=${d.choices} filters=${true} place=${ref} open=${picker} setOpen=${setPicker} none=${d.plaque ? "Any weapon or shield" : ANY_KIND[d.kind]}
			onToggle=${(pattern) => act("toggleDisplayCategory", { ref, pattern })} onApply=${(add, remove) => act("changeDisplayCategories", { ref, add, remove })} />` : null}
		${target ? html`<${Pieces} d=${ { ref, pieces: [target] } } label=${d.kind !== "rack" ? "Made for" : d.only ? "Only" : "Prefers"} />` : null}
		${!target && !left && !learned && !placeName && d.kind === "item" && (d.used || inManager) && d.madeFor.length && !d.madeFor.includes(d.holds) ? html`<${Line} label="Made for"><span class="value wrap">${d.madeFor.join(", ")}</span><//>` : null}
		${!left && autoOn && d.takes && !(target && d.takes.includes(requested)) && !d.choices.length && !(d.kind === "item" && d.madeFor.length) ? html`<${Line} label="Takes"><span class="value wrap">${d.takes}</span><//>` : null}
		${!learned && d.holds && !d.empty && !takeName && (inManager || d.used || canTake) ? (holdsShown ? html`<button ref=${holdsButton} class="btn disclosure setting" aria-expanded=${holdsOpen} onClick=${() => setHoldsOpen(!holdsOpen)}>
			<span class="grow">Holds</span><span class="muted num">${ctx.match || plural(held, "title", "titles")}</span><span class="chevron" aria-hidden="true"></span></button>
			${holdsOpen ? html`<${HeldList} d=${d} />` : null}`
			: html`<div class="holds"><div class="line"><span class="label">Holds</span></div><${HeldList} d=${d} /></div>`) : null}
		<${MarkToggle} d=${d} inManager=${inManager} />
	<//>`;
}

function SetPicker({ current, currentName, onChoose, onClose }) {
	const [query, setQuery] = useState("");
	useLayer(true, onClose);
	const [every, setEvery] = useState(false);
	useEffect(() => { send({ t: "refresh", what: "sets", all: false }); }, []);  // each time: what the player owns changes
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

// A name for what a mannequin wears: the words its pieces' names start with ("Dawnguard Heavy" from "Dawnguard Heavy
// Armor", "Dawnguard Heavy Helmet"), else "Outfit"; " 2", " 3"... while a saved outfit has it.
function outfitSuggestion(names, taken) {
	const words = names.map((n) => n.split(/\s+/));
	const common = [];
	for (let i = 0; words.length && words.every((w) => w.length > i + 1 && w[i].toLowerCase() === words[0][i].toLowerCase()); i++) common.push(words[0][i]);
	const base = common.join(" ") || "Outfit";
	let name = base;
	for (let n = 2; taken(name); n++) name = `${base} ${n}`;
	return name;
}

// The mannequin's outfits (core/Outfit.h; the user's ask, 2026-12-10: "like the advanced filters, these can be saved to be
// reused"). Opened by Outfit under the dressing mode, as the set picker is. Its outfit's pieces are on the card (Pieces),
// never only here: the picker holds the choices. Rows: what it wears now (to keep), then the saved outfits (Outfits.json,
// every home), each with its piece count, the pieces in its tip. A saved row's pencil (hover or focus) renames it where it
// stands, with the bin to delete it (asks first: the outfit leaves the list, every mannequin keeps its pieces). At the
// foot, New outfit names what it wears and saves it; Name this outfit (its own outfit, worn or not) saves its pieces. A
// choice goes to `onChoose({ask, run})`, which asks first when it clears something. (2026-12-11: it showed only "Its
// outfit" again when the mannequin wore nothing and no outfit was saved, an empty-looking box.)
function OutfitPicker({ d, mode, onChoose, onClose }) {
	const outfits = store.displays?.outfits ?? [];
	const problem = store.displays?.outfitsProblem;
	const backup = store.displays?.outfitsBackup;
	const worn = heldNames(d);
	const ref = d.ref;
	const [editing, setEditing] = useState(null);  // the id being renamed, or "new"
	const [text, setText] = useState("");
	const [deleting, setDeleting] = useState(null);  // the outfit whose Delete asks
	const box = useRef(null);
	const field = useRef(null);
	const focusRow = (sel) => requestAnimationFrame(() => (box.current?.querySelector(sel) ?? box.current?.querySelector(".opt"))?.focus());
	const rowSel = (id) => (id === "new" ? "[data-new-outfit]" : `[data-outfit="${CSS.escape(id)}"]`);
	useLayer(true, onClose);
	const stopEdit = () => { const id = editing; setEditing(null); focusRow(rowSel(id)); };
	useLayer(!!editing, stopEdit);
	useLayoutEffect(() => { if (editing) { field.current?.focus(); field.current?.select(); } }, [editing]);
	useLayoutEffect(() => { focusRow(".opt.current"); }, []);
	const fold = (t) => t.trim().toLowerCase();
	const taken = (name, self) => outfits.find((o) => o.id !== self && fold(o.name) === fold(name));
	// Why the name can't be saved (a disabled action says why): blank, taken, or the file is broken.
	const why = editing ? (problem === "broken" ? "Outfits.json has errors: restore its copy first" : !text.trim() ? "Name the outfit first"
		: taken(text, editing) ? `An outfit named ${taken(text, editing).name} already exists` : null) : null;
	const [flag, stop] = useBlocked(why ? { key: "name", text: why, focus: () => field.current?.focus() } : null);
	const save = () => {
		if (stop()) return;
		const name = text.trim();
		const id = editing;
		setEditing(null);
		if (id === "new") onChoose({ ask: `Save it as ${name}?`, run: () => act("saveOutfit", { ref, name }) });
		else { if (name !== outfits.find((o) => o.id === id)?.name) act("renameOutfit", { id, name }); focusRow(rowSel(id)); }
	};
	// Its own outfit (no name yet): it can be named and saved even while it wears none of it (its pieces are on the card).
	const own = mode === "outfit" && !d.outfitName && d.madeFor.length > 0;
	const wears = d.wearing && worn.length > 0;
	const startNew = () => { setText(outfitSuggestion(wears ? worn : d.madeFor, (n) => !!taken(n))); setEditing("new"); };
	const startRename = (o) => { setText(o.name); setEditing(o.id); };
	const count = (o) => (o.missing ? `${o.pieces.length} of ${plural(o.pieces.length + o.missing, "piece", "pieces")}` : plural(o.pieces.length, "piece", "pieces"));
	const nameField = html`<div class="opt outfit-edit"><${UiIcon} name="tag" /><input ref=${field} class="name-input" aria-label="Outfit name" value=${text}
			onInput=${(e) => setText(e.target.value)} onKeyDown=${(e) => { if (e.key === "Enter" && !e.repeat) { e.preventDefault(); save(); } }} />
		${editing !== "new" ? html`<${IconBtn} cls="name-edit" icon="trash" label="Delete" tip="Delete" onClick=${() => { const o = outfits.find((x) => x.id === editing); setEditing(null); setDeleting(o); }} />` : null}
		<button class=${"btn icon name-edit" + (why ? " blocked" : "")} aria-label="Save" aria-disabled=${why ? "true" : undefined} data-tip=${why ?? "Save · Enter"} onClick=${save}><${UiIcon} name="done" /></button>
		<${IconBtn} cls="name-edit" icon="close" label="Cancel" tip="Cancel · Esc" onClick=${stopEdit} /></div><${FlagReason} flag=${flag} />`;
	const keepNow = wears && (mode !== "outfit" || d.custom);
	return html`${deleting ? html`<${InlineConfirm} text=${`Delete ${deleting.name}?`} note="Mannequins keep what they wear." label="Delete" icon="trash"
			onYes=${() => { const id = deleting.id; setDeleting(null); act("deleteOutfit", { id }); focusRow(".opt"); }}
			onCancel=${() => { const id = deleting.id; setDeleting(null); focusRow(rowSel(id)); }} />` : null}
		<div class="picker outfit-picker" ref=${box}><div class="options">
			${problem ? html`<div class="picker-empty muted">${problem === "broken" ? "Outfits.json has errors" : "Outfits.json is missing"}${backup ? html` <${Btn} tip=${`Copy of ${backup}`} icon="restore" onClick=${() => act("restoreOutfits")}>Restore<//>` : null}</div>` : null}
			${keepNow ? html`<button class="opt" data-outfit-now="" data-tip=${worn.join(", ")} onClick=${() => onChoose({ ask: "Use what it wears?", run: () => act("rememberOutfit", { ref }) })}>
				<span class="name">What it wears</span><span class="count">${plural(worn.length, "piece", "pieces")}</span></button>` : null}
			${outfits.map((o) => editing === o.id ? html`<div key=${o.id}>${nameField}</div>` : html`<div key=${o.id} class="tree-row flat">
				<button class=${"opt" + (mode === "outfit" && d.outfitId === o.id ? " current" : "")} aria-current=${mode === "outfit" && d.outfitId === o.id ? "true" : undefined} data-outfit=${o.id} data-tip=${o.pieces.join(", ")}
					onClick=${() => (mode === "outfit" && d.outfitId === o.id ? onClose() : onChoose({ ask: `Use ${o.name}?`, run: () => act("useOutfit", { ref, id: o.id }) }))}>
					<span class="name">${o.name}</span><span class="count">${count(o)}</span></button>
				<button class="row-edit" aria-label=${`Rename ${o.name}`} data-tip="Rename or delete" onClick=${() => startRename(o)}><${UiIcon} name="rename" /></button></div>`)}
			${!outfits.length && !own && !keepNow && !wears && !problem ? html`<div class="picker-empty muted">No saved outfits</div>` : null}
			${wears || own ? (editing === "new" ? nameField : html`<button class="opt" data-new-outfit="" data-tip=${wears ? TIPS.newOutfit : TIPS.nameOutfit} onClick=${startNew}>
				<${UiIcon} name="add" /><span class="name">${wears ? "New outfit" : "Name this outfit"}</span></button>`) : null}
		</div></div>`;
}

function MannequinCard({ ctx, inManager }) {
	const d = displayOf(ctx);
	const [picker, setPicker] = useState(!!ctx.picker);
	const [outfitsOpen, setOutfitsOpen] = useState(false);  // the outfit picker, under the dressing mode as the set picker is
	const [cats, setCatsNow] = useState(false);
	const [pendingAuto, setPendingAuto] = useState(false);  // By category chosen, not applied until a category is
	const setCats = (on) => { setCatsNow(on); if (!on) setPendingAuto(false); };
	const setButton = useRef(null);
	const modeButton = useRef(null);
	const opener = useRef(null);
	const ref = d.ref;
	const mode = d.hasSet ? "set" : d.outfit ? "outfit" : "auto";
	// What the control shows: the mode whose picker is open (the set or outfit picker, or the categories By category waits
	// for), else the mode in force. So the open picker's mode is the one lit, and every other one closes it.
	const shownMode = picker ? "set" : outfitsOpen ? "outfit" : pendingAuto ? "auto" : mode;
	const openOutfits = () => { setPicker(false); setCats(false); opener.current = modeButton; setOutfitsOpen(true); };
	const closeOutfits = () => { setOutfitsOpen(false); setOutfitAsk(null); focusAfterRender(opener.current ?? modeButton); };
	const setMode = (m) => {
		// Back to the mode in force: close what is open, change nothing.
		if (m === mode) { setPicker(false); setCats(false); setOutfitsOpen(false); return; }
		if (m === "set") { setCats(false); setOutfitsOpen(false); opener.current = modeButton; setPicker(true); return; }
		if (m === "outfit") { openOutfits(); return; }
		setPicker(false);
		setOutfitsOpen(false);
		setCats(false);
		if (d.choices.length && !d.categories.length) { setCatsNow(true); setPendingAuto(true); }
		else applyAuto();
	};
	const applyAuto = () => { setPendingAuto(false); if (mode === "set") act("chooseSet", { ref, set: null }); else if (mode !== "auto") act("clearMode", { ref }); };
	const closeSet = () => { setPicker(false); focusAfterRender(opener.current ?? modeButton); };
	const [setAsk, setSetAsk] = useState(null);  // the set asked about
	const routingLoss = d.categories.length ? `Clears routing: ${routesText(d.categories, (p) => choiceLabel(d.choices.find((x) => x.pattern === p) ?? { pattern: p, label: patternName(p) }))}` : "";
	const outfitLoss = d.only && !d.hasSet && d.madeFor.length ? "Clears saved outfit" : "";
	const setLoss = d.hasSet ? `Clears set: ${d.setName || "chosen set"}` : "";
	const setLoses = routingLoss || outfitLoss;
	// An outfit clears the categories and the set (RememberMannequinOutfit, UseOutfit); the first category clears its outfit
	// (ToggleDisplayCategory). A choice in the outfit picker asks above its list, the list kept under it, dimmed.
	const [outfitAsk, setOutfitAsk] = useState(null);  // {ask, run}
	const outfitLoses = mode === "outfit" ? "" : routingLoss || setLoss;
	const runOutfit = (c) => { setOutfitAsk(null); setOutfitsOpen(false); focusAfterRender(modeButton); c.run(); };
	const chooseOutfit = (c) => (outfitLoses ? setOutfitAsk(c) : runOutfit(c));
	// Questions open in place (at their verb, or in place of the Dressing choice), pickers under what opened them.
	const [catAsk, setCatAsk] = useState(null);
	const useSet = (id) => { setSetAsk(null); setPicker(false); focusAfterRender(modeButton); act("chooseSet", { ref, set: id }); };
	const chooseSet = (id) => { if (id === d.set) { closeSet(); return; } if (setLoses) setSetAsk(id); else useSet(id); };
	const cancelSet = () => { const id = setAsk; setSetAsk(null); requestAnimationFrame(() => document.querySelector(`.picker .opt[data-set="${CSS.escape(id)}"]`)?.focus()); };
	const why = dressWhy(d);
	const key = keyCounter(inManager);
	const worn = heldNames(d);
	// Learned (dressed by hand): Auto-fill is off for it, its pieces are listed, Put back dresses it in them again.
	const learned = !!d.learned;
	const autoOn = d.used && !learned;
	const back = learned && d.available && !why ? putBack(d) : null;
	// Its outfit piece by piece (or what it learned): the pieces list says what it wears of them, so Wears only lists
	// pieces beside them (Custom).
	const listed = (d.pieces ?? []).length > 0 && (learned || mode === "outfit");
	const wearsAt = d.used || inManager;
	// Custom: it wears a piece its set or outfit would not put on (dressed by hand, or changed since). The next step is
	// right under what it wears: Keep outfit (what it wears becomes its outfit; from Set it asks, the set goes), or
	// Redress in the foot (its outfit back on).
	const customShown = autoOn && d.custom && (mode === "set" || mode === "outfit") && !picker && !outfitsOpen && !pendingAuto;
	const wearsShown = wearsAt && !!d.holds && d.wearing && worn.length > 0 && (!listed || customShown);
	// Redress in Outfit mode says what it will do: how many of its pieces it can put on, or why it can't.
	const outfitCount = !learned && mode === "outfit" && listed ? pieceCounts(d) : null;
	const reachable = outfitCount ? outfitCount.on + outfitCount.have : 0;
	const redressText = outfitCount && reachable && reachable < outfitCount.total ? `Redress · ${reachable} of ${outfitCount.total} available` : "Redress";
	const redressBlocked = outfitCount && !reachable && !d.wearing ? (outfitCount.total === 1 ? "Its piece is not on you or in your stash" : "None of its pieces is on you or in your stash") : null;
	const keep = () => (mode === "set" ? confirmBox(`Keep what it wears as its outfit?\n${setLoss}.`, "Keep outfit", () => act("rememberOutfit", { ref }), null, false, { icon: "remember" })
		: act("rememberOutfit", { ref }));
	const saved = d.only && !d.hasSet ? d.madeFor : [];
	// Return to stash while Auto-fill is on would be undone by the next Deposit: it waits for Auto-fill off, and says so.
	const autoFillRow = useRef(null);
	const canRedress = autoOn && !why && !fillBlocked(d);
	const willRefill = canRedress && !manualOnly(d);
	// The reason goes when the card moves on (another mode, a picker opened or closed): `row` is what the card shows.
	const [stashFlag, stopStash] = useBlocked(willRefill ? { key: "autofill", text: TIPS.stashArmorAutoFill, row: `${shownMode}|${picker}|${outfitsOpen}|${cats}`,
		focus: () => autoFillRow.current?.querySelector("button")?.focus() } : null);
	// Return to stash asks first (the user's ask): it undresses the mannequin. At its verb.
	const stashArmor = () => {
		if (stopStash()) return;
		const pieces = heldCount(d);
		confirmBox(`Return ${plural(pieces, "armor piece", "armor pieces")} to your containers?`, "Return to stash", () => act("stashArmor", { ref }), null, false, { icon: "deposit" });
	};
	const foot = html`
		${canRedress ? html`<${Btn} kind="primary wrap" hotkey=${key()} tip=${TIPS.redress} blocked=${redressBlocked} icon="dress" onClick=${() => { if (!redressBlocked) act("redress", { ref }); }}>${redressText}<//>` : null}
		${back ? html`<${Btn} kind="primary wrap" hotkey=${key()} tip=${TIPS.putBackOutfit} blocked=${back.blocked} icon="dress" onClick=${() => { if (!back.blocked) act("fillDisplay", { ref }); }}>${back.text}<//>` : null}
		${!why ? html`<${Btn} kind=${autoOn || back ? "" : "primary"} hotkey=${key()} tip=${TIPS.dressByHand} icon="hanger" onClick=${() => act("dressByHand", { ref }, true)}>Dress by hand<//>` : null}
		${d.available && d.wearing && !why ? html`<${Btn} hotkey=${key()} tip=${TIPS.stashArmor} blocked=${willRefill ? TIPS.stashArmorAutoFill : null} icon="deposit" onClick=${stashArmor}>Return to stash<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="displays" sel=${ref} />`;
	if (!inManager && why) return html`<${Card} title=${d.name} meta=${areaMeta(d)} nav=${nav} wide=${true}><div class="reason">${why}</div><//>`;
	// The set picker opens under the dressing mode, as the category picker does under its chips.
	// A set that clears something asks above the list it was picked from; the list stays, dimmed.
	const askedSet = (store.sets?.sets ?? []).find((s) => s.id === setAsk)?.name ?? "this set";
	const setBlock = picker ? html`${setAsk ? html`<${InlineConfirm} text=${`Use ${askedSet}?`} note=${setLoses + "."} label="Use set" icon="dress"
			onYes=${() => useSet(setAsk)} onCancel=${cancelSet} />` : null}
		<div class="set-picker-body"><${SetPicker} current=${d.set} currentName=${d.setName} onChoose=${chooseSet} onClose=${closeSet} /></div>` : null;
	// The outfit picker opens under the dressing mode; a choice that clears something asks above its list.
	const outfitBlock = outfitsOpen ? html`${outfitAsk ? html`<${InlineConfirm} text=${outfitAsk.ask} note=${outfitLoses + "."} label="Use outfit" icon="remember"
			onYes=${() => runOutfit(outfitAsk)} onCancel=${() => setOutfitAsk(null)} />` : null}
		<div class="set-picker-body"><${OutfitPicker} d=${d} mode=${mode} onChoose=${chooseOutfit} onClose=${closeOutfits} /></div>` : null;
	// By category picked from Set or Outfit: the category picker opens under the dressing mode, and the first category
	// applies it (asking first when it clears a set or a saved outfit).
	const pickCat = (change) => { setCatAsk(null); setCats(false); focusAfterRender(modeButton); act("changeDisplayCategories", { ref, ...change }); };
	const cancelCat = () => { setCatAsk(null); requestAnimationFrame(() => document.querySelector(".picker .picker-exit.commit")?.focus()); };
	const catName = (p) => choiceLabel(d.choices.find((x) => x.pattern === p) ?? { pattern: p, label: patternName(p) });
	const pendingCats = cats && pendingAuto && d.choices.length ? html`
		${catAsk ? html`<${InlineConfirm} text=${catAsk.add.length === 1 ? `Use ${catName(catAsk.add[0])}?` : "Use these categories?"} note=${(mode === "set" ? setLoss : outfitLoss) + "."}
			label="Use" icon="dress" onYes=${() => pickCat(catAsk)} onCancel=${cancelCat} />` : null}
		<div><${Categories} patterns=${d.categories} choices=${d.choices} open=${true} setOpen=${setCats} exitLabel="Cancel" refocus=${'.dropdown-trigger[aria-label="Dressing"]'}
		onApply=${(add, remove) => { if ((mode === "outfit" && outfitLoss) || (mode === "set" && setLoss)) { setCatAsk({ add, remove }); return false; } pickCat({ add, remove }); }} /></div>` : null;
	const left = inManager ? null : fillBlocked(d);
	return html`<${Card} title=${d.name} meta=${areaMeta(d)} foot=${foot} nav=${nav} wide=${true}>
		${why || left || (inManager && ctx.barHidden && fillBlocked(d)) ? html`<div class="muted note">${why || left || fillBlocked(d)}</div>` : null}
		${left ? null : html`<div class="auto-fill" ref=${autoFillRow}><${DisplayUse} d=${d}
			on=${autoOn} onChange=${(on) => { if (!on) { setPicker(false); setCats(false); setOutfitsOpen(false); } act("setDisplayUsed", { ref, on }); }} /><${FlagReason} flag=${stashFlag} /></div>`}
		${learned ? html`<${Pieces} d=${d} label="Dressed by hand" />` : null}
		${autoOn ? html`
			<${Dropdown} label="Dressing" first=${true} buttonRef=${modeButton} value=${shownMode} onChange=${setMode} options=${[{ value: "auto", label: "By category", tip: TIPS.dressByCategory },
				{ value: "set", label: "Set", tip: TIPS.dressSet,
					onReselect: () => { opener.current = modeButton; setPicker(true); } },
				...(d.available && d.wearing) || mode === "outfit" || store.displays?.outfits?.length ? [{ value: "outfit", label: "Outfit", tip: TIPS.dressOutfit, onReselect: openOutfits }] : []]} />
			${shownMode === "set" && !picker ? html`<button class="btn disclosure setting" data-tip=${TIPS.dressSet} onClick=${() => { opener.current = modeButton; setPicker(true); }}>
				<span class="grow">Armor set</span><span class="num">${d.setName || "Chosen set"}</span><span class="chevron" aria-hidden="true"></span></button>` : null}
			${shownMode === "outfit" && !outfitsOpen && saved.length ? html`<button class="btn disclosure setting" data-outfit-row="" data-tip=${TIPS.outfitRow} onClick=${openOutfits}>
				<span class="grow">${d.outfitName || "Its outfit"}</span><span class="muted num">${listed ? "Change" : plural(saved.length, "piece", "pieces")}</span><span class="chevron" aria-hidden="true"></span></button>` : null}
			${shownMode === "outfit" && !outfitsOpen && listed ? html`<${Pieces} d=${d} label="Pieces" />` : null}
			${setBlock}${outfitBlock}${pendingCats}
			${mode === "auto" && !picker && !outfitsOpen && !pendingCats && d.choices.length ? html`<${Categories} patterns=${d.categories} choices=${d.choices} filters=${true} place=${ref} open=${cats} setOpen=${setCats} none=${ANY_KIND[d.kind]}
				onToggle=${(pattern) => act("toggleDisplayCategory", { ref, pattern })} onApply=${(add, remove) => act("changeDisplayCategories", { ref, add, remove })} />` : null}` : null}
		${wearsShown ? html`<div class="wears"><div class="line"><span class="label">Wears</span>${customShown ? html`<span class="custom-mark" data-custom="" data-tip=${TIPS.customOutfit}>Custom</span>` : null}</div>
			<${HeldList} d=${d} />
			${customShown && d.available && !why ? html`<div class="save-row"><${Btn} tip=${mode === "set" ? TIPS.keepOutfitSet : TIPS.keepOutfit} icon="remember" onClick=${keep}>Keep outfit<//></div>` : null}</div>` : null}
		<${MarkToggle} d=${d} inManager=${inManager} />
	<//>`;
}

// ---- Manager -------------------------------------------------------------------------------------------------

function NoMatches({ what }) {
	// A filtered-out row has no actions. Give the whole pane one way back to the list.
	const clear = () => set({ gs: { q: "", wide: false }, focusSearch: "focus" });
	return html`<div class="manager-main"><div class="rail-empty"><div role="status">No matching ${what}</div>
		<${Btn} icon="close" onClick=${clear}>Clear<//></div></div>`;
}

// A rail row's marks: its first three categories; those that match nothing here share one warning mark.
function railMarks(patterns) {
	const top = patterns.filter((p) => !patterns.some((o) => covers(o, p)));
	const first = top.find(matchesNothing);
	return top.filter((p) => p === first || !matchesNothing(p)).slice(0, 3);
}

function Rail({ groups, sel, onSelect }) {
	const marks = groups.some((g) => g.items.some((it) => it.dots?.length || it.logo));
	// The manager's search (§4.5): a container it doesn't find dims, a heading with none it finds too.
	const found = searchNow();
	return html`<div class="rail">
		<div class="rail-list">${groups.map((g) => html`<div key=${g.name}>
			${g.name && !g.items.every((it) => it.name.toLowerCase().includes(g.name.toLowerCase())) ? html`<div class=${"group" + (found && !g.items.some((it) => found.keys.has("c:" + it.ref)) ? " gs-dim" : "")}><span>${g.name}</span></div>` : null}
			${g.items.map((it) => html`<button key=${it.ref} class=${"item" + (sel === it.ref ? " on" : "") + (it.wrap && it.sub ? " match" : "") + dimUnless("c:" + it.ref, found)} aria-current=${sel === it.ref}
				onClick=${() => onSelect(it.ref)}><span class="name">${hi(it.name, found)}${it.aimed ? html`<span class="aimed"> · looking at</span>` : null}</span>
				${it.sub ? html`<span class=${"sub" + (it.warn ? " warn" : "")}>${it.sub}</span>` : null}
				${marks && (it.logo || it.dots?.length || !it.sub) ? html`<span class=${"mark" + (store.icons?.size ? " icons" : "")}>${it.logo ? html`<span class="tip" data-tip="Master"><span class="icon-slot" aria-hidden="true"><img class="logo-mark" src="img/logo-small.png" alt="" /></span></span>` : null}${(it.dots ?? []).map((p) => html`<span key=${p} class="tip" data-tip=${it.sell ? "Sell chest" : matchesNothing(p) ? `${patternName(p)} · ${unresolvedTip(p)}` : patternName(p)}><${Mark} p=${p} /></span>`)}</span>` : null}</button>`)}
		</div>`)}</div></div>`;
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
		: rows[0]?.ref ?? null;
	// A changed filter with no results must not leave actions for a hidden row in the detail pane.
	shown.current = sel;
	if (sel) savePref(`sel.${store.tab}`, sel, null);  // the manager reopens on it (the hotkey's long press, a hand-off)
	return sel;
}

function visibleSelection(groups, current) {
	const rows = [...groups.values()].flat();
	return (rows.find((row) => row.ref === store.sel) ?? rows.find((row) => row.ref === current) ?? rows[0])?.ref;
}

const LEARNED_FILTER = [
	{ value: "all", label: "All", uiIcon: "learned" },
	{ value: "learned", label: "Learned", uiIcon: "learned", tip: "Containers with learned items" },
	{ value: "not-learned", label: "Not learned", uiIcon: "unused", tip: "Containers with no learned items" },
];

// The Containers tab's narrowing for the search bar scoped to it: text match plus Learned / Not learned.
function containerFilters() {
	const home = store.home;
	const containers = home?.containers ?? [];
	const q = scopedQuery("containers").trim().toLowerCase();
	const on = scopedTo("containers");
	const tree = q ? categoryTree() : null;
	const textHit = (row) => {
		if (!q) return true;
		const nameList = [...row.patterns.map(patternName), ...(tree ? tree.nodes.filter((n) => row.patterns.some((p) => patternMatches(p, n.id))).map((n) => n.name) : [])];
		return row.label.toLowerCase().includes(q) || nameList.join(", ").toLowerCase().includes(q) || barFinds("c:" + row.ref);
	};
	const matched = containers.filter(textHit);
	const learnedNow = (on ? choiceSet(store.gs.learned) : NO_CHOICE).filter((v) => v === "learned" || v === "not-learned");
	const learnedCount = matched.filter((r) => r.learned > 0).length;
	const notLearnedCount = matched.length - learnedCount;
	const counts = { all: matched.length, learned: learnedCount, "not-learned": notLearnedCount };
	const visible = new Set();
	for (const row of matched) {
		const isLearned = row.learned > 0;
		if (!learnedNow.length || (isLearned && learnedNow.includes("learned")) || (!isLearned && learnedNow.includes("not-learned"))) {
			visible.add(row.ref);
		}
	}
	const learnedOptions = LEARNED_FILTER.map((o) => ({ ...o, count: counts[o.value], disabled: !counts[o.value] && o.value !== "all" }));
	return { matched, learnedNow, learnedOptions, visible };
}

function ContainersTab({ cf }) {
	const home = store.home;
	const changing = !!store.changingMaster;
	const closeChange = () => {
		if (store.changeFrom === "card") { store.changeFrom = null; set({ changingMaster: false, view: "card" }); requestAnimationFrame(() => document.querySelector(".card-head .head-action")?.focus()); return; }
		set({ changingMaster: false }); requestAnimationFrame(() => document.querySelector(".detail .change-master")?.focus());
	};
	useLayer(changing, closeChange);
	useEffect(() => () => { store.changingMaster = false; }, []);
	const masterRef = containerByRef(home, store.awaitMaster)?.master ? store.awaitMaster : null;
	useEffect(() => {
		if (!masterRef) return;
		store.awaitMaster = null;
		set({ view: "card", ctx: { ...store.ctx, kind: "home", ref: masterRef }, sel: masterRef });
		requestAnimationFrame(focusFirst);
	}, [masterRef]);
	const filter = scopedQuery("containers");
	const learnedKey = cf ? cf.learnedNow.join(",") : "";
	const filterKey = filter + "|" + learnedKey;
	const shown = useRef(null);
	const track = useRef({ filter: filterKey, sel: store.sel });
	const q = filter.trim().toLowerCase();
	const groups = new Map();
	const tree = q ? categoryTree() : null;
	const aimed = home.containers[home.aimedRow]?.ref;
	for (const row of home.containers) {
		if (cf && !cf.visible.has(row.ref)) continue;
		const nameList = [...row.patterns.map(patternName), ...(q && tree ? tree.nodes.filter((n) => row.patterns.some((p) => patternMatches(p, n.id))).map((n) => n.name) : [])];
		const names = nameList.join(", ");
		if (!cf && q && !(row.label.toLowerCase().includes(q) || names.toLowerCase().includes(q) || barFinds("c:" + row.ref))) continue;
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
		// The master's logo and the sell chest's icon say the role (their tooltips name it), so those rows don't repeat
		// it in words; a sell chest without an icon (icons off, a colour dot) still reads "Sell". Without its own mark it
		// shows the All icon, which no other row shows (an Everything container has no mark), named by its tooltip.
		const sellIcon = !!store.icons?.has("@sell");
		const sellMarked = sellIcon || !!iconOf("*");
		groups.get(area).push({ ref: row.ref, name: canRecover(row) ? recoveryName(row) : row.label, warn, aimed: row.ref === aimed, wrap: row.available ? !!via : row.wasAvailable, logo: role === "master" && row.available, sell: role === "sell", dots: (!via || sellIcon) && row.available && role === "sell" ? [sellIcon ? "@sell" : "*"] : !via && row.available && role === "sorted" && !row.patterns.includes("*") ? railMarks(row.patterns) : [],
			sub: !row.available ? containerStatus(row)
				: role === "master" ? "" : role === "off" ? (via ? `Off · ${via.text}` : "Off") : role === "sell" ? [sellMarked ? "" : "Sell", via ? via.text : row.patterns.includes("*") ? "Everything" : ""].filter(Boolean).join(" · ") : role === null ? "Not set up" : via ? via.text : row.patterns.includes("*") ? "Everything" : row.patterns.length || row.forms ? "" : (row.learned ? `${row.learned}\u00a0learned` : "No categories") });
	}
	const sel = stableSelection(shown, track, groups, filterKey, (ref) => home.containers.some((r) => r.ref === ref));
	const row = home.containers.find((r) => r.ref === sel);
	const master = row?.master ? row : null;
	if (changing && master) return html`<div class="manager-main"><div class="detail change-master-pane"><${Card} title="Choose the new master" meta=${`Now ${master.label}`}
		action=${html`<${BackBtn} kind="head-action" to=${master.label} onClick=${closeChange} />`}><${ChangeMaster} current=${master} onDone=${() => set({ changingMaster: false })} /><//></div></div>`;
	if (!row && (q || learnedKey)) return html`<${NoMatches} what="containers" />`;
	const orphanUnused = (home.learned ?? []).filter((l) => l.unused && !home.containers.some((c) => c.ref === l.container)).length;
	return html`<div class="manager-main">
		${store.detailSolo ? null : html`<${Rail} groups=${[...groups].map(([name, items]) => ({ name: groups.size > 1 ? name : "", items }))} sel=${sel}
			onSelect=${(ref) => { shown.current = ref; set({ sel: ref }); }} />`}
		<div class=${"detail" + (store.detailSolo ? " solo" : "")}>${row ? html`<${ContainerCard} key=${row.ref} row=${row} inManager=${true}
				railArea=${groups.size > 1 && (groups.get(row.area || home.hereArea || "") ?? []).some((it) => it.ref === row.ref) ? row.area : null} />`
			: html`<div class="empty">No containers</div>`}
			${orphanUnused ? html`<div class="line orphan-learned"><span class="grow muted">${plural(orphanUnused, "unused learned item", "unused learned items")} from removed or unmanaged containers</span>
				<${Btn} icon="forget" onClick=${() => confirmBox(`Forget ${plural(orphanUnused, "unused learned item", "unused learned items")}?\nThey go by category again.`, "Forget unused", () => act("forgetStale", {}))}>Forget unused<//></div>` : null}</div></div>`;
}

// A display's states, in the Status filter's order: the value is its mark's name (UI_ICONS), the rail shows the same
// mark and name (displayState), so the filter's list is the legend.
const SHOW = [{ value: "all", label: "All", uiIcon: "status" },
	{ value: "full", label: "Full", uiIcon: "full", tip: "In use, with everything it takes" },
	{ value: "partial", label: "Partly filled", uiIcon: "partial", tip: "In use, with room for more" },
	{ value: "empty", label: "Empty", uiIcon: "empty", tip: "In use, nothing on it yet" },
	{ value: "learned", label: "Learned", uiIcon: "learned", tip: "Placed by hand: Dova Stash puts your items back and never puts anything else on it" },
	{ value: "not-learned", label: "Not learned", uiIcon: "status", tip: "Not placed by hand (auto-fill, unused or off)" },
	{ value: "unused", label: "Not used", uiIcon: "unused", tip: "Not in this home's setup, or a kind it doesn't fill" },
	{ value: "off", label: "Off", uiIcon: "struck", tip: "Turned off on its card" },
	{ value: "problem", label: "Can't fill", uiIcon: "blocked", tip: "In use, but not built yet or in another area" }];
// The marks drawn in a state's colour (style.css .mark-*): used in the accent, Can't fill in the warning colour.
const STATE_MARKS = new Set(SHOW.map((o) => o.uiIcon).filter((n) => n !== "status"));
// "Used" from before the states split: any used state.
const showValues = (v) => v.flatMap((c) => (c === "used" ? ["full", "partial", "empty"] : [c]));

// A display's state, its mark and its tooltip ("Used · 2 of 3 filled"). `why`: why it can't fill, or "".
function displayState(row, why) {
	const used = (text) => "Used · " + text;
	if (row.learned) {
		const missing = (row.pieces ?? []).filter((p) => p.state !== "on").length;
		return { state: "learned", tip: "Learned · " + (row.putBack ? "from a template, put back at the next fill" : missing ? `${missing} missing` : "as you placed it") };
	}
	if (!row.used) return row.ignored ? { state: "off", tip: "Off · turned off on its card" } : { state: "unused", tip: "Not used" };
	if (!row.full && why) return { state: "problem", tip: `Can't fill · ${why}` };
	// What it holds, counted where the page knows the room (a display case's or a shield plaque's slots), else a
	// bookshelf's books and a mannequin's pieces; a one-item display says no number.
	const slots = row.isCase ? row.slots.length : row.plaque ? row.slots?.length ?? 0 : 0;
	const filled = row.isCase ? row.slots.filter((s) => s.full).length : heldCount(row);
	const noun = row.kind === "bookshelf" ? ["book", "books"] : row.kind === "mannequin" ? ["piece", "pieces"] : null;
	const count = slots > 1 ? `${Math.min(filled, slots)} of ${slots} filled` : filled && noun ? `${filled} ${filled === 1 ? noun[0] : noun[1]}` : "";
	if (row.full) return { state: "full", tip: used(slots > 1 ? count : ["full", count].filter(Boolean).join(" · ")) };
	if (row.empty) return { state: "empty", tip: used("empty") };
	return { state: "partial", tip: used(slots > 1 ? count : ["partly filled", count].filter(Boolean).join(" · ")) };
}

// Why a display can't fill, for its state: a row from the plugin says where it stands, one from an older snapshot counts as
// here, loaded and available.
const displayWhy = (row) => dressWhy({ ...row, here: row.here ?? true, loaded: row.loaded ?? true, available: row.available ?? true });
// A display's mark (SHOW) and its tooltip, as the Displays rail and display-name results show it.
function displayRing(row) {
	const s = displayState(row, row.used && !row.full ? displayWhy(row) : "");
	return { state: s.state, icon: SHOW.find((o) => o.value === s.state).uiIcon, tip: s.tip };
}
function StateMark({ ring, warn, named }) {
	return html`<span class=${"row-status" + (warn ? " warn" : "")} role="img" aria-label=${ring.tip} data-tip=${named && ring.hint || ring.tip}><${UiIcon} name=${ring.icon} /></span>`;
}

// In an item result the ring belongs to that piece. A mannequin counts as full with just its boots on.
function pieceRing(piece) {
	if (piece.state === "on") return { icon: "full", tip: "On it", label: "On it", hint: "Already on this display" };
	if (piece.state === "have") return { icon: "partial", tip: piece.where ? `Available · ${pieceWhere(piece)}` : "Available", label: "Available", hint: piece.where ? pieceWhere(piece) : "On you or in storage" };
	if (piece.state === "missing") return { icon: "empty", tip: "Missing", label: "Missing", hint: "Not on you or in storage" };
	return null;  // A name alone (e.g. an unloaded display) doesn't establish availability.
}

const ITEM_MARKS = ["on", "have", "missing"].map((state) => pieceRing({ state }));

// The Displays tab's narrowing for the search bar scoped to it (§4.5): the query (a name, what it holds, its kind, area or
// categories, or what the bar finds), its Kind and Status (store.gs.kind, .show; none is All) with their counts.
function displayFilters() {
	const entries = displayEntries(store.displays?.rows ?? []);
	const q = scopedQuery("displays").trim().toLowerCase();
	const on = scopedTo("displays");
	const stateOf = (row) => displayRing(row).state;
	const names = displayNameMap(entries);
	const nameOf = (row) => names.get(row.caseRef ?? row.ref) ?? row.name;
	const textMatched = !q ? entries : entries.filter((row) => barFinds("d:" + row.ref)
		|| [nameOf(row), row.holds, row.kindName, row.area ?? "", row.categoriesText ?? "", ...(row.madeFor ?? [])].some((term) => (term ?? "").toLowerCase().includes(q)));
	// The kinds this home has, in fill order; Uniques (made for their own items: the plugin's `unique`, what the Uniques
	// switch fills) only beside another kind.
	const kindsHere = FILL_KINDS.filter((k) => entries.some((r) => r.kind === k.kind));
	const unique = (row) => !!row.unique;
	const uniquesHere = entries.some(unique) && entries.some((r) => !unique(r));
	const kindCounts = new Map();
	let uniqueCount = 0;
	for (const r of textMatched) {
		if (unique(r)) uniqueCount++;
		kindCounts.set(r.kind, (kindCounts.get(r.kind) ?? 0) + 1);
	}
	const kindOptions = kindsHere.length > 1 || uniquesHere ? [{ value: "all", label: "All", uiIcon: "kind", count: textMatched.length },
		...(uniquesHere ? [{ value: "uniques", label: "Uniques", icon: "uniques", count: uniqueCount, tip: FILL_UNIQUE.tip }] : []),
		...kindsHere.map((k) => ({ value: k.kind, label: k.label, icon: k.kind, count: kindCounts.get(k.kind) ?? 0 }))] : [];
	// The choices that apply here (a kind the home no longer has drops out); none is All, several show any of them.
	const kindNow = (on ? choiceSet(store.gs.kind) : NO_CHOICE).filter((v) => v !== "all" && kindOptions.some((o) => o.value === v));
	const kindHit = (row) => !kindNow.length || kindNow.some((k) => (k === "uniques" ? unique(row) : row.kind === k));
	const matched = kindNow.length ? textMatched.filter(kindHit) : textMatched;
	const showNow = showValues(on ? choiceSet(store.gs.show) : NO_CHOICE).filter((v) => v !== "all" && SHOW.some((o) => o.value === v));
	const counts = Object.fromEntries(SHOW.map((o) => [o.value, 0]));
	counts.all = matched.length;
	// The three rings filter what they mark. Count a display once per state, even if it has several
	// missing pieces. Off, Learned and other setup flags still describe the whole display.
	const found = q ? searchNow()?.displayHits : null;
	const itemHits = new Map(), visible = new Set();
	let pieces = false, displays = false;
	for (const row of matched) {
		const state = stateOf(row);
		const notLearned = !row.learned;
		if (notLearned) counts["not-learned"]++;
		const hits = found?.get(row.ref);
		if (!hits) {
			displays = true;
			counts[state]++;
			if (!showNow.length || showNow.includes(state) || (notLearned && showNow.includes("not-learned"))) visible.add(row.ref);
			continue;
		}
		pieces = true;
		const flag = !ITEM_MARKS.some((m) => m.icon === state);
		if (flag) counts[state]++;
		for (const mark of new Set(hits.map((p) => p.ring?.icon))) if (mark) counts[mark]++;
		const kept = !showNow.length || (flag && showNow.includes(state)) || (notLearned && showNow.includes("not-learned")) ? hits : hits.filter((p) => showNow.includes(p.ring?.icon));
		if (kept.length) {
			visible.add(row.ref);
			itemHits.set(row.ref, kept);
		}
	}
	const statusOptions = SHOW.map((o) => {
		const ring = pieces && ITEM_MARKS.find((m) => m.icon === o.value);
		const count = counts[o.value];
		return { ...o, count, disabled: !count && o.value !== "all",
			label: ring ? (displays ? o.label + " / " + ring.label : ring.label) : o.label,
			tip: ring ? (displays ? o.tip + " · " + ring.hint : ring.hint) : o.tip };
	});
	return { nameOf, matched, kindOptions, kindNow, statusOptions, showNow, visible, itemHits, pieces };
}

// The Kind and Status filters keep a set of choices (none is All).
const NO_CHOICE = [];
const choiceSet = (v) => (Array.isArray(v) ? v : v && v !== "all" ? [v] : NO_CHOICE);

// A rail row's words beside its status ring: what the ring can't say (why it can't fill, a search hit, Marked); Off
// is the ring's own.
function displayStatus(row, q) {
	if (row.used && !row.available) return "Not built";
	if (row.used && !row.loaded) return "Elsewhere";
	// What it holds shows here only when it is what the filter found.
	return heldMatch(row, q) || (row.marked ? "Marked" : "");
}

// "Mark in the world": the display's kind icon floats over it so it can be found (UI/Overlay.h). The switch shows that
// icon before it, the one to look for: the plugin names it (`markIcon`, overlay::MarkIconKey: a glass case's slot the
// case's) and draws the same KIND_ICONS art in the world (mark-<kind>.dds). The manager only, not VR.
function MarkToggle({ d, inManager }) {
	if (!inManager || store.init?.vr || !d.loaded || !d.available) return null;
	const art = KIND_ICONS[d.markIcon];
	return html`<${Toggle} label="Mark in the world" on=${d.marked} tip="Floats this icon over the display so you can find it, even through walls. Stays until you turn it off or quit the game."
		mark=${art ? html`<span class="mark-icon" aria-hidden="true"><svg class="kind-icon" viewBox="0 0 32 32">${art}</svg></span>` : null}
		onChange=${(on) => act("markDisplay", { ref: d.ref, on })} />`;
}

// The held pieces a search found: the one piece's name, or how many.
function heldMatch(row, q) {
	if (!q || !row?.holds) return "";
	const hits = heldNames(row).filter((p) => p.toLowerCase().includes(q));
	return hits.length === 1 ? (hits[0].toLowerCase() === q ? "" : hits[0]) : hits.length ? `${hits.length} matches` : "";
}

// Use n more of a kind, at the fill list's foot: its + in the icon column, the words under the kinds' names.
function UseAll({ kind, onUse }) {
	const n = kind.unlistedCount ?? kind.unlisted.length;  // a display case once, however many slots
	return html`<button data-tip=${TIPS.useAll} onClick=${() => { act("useDisplays", { refs: kind.unlisted }); onUse?.(); }}><span class="kind-tile" aria-hidden="true"><${UiIcon} name="add" /></span><span class="grow">${n === 1 ? `Use 1 more ${(kind.name ?? "").toLowerCase()}` : `Use ${n} more ${kind.plural}`}</span></button>`;
}

// Look for displays again (refresh {what: displays, rescan}): an icon button beside Displays to fill, and alone on an
// empty Displays tab.
function Rescan() {
	return html`<${IconBtn} cls="rescan" icon="refresh" label="Look for displays again" onClick=${() => send({ t: "refresh", what: "displays", rescan: true })} />`;
}

// Displays to fill: one dropdown at the top of the rail, the Kind dropdowns' "name value" look at row height: "Fill"
// and what it fills: All (every switch the home has is on), the icons of the switches on (some of them) or None.
// Changing either control starts the home's own set from both defaults, including the types absent in this cell.
function FillMenu({ displays }) {
	const [open, setOpen] = useState(false);
	const [resetting, setResetting] = useState(false);
	const trigger = useRef(null);
	const list = useRef(null);
	// The first row grows into a question. Keep the question itself in view above the focused Cancel.
	useLayoutEffect(() => {
		if (!open && resetting) setResetting(false);
		else if (resetting && list.current) list.current.scrollTop = 0;
	}, [open, resetting]);
	const first = useRef(null);
	const close = () => { setOpen(false); focusAfterRender(trigger); };
	useLayer(open, close);
	useLayoutEffect(() => { if (open) list.current?.querySelector("button")?.focus(); }, [open]);
	useEffect(() => {
		if (!open) return undefined;
		const away = (e) => { if (!list.current?.contains(e.target) && !trigger.current?.contains(e.target)) setOpen(false); };
		window.addEventListener("mousedown", away, true);
		return () => window.removeEventListener("mousedown", away, true);
	}, [open]);
	const asSettings = displays.homeFill == null && displays.homeManualFill == null;
	const mode = displays.homeFill ?? displays.globalFill;
	const manual = displays.homeManualFill ?? displays.globalManualFill ?? 0;
	const changes = fillChanges(displays, mode, manual);
	const save = (fill, manualFill) => act("setFillDisplays", { fill, manualFill });
	const cancelReset = () => { setResetting(false); focusAfterRender(first); };
	const hasUnique = displays.rows.some((r) => r.unique);
	const shown = FILL_SWITCHES.filter((k) => (k === FILL_UNIQUE ? hasUnique : displays.kinds.some((h) => h.kind === k.kind)));
	const filled = shown.filter((k) => mode & k.bit);
	// Use n more of a kind it fills (the displays of that kind not in the setup yet; uniques need no setup).
	const more = displays.kinds.filter((k) => k.unlisted.length && fillTakes(mode, k.kind));
	const summary = (asSettings ? "Default · " : "") + fillText(mode, shown);
	const all = shown.length > 0 && filled.length === shown.length;
	return html`<div class="fill-menu">
		<button ref=${trigger} class="dropdown-trigger fill-trigger" aria-expanded=${open} aria-label=${`Displays to fill: ${summary}`}
			data-tip=${TIPS.displaysToFill} onClick=${() => setOpen(!open)}>
			<span class="muted">Fill</span><span class="fill-now">${all ? html`<span>All</span>`
				: filled.length ? filled.map((k) => html`<span key=${k.kind} class="fill-kind" data-tip=${k.label}><${KindIcon} kind=${k.kind} /></span>`) : html`<span>None</span>`}</span>
			<span class="chevron" aria-hidden="true"></span></button>
		${open ? html`<div class="dropdown-list fill-list" ref=${list} role="group" aria-label="Displays to fill">
			${resetting && !asSettings ? html`<${InlineConfirm} text="Use the default?" note=${html`<${FillResetNote} changes=${changes} />`}
				label="Use default" icon="reset" onCancel=${cancelReset} onYes=${() => { cancelReset(); save(null, null); }} />`
				: html`<button ref=${first} role="switch" aria-checked=${asSettings} data-tip=${asSettings ? "Follow Settings › Displays. Turn off to start with a copy of those choices." : "Drop this home’s choices and follow Settings › Displays."}
				onClick=${() => asSettings ? save(mode, manual) : setResetting(true)}>
				<span class="kind-tile" aria-hidden="true"><${UiIcon} name="settings" /></span><span class="grow">Use the default</span>
				<span class=${"switch" + (asSettings ? " on" : "")} aria-hidden="true"></span></button>`}
			<div class="list-rule" aria-hidden="true"></div>
			<div class="fill-options">${shown.map((k) => html`<${FillRule} key=${k.kind} k=${k} mode=${mode} manual=${manual} defaultValue=${changes.get(k)}
				onEnable=${(next) => save(next, manual)} onTiming=${(next) => save(mode, next)} />`)}</div>
			${more.length ? html`<div class="list-rule" aria-hidden="true"></div>` : null}
			${more.map((k) => html`<${UseAll} key=${k.kind} kind=${k} onUse=${() => focusAfterRender(first)} />`)}</div>` : null}</div>`;
}

// In a case, one named item can belong to multiple slots. Keep each status next to its slot
// under the shared name, even when another matching item separates the slots in the snapshot.
function DisplayPills({ pills, found }) {
	const name = (p) => html`${p.p || itemIconUrl(p.icon) ? html`<${HeldMark} icon=${p.icon} p=${p.p} />` : null}<span class="pill-name">${hi(p.name, found)}</span>`;
	const status = (p) => p.ring ? html`<${StateMark} ring=${p.ring} />` : null;
	if (pills.length > 1 && pills[0].slot) {
		const byName = new Map();
		for (const p of pills) {
			if (!byName.has(p.name)) byName.set(p.name, []);
			byName.get(p.name).push(p);
		}
		return html`<span class="pills case-matches">${[...byName].map(([label, slots]) => html`<span key=${label}>
			<span class="slot-item">${name(slots[0])}</span>
			<span class="slot-list">${slots.map((p) => html`<span class="pill" key=${p.ref}>Slot ${p.slot}${status(p)}</span>`)}</span>
		</span>`)}</span>`;
	}
	return html`<span class=${"pills" + (pills.some((p) => "ring" in p) ? " matches" : "")}>
		${pills.map((p, i) => html`<span key=${i} class="pill">${name(p)}${p.slot ? html`<span class="muted">· slot ${p.slot}</span>` : null}${status(p)}</span>`)}</span>`;
}

function DisplaysTab({ df }) {
	const displays = store.displays;
	const filter = scopedQuery("displays");
	const [reveal, setReveal] = useState(() => revealPiece ? store.sel : null);
	const [folds, setFolds] = usePref("displays.folds", {}, (v) => typeof v === "object" && !Array.isArray(v));  // kind -> open, where the player folded or unfolded it
	const shown = useRef(null);
	const track = useRef({ filter: `${filter}|${(store.gs?.show ?? []).join()}|${(store.gs?.kind ?? []).join()}`, sel: store.sel });
	// No snapshot of this home yet: the plugin is building it (a moment), so the tab waits blank rather than say there are none.
	if (!displays || displays.cell !== cellId()) return html`<div class="manager-main"><div class="detail"></div></div>`;
	if (!displays.rows.length) return html`<div class="manager-main"><div class="detail"><div class="empty">No displays</div><${Rescan} /></div></div>`;
	const q = filter.trim().toLowerCase();
	// One entry per display; a glass display case once, its rack slots inside it (displayEntries).
	const entries = displayEntries(displays.rows);
	// A shield plaque comes as one row from the plugin (its key slot's ref, `slots` every one).
	const caseOf = new Map([...entries.filter((e) => e.isCase).flatMap((e) => e.slots.map((r) => [r.ref, e.ref])),
		...entries.filter((e) => e.plaque).flatMap((e) => (e.slots ?? []).filter((s) => s !== e.ref).map((s) => [s, e.ref]))]);
	if (caseOf.has(store.sel)) store.sel = caseOf.get(store.sel);  // a slot was selected: its case or plaque is listed
	const { nameOf, matched, kindNow, showNow, visible, itemHits } = df ?? displayFilters();
	// One group per kind, in fill order (Weapon racks, Mannequins, Item plaques, Display cases, Bookshelves).
	const groups = new Map();
	for (const kind of [...FILL_KINDS.map((k) => k.kind), ""]) {
		// Two displays of one name tell themselves apart by area, then by number (nameOf, above).
		for (const row of matched) {
			if ((FILL_KINDS.some((k) => k.kind === row.kind) ? row.kind : "") !== kind || !visible.has(row.ref)) continue;
			if (!groups.has(kind)) groups.set(kind, []);
			// What is on it (the user's ask): a rack's weapons and shield, a glass case's and a mannequin's armor as pills with
			// their icons, under the display's name ("Right Weapon Rack 1"); a bookshelf counts its books.
			const hits = itemHits.get(row.ref);
			const named = hits?.length === 1 && hits[0].name.toLowerCase() === nameOf(row).toLowerCase();
			const pills = named ? null : hits ?? ((row.kind === "rack" || row.kind === "mannequin" || row.isCase) && row.holdsNames?.length
				? row.holdsNames.map((n, i) => ({ name: n, p: row.holdsCategories?.[i] ? row.holdsCategories[i] + ".*" : null, icon: row.holdsIcons?.[i] ?? -1 })) : null);
			const books = row.kind === "bookshelf" && !row.empty ? heldCount(row) : 0;
			const aimed = displays.rows[displays.aimedRow]?.ref;
			groups.get(kind).push({ ref: row.ref, name: nameOf(row), warn: row.used && !row.available, aimed: (caseOf.get(aimed) ?? aimed) === row.ref, sub: hits ? "" : displayStatus(row, q), ring: named ? hits[0].ring : hits ? null : displayRing(row), pills, books: hits ? 0 : books });
		}
	}
	const groupLabel = (kind) => FILL_KINDS.find((k) => k.kind === kind)?.label ?? "Other";
	const sel = stableSelection(shown, track, groups, `${filter}|${showNow.join()}|${kindNow.join()}`, (ref) => entries.some((r) => r.ref === ref));
	// Kinds fold: closed at first but for the selected display's; a search or a kind filter shows everything it found.
	// The manager's search (§4.5) opens the kinds that hold what it finds (the others stay folded, dimmed).
	const found = searchNow();
	const folding = groups.size > 1 && !q && !kindNow.length;
	const selKind = [...groups].find(([, items]) => items.some((it) => it.ref === sel))?.[0];
	const isOpen = (kind) => !folding || (reveal && reveal === sel && kind === selKind) || (folds[kind] ?? (kind === selKind || (!!found && groups.get(kind).some((it) => found.keys.has("d:" + it.ref)))));
	const row = entries.find((r) => r.ref === sel);
	const ctxOf = (r, label) => ({ ref: r.ref, name: label, label, used: r.used, full: r.full, categories: r.categories, displayKind: r.kind, inCase: !!r.caseRef, unique: !!r.unique, match: heldMatch(r, q), barHidden: !!q });
	const ctx = row && !row.isCase ? ctxOf(row, nameOf(row)) : null;
	// A display case: one card per slot (its own auto-fill, categories and holds), under the case's name.
	const slotCards = row?.isCase ? row.slots.map((slot, i) => html`<${DisplayCard} key=${slot.ref} inManager=${true}
		ctx=${ctxOf(slot, row.slots.length === 1 ? nameOf(row) : `${nameOf(row)} · slot ${i + 1}`)} />`) : null;
	const editable = displays.enabled && !displays.broken;
	if (!row && !displays.broken && (q || kindNow.length || showNow.length)) return html`<${NoMatches} what="displays" />`;
	return html`<div class="displays-tab">
		${html`<div class="manager-main">
		${store.detailSolo ? null : html`<div class="rail">${editable ? html`<div class="rail-head"><${FillMenu} displays=${displays} /><${Rescan} /></div>` : null}
			<div class="rail-list">${[...groups].map(([kind, items]) => html`<div key=${kind}>
				${groups.size < 2 ? null : folding ? html`<button class=${"group fold-group" + (found && !items.some((it) => found.keys.has("d:" + it.ref)) ? " gs-dim" : "")} aria-expanded=${isOpen(kind)}
					onClick=${() => { if (kind === selKind) setReveal(null); setFolds({ ...folds, [kind]: !isOpen(kind) }); }}><${KindIcon} kind=${kind} /><span class="grow">${groupLabel(kind)}</span><span class="num">${items.length}</span><span class="chevron" aria-hidden="true"></span></button>`
					// Searching or filtered, every group is open: its head is a heading, not a control that does nothing.
					: html`<div class=${"group fold-group" + (found && !items.some((it) => found.keys.has("d:" + it.ref)) ? " gs-dim" : "")}><${KindIcon} kind=${kind} /><span class="grow">${groupLabel(kind)}</span><span class="num">${items.length}</span></div>`}
				${!isOpen(kind) ? null : items.map((it) => html`<button key=${it.ref} class=${"item" + (sel === it.ref ? " on" : "") + (it.pills ? " has-pills" : "") + dimUnless("d:" + it.ref, found)} aria-current=${sel === it.ref}
					aria-label=${it.pills ? `${it.name}: ${it.pills.map((x) => [x.name, x.slot && `slot ${x.slot}`, x.ring?.tip].filter(Boolean).join(" ")).join(", ")}` : undefined}
					onClick=${() => { shown.current = it.ref; set({ sel: it.ref }); }}>${it.pills ? html`<span class="name stack"><span class="row-name">${hi(it.name, found)}${it.aimed ? html`<span class="aimed"> · looking at</span>` : null}</span>
						<${DisplayPills} pills=${it.pills} found=${found} /></span>`
					: html`<span class="name">${hi(it.name, found)}${it.aimed ? html`<span class="aimed"> · looking at</span>` : null}</span>`}
					${it.books ? html`<span class="num muted">${it.books}</span>` : null}
					${it.sub && !it.pills?.some((x) => x.name === it.sub) ? html`<span class=${"sub" + (it.warn ? " warn" : "")}>${it.sub}</span>` : null}
					${it.ring ? html`<${StateMark} ring=${it.ring} warn=${it.warn} />` : null}</button>`)}</div>`)}</div></div>`}
		<div class=${"detail" + (store.detailSolo ? " solo" : "")}>
			${displays.broken ? html`<div class="reason err">Setup file broken · the Home tab can restore or reset it</div>` : null}
			${slotCards && editable ? slotCards : null}
			${ctx && editable ? (row.mannequin ? html`<${MannequinCard} key=${row.ref} ctx=${ctx} inManager=${true} />` : html`<${DisplayCard} key=${row.ref} ctx=${ctx} inManager=${true} />`) : null}
		</div></div>`}</div>`;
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

// The icon of the one item a keep rule names: the item's own (the player's I4 rules over SkyUI's pick: Gold's septim,
// a lockpick), as its inventory shows it; null when it has none, and its category's mark stands in (keepCategoryOf).
function keepItemIcon(sel) {
	if (!sel.includes("|")) return null;
	const icons = store.home?.keepIcons ?? {};
	const key = refKey(sel);
	const i = icons[sel] ?? Object.entries(icons).find(([k]) => refKey(k) === key)?.[1];
	return itemIconUrl(i, store.home?.itemIcons);
}

// A keep rule's mark: a category's own, an item's own icon, else that item's category's; nothing for a token.
function KeepMark({ sel }) {
	if (!sel.includes("|")) return TOKENS.some((t) => t.id === sel.toLowerCase()) ? null : html`<${Mark} p=${sel} />`;
	const url = keepItemIcon(sel);
	if (url) return html`<span class="icon-slot" aria-hidden="true"><img src=${url} alt="" /></span>`;
	const p = keepCategoryOf(sel);
	return p && iconOf(p) ? html`<${Mark} p=${p} />` : null;
}

// The category of an item a keep rule names (the plugin classifies it), for its icon when the item has none.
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

// What a rule can name: the three tokens, every category and the player's filters, the items the player carries.
// Advanced (the sliders in its search field) opens the filter builder in place of the tree, as the container picker's
// does (CategoryPicker): Back or Esc brings the tree back as it was left; Save makes the filter and the picker closes
// with it added (`onMade(name)`: the list adds it once the plugin has saved it, useAdoptFilter). A saved filter's row has
// its pencil. `onBuilder(open)`: the list's head drops its own Back while the builder's stands.
function SelectorPicker({ categoriesOnly, onPick, onClose, exclude = [], kept = [], everyHome = [], onMade, onBuilder }) {
	const [query, setQuery] = useState("");
	const [folds, toggleOne] = useFolds();
	const toggleFold = foldOne(folds, toggleOne);
	useLayer(true, onClose);
	const [advanced, setAdvanced] = useState(null);  // {id} of the filter changed, {id: null} for a new one
	const advancedButton = useRef(null);
	const builderKept = useRef({});
	const box = useRef(null);
	const treeAt = useRef(0);
	const openAdvanced = (to, from) => { treeAt.current = box.current?.querySelector(".options")?.scrollTop ?? 0; setAdvanced({ ...to, from }); onBuilder?.(true); };
	const closeAdvanced = () => {
		const from = advanced?.from;
		setAdvanced(null);
		onBuilder?.(false);
		requestAnimationFrame(() => ((from ? box.current?.querySelector(`.row-edit[data-filter="${CSS.escape(from)}"]`) : null) ?? advancedButton.current)?.focus());
	};
	useLayoutEffect(() => { const list = !advanced && box.current?.querySelector(".options"); if (list) list.scrollTop = treeAt.current; }, [advanced]);
	const tree = categoryTree();
	if (advanced) return html`<div key="builder" class="picker" ref=${box}><${FilterBuilder} key=${advanced.id ?? ""} id=${advanced.id} patterns=${[]}
		kept=${builderKept.current} onClose=${closeAdvanced} onDone=${(gone, seeded, made) => { onBuilder?.(false); if (made) onMade?.(made); onClose(); }} /></div>`;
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
	const pencil = (r) => (!r.item && filterOf(r.key)?.spec ? html`<button class="row-edit" data-filter=${r.key} aria-label=${`Edit ${r.name}`} data-tip="Edit filter"
		onClick=${() => openAdvanced({ id: r.key }, r.key)}><${UiIcon} name="rename" /></button>` : null);
	return html`<div key="tree" class="picker" ref=${box}>
		<${Search} value=${query} onInput=${setQuery} placeholder=${categoriesOnly ? "Category" : "Category or item"}
			action=${html`<${FilterToggle} key="advanced" open=${false} buttonRef=${advancedButton} onClick=${() => openAdvanced({ id: null })} />`} />
		<div class="options">${exactAdded.map(statusRow)}${rows.slice(0, 160).map((r) => r.foldOnly ? html`<${TreeRow} key=${r.id} row=${{ ...r, id: r.key ?? r.id }} toggle=${toggleFold} searching=${false}>
			<button class="opt" aria-expanded=${r.open} onClick=${() => toggleFold(r.key ?? r.id)}><${Mark} p=${r.id} /><span class="name">${r.name}</span></button><//>`
			: kept.length && !r.item && keptBy(kept, r.id) ? html`<${TreeRow} key=${r.id} row=${{ ...r, group: false, id: r.key ?? r.id }} toggle=${toggleFold} searching=${!!q} inline=${!!q}>
				<div class=${"opt covered-row" + (q ? " inline" : "")}><span class="name">${r.name}</span><span class="count">Always kept here</span></div>${pencil(r)}<//>`
			: html`<${TreeRow} key=${r.id} row=${{ ...r, id: r.key ?? r.id }} toggle=${toggleFold} searching=${!!q} inline=${!!q}><button class=${"opt" + (q ? " inline" : "")} onClick=${() => onPick(r.id)}>
			${r.dot ? html`<${Mark} p=${r.id} />` : q && rows.some((o) => o.dot) ? html`<${Mark} />` : null}<span class="name">${r.name}${r.item && rows.some((o) => !o.item && (o.name.toLowerCase().startsWith(r.name.toLowerCase()) || r.name.toLowerCase().startsWith(o.name.toLowerCase()))) ? html`<span class="muted"> · Item</span>` : null}${everyHome.some((x) => refKey(x) === refKey(r.id)) ? html`<span class="muted"> · Every home</span>` : null}${kept.length && keptBy(kept, r.id) ? html`<span class="muted"> · Always kept here</span>` : null}</span></button>${pencil(r)}<//>`)}
			${raw ? html`<button class="opt" onClick=${() => onPick(refText(typedRef))}><span class="name">Use “${typed}”</span></button>` : null}
			${added.filter((e) => !exactAdded.includes(e)).map(statusRow)}
			${!rows.length && !raw && !added.length ? html`<div class="picker-empty muted">${hidAdded || (typedRef && excluded.has(refKey(typed))) ? "Already added" : hidKept || (typedRef && taken.has(refKey(typed))) ? "Always kept here" : had ? "Already added" : "No match"}</div>` : null}</div></div>`;
}

// A filter made from a keep picker's Advanced joins that list once the plugin has saved it: its id ("user.<slug>", made
// by the plugin from the name) comes with a snapshot, as the filter of that name (the builder allows no two). Returns
// `expect(name)`; a save that fails adds nothing (given up after 15 s). `fits(id)`: also wait until it holds (a display:
// its choices offer the filter, core DisplayCategoryChoices; one that never fits is not added). `watch`: what fits reads.
function useAdoptFilter(adopt, fits, watch) {
	const pending = useRef(null);
	const filters = store.home?.filters;
	const look = () => {
		const p = pending.current;
		if (!p) return;
		if (Date.now() - p.at > 15000) { pending.current = null; return; }
		const f = (store.home?.filters ?? []).find((x) => x.name.trim().toLowerCase() === p.name);
		if (f && (!fits || fits(f.id))) { pending.current = null; adopt(f.id); }
	};
	useEffect(look, [filters, watch]);
	return (name) => { pending.current = { name: name.trim().toLowerCase(), at: Date.now() }; look(); };
}

// A keep chip whose filter is gone or whose category mod is not installed: warned with its reason, as a container's chip.
const missingTip = (sel) => (typeof sel === "string" ? unresolvedTip(sel) : undefined);

// The Never row: things Deposit always takes. `onChange(list, removed)`.
function SelectorList({ label, list, onChange, adding, setAdding, kept = [], wins = [], everyHome = [], tip }) {
	const trigger = useRef(null);
	const chips = useRef(null);
	const [building, setBuilding] = useState(false);
	useEffect(() => { if (!adding) setBuilding(false); }, [adding]);
	const close = () => { setAdding(false); focusAfterRender(trigger); };
	const removeAt = (sel, i) => { onChange(list.filter((x) => x !== sel), true); requestAnimationFrame(() => (chips.current?.querySelectorAll(".chip .x")[i] ?? trigger.current)?.focus()); };
	const expectFilter = useAdoptFilter((id) => { if (!list.some((x) => refKey(x) === refKey(id))) onChange([...list, id]); focusAfterRender(trigger); });
	// Picking: one heading ("Never keep") with Back at its end; the filter builder brings its own.
	if (adding) return html`<div class="keep-list"><div class="line"><span class="grow fold-title">${label} keep</span>
		${building ? null : html`<${BackBtn} buttonRef=${trigger} to="Keep on player & restock" onClick=${close} />`}</div>
		<${SelectorPicker} exclude=${list} kept=${kept} everyHome=${everyHome} onPick=${(id) => { if (!list.some((x) => refKey(x) === refKey(id))) onChange([...list, id]); close(); }} onClose=${close}
			onMade=${expectFilter} onBuilder=${setBuilding} /></div>`;
	if (!list.length) return html`<div class="keep-list"><div class="line"><span class="label" data-tip=${tip}>${label}</span><div class="grow chips">
		<${AddTrigger} buttonRef=${trigger} label=${`Add ${label.toLowerCase()}-keep rule`} onClick=${() => setAdding(true)} /></div></div></div>`;
	return html`<div class="keep-list"><div class="line"><span class="label" data-tip=${tip}>${label}</span><div class="grow chips" ref=${chips}>
		${adding ? null : list.map((sel, i) => {
			const tipText = missingTip(sel);
			const warnCls = tipText ? " chip-warn" : "";
			return html`<span key=${sel} class=${"chip removable" + (keptBy(wins, sel) ? " inactive" : warnCls)} data-tip=${tipText}>
			<${KeepMark} sel=${sel} />
			${selectorName(sel)}${keptBy(wins, sel) ? html`<span class="muted"> · Keep wins</span>` : null}<button class="x" aria-label=${`Remove ${selectorName(sel)}`} onClick=${() => removeAt(sel, i)}>×</button></span>`;
		})}
		<${AddTrigger} buttonRef=${trigger} label=${`Add ${label.toLowerCase()}-keep rule`} expanded=${adding} onClick=${adding ? close : () => setAdding(true)} /></div></div>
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

// ---- Keep entries and restock targets (DESIGN §8.3, §8.7) ----------------------------------------------------------
// A keep entry is a thing (a string: all of it) or a counted one ({category | forms | keywordsAny, count}); a restock
// target is always counted. One chip each: "Gold", "10 Arrows".

const keepThings = (list) => (list ?? []).filter((x) => typeof x === "string");

// The thing an entry names as a plain entry can: its category, or its one item (null for a keyword rule).
function entryThing(e) {
	if (typeof e === "string") return e;
	if (e.keywordsAny?.length) return null;
	if (e.category && !e.forms?.length) return e.category;
	return !e.category && e.forms?.length === 1 ? e.forms[0] : null;
}
const entryName = (e) => (typeof e === "string" ? selectorName(e) : quotaName(e));
const entryCount = (e) => (typeof e === "string" ? null : e.count ?? e.quota ?? null);
// "10 Arrows"; all of a thing reads as the thing alone.
const entryText = (e) => (entryCount(e) == null ? entryName(e) : `${grouped(entryCount(e))} ${entryName(e)}`);
function EntryMark({ e }) {
	const t = entryThing(e) ?? e.category;
	return t ? html`<${KeepMark} sel=${t} />` : null;
}
// A picked thing as a counted entry.
const counted = (thing, count) => (thing.includes("|") ? { forms: [thing], count } : { category: thing, count });

// One entry as a chip; clicking it opens its count in place, in the chip (the user's rule: a sub-task opens where it
// is). Typed, or ↑ ↓ (Shift: by 10); Enter or leaving the field saves once, Esc drops the draft. `all`: emptied, the
// count keeps all of the thing (a keep entry); a restock target always has one. × removes it.
function CountChip({ entry, all, editing, onEdit, onCount, onRemove }) {
	const name = entryName(entry);
	const count = entryCount(entry);
	const [draft, setDraft] = useState("");
	const settled = useRef(true);
	const field = useRef(null);
	const open = useRef(null);
	useLayoutEffect(() => {
		if (!editing) return;
		setDraft(count == null ? "" : String(count));
		settled.current = false;
		requestAnimationFrame(() => { field.current?.focus(); field.current?.select(); });
	}, [editing]);
	const parsed = (text) => { const n = parseInt(text, 10); return Number.isFinite(n) && n > 0 ? Math.min(n, 9999) : null; };
	// One save per edit, however it ends (Enter, then the blur that follows, is one).
	const finish = (save, refocus) => {
		if (settled.current) return;
		settled.current = true;
		const v = parsed(draft) ?? (all ? null : count);
		if (save && v !== count) onCount(v);
		onEdit(false);
		if (refocus) requestAnimationFrame(() => open.current?.focus());
	};
	useLayer(editing, () => finish(false, true));
	const step = (d) => { const n = (parsed(draft) ?? 0) + d; setDraft(n >= 1 ? String(Math.min(n, 9999)) : all ? "" : "1"); };
	const x = html`<button class="x" aria-label=${`Remove ${entryText(entry)}`} onClick=${onRemove}>×</button>`;
	if (editing) return html`<span class="chip split editing"><span class="chip-open"><${EntryMark} e=${entry} /><input ref=${field} class="chip-count num" inputmode="numeric" maxlength="4"
		aria-label=${`How many ${name}`} placeholder=${all ? "all" : ""} value=${draft} data-tip=${all ? TIPS.countKeep : TIPS.countRestock}
		onInput=${(e) => setDraft(e.target.value.replace(/[^0-9]/g, "").slice(0, 4))}
		onKeyDown=${(e) => {
			// The arrows count here; they don't move the focus as elsewhere (the page's key handler).
			if (e.key === "ArrowUp" || e.key === "ArrowDown") { e.preventDefault(); e.stopPropagation(); step((e.key === "ArrowUp" ? 1 : -1) * (e.shiftKey ? 10 : 1)); }
			else if (e.key === "Enter" && !e.repeat) { e.preventDefault(); finish(true, true); }
		}}
		onBlur=${() => finish(true, false)} /><span>${name}</span></span>${x}</span>`;
	const selKey = entryThing(entry) ?? entry.category;
	const gone = missingTip(selKey);
	const warnCls = gone ? " chip-warn" : "";
	return html`<span class=${"chip split" + warnCls}><button ref=${open} class="chip-open" aria-label=${`${entryText(entry)}: set how many`} data-tip=${gone ?? TIPS.countChip} onClick=${() => onEdit(true)}>
		<${EntryMark} e=${entry} />${count != null ? html`<span class="num">${grouped(count)}</span>` : null}<span>${name}</span></button>${x}</span>`;
}

// A list of counted chips with its +: Keep (`all` allowed) or Restock. The + opens the picker in place of the row, with
// Back; a pick adds the thing (Keep: all of it; Restock: 1, its count open to type the number).
// `landing`: marks the + as where the home card's dimmed Restock and its quick key land (RESTOCK_LANDING).
function CountList({ label, tip, addLabel, list, onChange, adding, setAdding, all, everyHome = [], note, inherited, landing }) {
	const trigger = useRef(null);
	const chips = useRef(null);
	const [editing, setEditing] = useState(-1);
	const [opening, setOpening] = useState(null);  // a thing just picked: its count opens once its chip is there
	useEffect(() => {
		if (opening == null) return;
		const i = list.findIndex((e) => entryThing(e) && refKey(entryThing(e)) === refKey(opening));
		if (i >= 0) { setEditing(i); setOpening(null); }
	});
	const [building, setBuilding] = useState(false);
	useEffect(() => { if (!adding) setBuilding(false); }, [adding]);
	const close = () => { setAdding(false); focusAfterRender(trigger); };
	const taken = list.map(entryThing).filter(Boolean);
	// A pick, or a filter made from the picker once saved: Keep takes all of it, Restock 1 with its count open to type.
	const addThing = (id) => {
		if (taken.some((x) => refKey(x) === refKey(id))) return focusAfterRender(trigger);
		onChange([...list, all ? id : counted(id, 1)]);
		if (all) focusAfterRender(trigger); else setOpening(id);
	};
	const expectFilter = useAdoptFilter(addThing);
	const setCount = (i, count) => {
		const e = list[i];
		const thing = entryThing(e);
		if (count == null && !thing) return;
		const next = count == null ? thing : typeof e === "string" ? counted(e, count) : (({ quota, ...rest }) => ({ ...rest, count }))(e);
		onChange(list.map((x, j) => (j === i ? next : x)));
	};
	const removeAt = (i) => {
		setEditing(-1);
		onChange(list.filter((_, j) => j !== i), true);
		requestAnimationFrame(() => (chips.current?.querySelectorAll(".chip .x")[i] ?? trigger.current)?.focus());
	};
	if (adding) return html`<div class="keep-list"><div class="line"><span class="grow fold-title">${label}</span>
		${building ? null : html`<${BackBtn} buttonRef=${trigger} to="Keep on player & restock" onClick=${close} />`}</div>
		<${SelectorPicker} exclude=${taken} everyHome=${everyHome} onPick=${(id) => { setAdding(false); addThing(id); }} onClose=${close}
			onMade=${expectFilter} onBuilder=${setBuilding} /></div>`;
	return html`<div class="keep-list"><div class="line"><span class="label" data-tip=${tip}>${label}</span><div class="grow chips" ref=${chips}>
		${list.map((e, i) => html`<${CountChip} key=${"e:" + (entryThing(e) ?? i)} entry=${e} all=${all && !!entryThing(e)} editing=${editing === i}
			onEdit=${(on) => setEditing(on ? i : -1)} onCount=${(c) => setCount(i, c)} onRemove=${() => removeAt(i)} />`)}
		<${AddTrigger} buttonRef=${(el) => { trigger.current = el; if (el && landing) el.dataset.landing = landing; }} label=${addLabel} onClick=${() => { setEditing(-1); setAdding(true); }} />
		${note ? html`<span class="chips-note muted" data-tip=${note.tip}>${note.text}</span>` : null}</div></div>
		${inherited?.length ? html`<div class="inherited"><div class="line"><span class="label">Every home</span>
			<span class="grow value wrap muted">${inherited.map(entryText).join(", ")}</span></div></div>` : null}</div>`;
}

// One keep config, edited in place: every change is saved at once (the plugin writes it and the snapshot comes back).
// Keep (things, all or a number) and Never; the restock targets have their own section (RestockEditor).
// `onSave(next, removed)`: `removed` when the player took a rule off (the only save that may leave none, Controller::SetKeep).
// `after`: what follows the Never row, before Inherited rules (the restock targets).
function KeepEditor({ keep, onSave, inherited, onActive, after }) {
	// The one picker open: "always" or "never".
	const [active, setActive] = useState(null);
	// A picker opens under the row that opened it and the rest of the rules stay (the user's rule, 2026-12-08), so the
	// editor never takes the pane: onActive only ever says so.
	useEffect(() => { onActive?.(false); }, []);
	// Saves build on the rules as the latest snapshot has them, never on an older render's copy: leaving an edit can't
	// drop a rule (the 2026-12-10 data loss).
	const now = useRef(keep);
	now.current = keep;
	const save = (patch, removed) => onSave({ ...now.current, ...patch }, removed);
	const [showInherited, setShowInherited] = useState(false);
	const inheritedButton = useRef(null);
	const always = keep.always ?? [];
	const own = [...keepThings(always), ...(keep.never ?? [])];
	const notOwn = (list) => (list ?? []).filter((x) => typeof x !== "string" || !keptBy(own, x));
	const others = inherited ? { always: notOwn(inherited.always), never: notOwn(inherited.never) } : null;
	const inheritedShown = !!others && active === null && hasInherited(others);
	useLayer(showInherited && inheritedShown, () => { setShowInherited(false); focusAfterRender(inheritedButton); });
	useEffect(() => { if (showInherited && !(others && hasInherited(others))) setShowInherited(false); });
	const restocking = (keep.restock?.length ?? 0) + (inherited?.restock?.length ?? 0) > 0;
	return html`<div class="keep">
		<${CountList} label="Keep" tip=${TIPS.keepAlways} addLabel="Add keep rule" list=${always} all=${true} everyHome=${keepThings(inherited?.always)}
			onChange=${(next, removed) => save({ always: next }, removed)} adding=${active === "always"} setAdding=${(on) => setActive(on ? "always" : null)}
			note=${restocking && active === null ? { text: "+ Restock targets", tip: TIPS.keepRestocked } : null} />
		<${SelectorList} label="Never" tip=${inherited ? TIPS.keepNeverHome : TIPS.keepNever} list=${keep.never ?? []} kept=${keepThings(always)} wins=${keepThings(always)}
			onChange=${(never, removed) => save({ never }, removed)} adding=${active === "never"} setAdding=${(on) => setActive(on ? "never" : null)} />
		${after ?? null}
		${inheritedShown ? html`<button ref=${inheritedButton} class="btn disclosure setting" aria-expanded=${showInherited} data-tip=${TIPS.inheritedRules} onClick=${() => setShowInherited(!showInherited)}>
			<span class="grow">Inherited rules</span><span class="chevron" aria-hidden="true"></span></button>
			${showInherited ? html`<${InheritedKeep} keep=${others} heading=${false} />` : null}` : null}</div>`;
}

// The restock targets of a home or of every home: "Carry this many". `inherited`: every home's, shown under this home's.
function RestockEditor({ keep, onSave, inherited, onActive }) {
	const [adding, setAdding] = useState(false);
	useEffect(() => { onActive?.(false); }, []);
	const now = useRef(keep);
	now.current = keep;
	const mine = keep.restock ?? [];
	const others = (inherited?.restock ?? []).filter((e) => !mine.some((m) => entryThing(m) && entryThing(e) && refKey(entryThing(m)) === refKey(entryThing(e))));
	return html`<div class="keep restock-targets"><${CountList} label="Restock" tip=${TIPS.restockTargets} addLabel="Add restock target" list=${mine} all=${false} landing="restock-add"
		onChange=${(restock, removed) => onSave({ ...now.current, restock }, removed)} adding=${adding} setAdding=${setAdding} inherited=${adding ? null : others} /></div>`;
}

// Every home's rules, read-only under a home's own (they apply too while "Also every home's rules" is on).
function hasInherited(keep) {
	return ["always", "never"].some((k) => keep?.[k]?.length);
}

function InheritedKeep({ keep, heading = true }) {
	const list = (l) => (l ?? []).map(entryText).join(", ");
	const lines = [["Keep", list(keep.always)], ["Never", list(keep.never)]].filter(([, v]) => v);
	if (!lines.length) return null;
	return html`<div class="inherited">${heading ? html`<div class="muted">Every home</div>` : null}${lines.map(([label, v]) => html`<div class="line"><span class="label">${label}</span>
		<span class="grow value wrap muted">${v}</span></div>`)}</div>`;
}

// ---- Manager: the home ---------------------------------------------------------------------------------------

// An area's row: its name renamed in place (the pencil, InPlaceName), Remove asking at its verb. The list never hides
// the other areas meanwhile.
function AreaRow({ area }) {
	return html`<div class="list-row area-row">
		<${InPlaceName} tag="span" cls="grow area-name" value=${area.name} label="Area name" canEdit=${!area.main}
			suffix=${`${area.main ? " · Main" : ""}${area.here ? " · Here" : ""}`} onSave=${(next) => act("renameArea", { area: area.cell, label: next })} />
		${!area.main ? html`<${Btn} tip=${TIPS.removeArea} icon="remove" onClick=${() => confirmBox(`Remove ${area.name}?\nIts containers stop sorting from here. No items move.`,
			"Remove area", () => act("removeArea", { area: area.cell }))}>Remove<//>` : null}</div>`;
}

// Save as template, a form that opens in place under the verb that asked for it (the Home tab's Templates, Settings ›
// Templates' This Home), never a pane of its own; Cancel, Esc and a finished save fold it there (`onCancel`, `onDone`).
function SaveTemplate({ home, onCancel, onDone }) {
	const [name, setName] = useState(home.layoutName || home.name);
	const [author, setAuthor] = useState(home.layoutAuthor ?? "");
	const [version, setVersion] = useState(home.layoutVersion || "1.0.0");
	const [forms, setForms] = useState(true);
	const [details, setDetails] = useState(false);
	const detailsButton = useRef(null);
	useLayer(details, () => { setDetails(false); focusAfterRender(detailsButton); });
	const file = name.trim().replace(/[<>:"/\\|?*]/g, "").replace(/^[ .]+|[ .]+$/g, "");
	const nameField = useRef(null);
	// No file name to save under: Save says why and, pressed, marks the name (useBlocked).
	const why = file ? null : name.trim() ? "Use letters or numbers in the name" : "Name the template first";
	const [flag, stop] = useBlocked(why ? { key: "name", text: why, focus: () => nameField.current?.focus() } : null);
	// A finished save folds the form where it stands: the plugin's "saved as template" notice (Notice::Share) says it is
	// written. A "Replace ...?" question opens at Save first, and No leaves the form as it was typed.
	const sent = useRef(null);
	const save = () => { if (stop()) return; sent.current = toastId; act("exportTemplate", { name: name.trim(), author: author.trim(), version: version.trim(), learnedAsForms: forms }); };
	useEffect(() => { if (sent.current != null && store.toasts.some((t) => t.id > sent.current && t.icon === "share" && !t.failed)) { sent.current = null; onDone?.(); } });
	const enterSaves = (e) => { if (e.key === "Enter" && !e.repeat) save(); };
	useLayoutEffect(() => { nameField.current?.focus(); nameField.current?.select(); nameField.current?.scrollIntoView?.({ block: "nearest" }); }, []);
	return html`<div class="save-template">
		<div class="line"><span class="label">Name</span><input ref=${nameField} class=${"field grow" + (flag ? " flagged" : "")} value=${name} aria-label="Template name" aria-invalid=${!!name.trim() && !file}
				onInput=${(e) => setName(e.target.value)} onKeyDown=${enterSaves} /></div>
			${flag ? html`<${FlagReason} flag=${flag} cls="name-why" />` : name.trim() && !file ? html`<div class="reason note name-why">Use letters or numbers</div>` : null}
		<button ref=${detailsButton} class="btn disclosure" aria-expanded=${details} onClick=${() => setDetails(!details)}><span class="grow">Details</span>
			${details ? null : html`<span class="muted num">${[author.trim(), version.trim() && version.trim() !== "1.0.0" && "v" + version.trim()].filter(Boolean).join(" · ")}</span>`}<span class="chevron" aria-hidden="true"></span></button>
		${details ? html`<div class="line"><span class="label">Author</span><input class="field grow" value=${author} aria-label="Author" placeholder="You" onInput=${(e) => setAuthor(e.target.value)} onKeyDown=${enterSaves} />
			<span class="label short">Version</span><input class="field version" value=${version} aria-label="Version" onInput=${(e) => setVersion(e.target.value)} onKeyDown=${enterSaves} /></div>` : null}
		${home.containers.some((r) => r.learned) ? html`<${Toggle} label="Include learned items" on=${forms} tip=${TIPS.exportLearned} onChange=${setForms} />` : null}
		<div class="line save-verbs">
			<${Btn} kind="primary" icon="share" blocked=${why ?? undefined} onClick=${save}>Save as template<//>
			<${Btn} icon="close" onClick=${onCancel}>Cancel<//></div></div>`;
}

function templateCredit(t, flags = []) {
	return [t.author, t.version && "v" + t.version, ...flags].filter(Boolean).join(" · ");
}

// One folded row per part of the home; one opens at a time (the setup file opens on its own when it is broken).
function Fold({ id, title, summary, open, setOpen, solo, bare, tip, children }) {
	if (solo && open !== id) return null;
	if (solo) return html`<div class="fold">${bare ? null : html`<div key="head" class="fold-title">${title}</div>`}<div key="body" class="fold-body">${children}</div></div>`;
	const found = searchNow();  // the manager's search (§4.5): a part with nothing it finds dims
	return html`<div class="fold"><button key="head" class=${"btn disclosure setting" + (found && !found.parts.has(id) ? " gs-dim" : "")} data-fold=${id} aria-expanded=${open === id} data-tip=${tip} onClick=${() => setOpen(open === id ? null : id)}>
		<span class="grow">${hi(title, found)}</span>${summary && open == null ? html`<span class="muted num">${summary}</span>` : null}<span class="chevron" aria-hidden="true"></span></button>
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
	// The home card's dimmed Restock lands here with the keep rules open (openKeepRules).
	const fromCard = useRef(home.enabled ? store.openPart ?? null : null);
	if (store.openPart) store.openPart = null;
	const [saving, setSaving] = useState(false);
	const [part, setPart] = usePref("home.part", home.broken ? "file" : fromCard.current,
		(v) => !home.broken && !fromCard.current && typeof v === "string");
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
	const openPart = (p) => { setSaving(false); setRestoreAsk(null); setResetAsk(false); setRestoring(p === "file" && !!home.broken); setPart(p); };
	const keep = home.keep;
	const master = home.containers[home.masterRow];
	const multi = (home.areas?.length ?? 0) > 1;
	const ownName = home.layoutName && home.layoutName !== home.name;
	const inUse = home.templates.find((t) => t.applied);
	const headLine = inUse ? "" : [ownName ? home.layoutName : "", inUse ? "" : home.basedOn ? `Based on ${home.basedOn}` : "", inUse ? "" : home.layoutAuthor,
		inUse ? "" : home.layoutVersion && "v" + home.layoutVersion].filter(Boolean).join(" · ");
	const ownOf = (k) => !!k && ["always", "never", "restock"].some((x) => k[x]?.length);
	const everyOn = !keep || keep.inherit !== false;
	// Nothing of its own and every home's rules on is the same as no keep block: saved as none. Only the player's removal of
	// a rule (`removed`) may leave none: the plugin refuses any other save that drops them all (Controller::SetKeep).
	const saveKeep = (next, removed) => act("setKeep", { keep: ownOf(next) || next.inherit === false ? next : null, ...(removed ? { clear: true } : {}) });
	// A question (Use a template, Restore a backup, Reset, Remove an area) opens in place at its verb or row and a name is
	// edited where it stands: none of them hides the rest of the tab (the user's rule, 2026-12-10). Pickers still do.
	// Save as template and the backup dates open in place too, under their verb (the user, 2026-12-10).
	const solo = keepPicking;
	useSolo(solo);
	const f = { open: part, setOpen: openPart, solo, bare: keepPicking };
	const useTemplate = (t) => {
		const verb = t.applied ? "Reapply" : "Use";
		const notes = [];
		if (t.warningDetail) notes.push(t.warningDetail);
		if (home.ownChanges) notes.push("Replaces your changes.");
		return notes.length ? confirmBox(`${verb} ${t.name}?\n${notes.join("\n")}`, t.warningDetail && !home.ownChanges ? `${verb} anyway` : verb,
			() => act("useTemplate", { source: t.source }), null, home.ownChanges, { icon: "template" })
			: act("useTemplate", { source: t.source });
	};
	const headIssues = home.categoryIssues?.length ? home.categoryIssues.map((i) => i.message) : (home.warnings ?? []);
	return html`<div class="manager-main"><div ref=${detail} class=${"detail home-detail" + (solo ? " solo" : "")}>
		${home.enabled && !solo && (!master || !master.available || headIssues.length) ? html`<div class="home-head">
			${!master ? html`<div class="reason">No master · items with nowhere to go stay with you</div>`
				: !master.available ? html`<div class="reason">Master ${master.label}: ${containerIssue(master)}</div>` : null}
			${headIssues.map((w) => html`<div class="reason warn-line"><${UiIcon} name="warn" /><span>${w}</span></div>`)}</div>` : null}
		${home.broken && !solo ? html`<div class="reason err">Setup file broken</div>` : null}

		${home.templates.length || home.enabled ? html`<${Fold} id="templates" title="Templates" tip=${TIPS.foldTemplates} summary=${inUse ? (inUse.name === home.name ? "In use" : inUse.name) : home.templates.length ? String(home.templates.length) : ""} ...${f}>
			${html`
			${headLine ? html`<div class="muted note">${headLine}</div>` : null}
			${home.templates.length ? html`<div class="list">${home.templates.map((t) => {
				const credit = templateCredit(t, [t.best && !t.applied ? "best fit" : "", t.autoDraft ? "draft" : ""]);
				return html`<div class="list-row">
				<span class="grow">${t.name}${credit ? html`<span class="muted"> · ${credit}</span>` : null}
					${t.warnings?.length ? html`<span class="sub-line warn">${t.warnings.join(" · ")}</span>` : null}</span>
				${t.applied && !(!t.hidden && !home.broken && home.ownChanges) ? html`<span class="muted status">In use</span>` : null}
				${!t.hidden && !home.broken && (!t.applied || home.ownChanges) ? html`<${Btn} tip=${t.applied ? TIPS.reapplyTemplate : TIPS.useTemplate} icon="template"
						onClick=${() => useTemplate(t)}>${t.applied ? "Reapply" : "Use"}<//>` : null}
				${home.enabled ? html`<${Btn} tip=${t.hidden ? TIPS.addBackTemplate : TIPS.hideTemplate} icon=${t.hidden ? "add" : "hide"} onClick=${() => act("setTemplateHidden", { source: t.source, hidden: !t.hidden })}>${t.hidden ? "Add back" : "Hide"}<//>` : null}</div>`;
			})}
				</div>` : null}
			${home.enabled ? (saving ? html`<${SaveTemplate} home=${home} onCancel=${closeSave} onDone=${closeSave} />`
				: html`<div class="save-row"><${Btn} kind="framed" buttonRef=${saveButton} tip=${TIPS.saveTemplate} icon="share" onClick=${() => setSaving(true)}>Save as template<//></div>`) : null}`}
		<//>` : null}

		${home.enabled && (multi || home.areasExcluded?.length) ? html`<${Fold} id="areas" title="Areas" tip=${TIPS.foldAreas} summary=${multi ? String(home.areas.length) : ""} ...${f}>
			${multi ? html`<div class="list">${home.areas.map((ar) => html`<${AreaRow} key=${ar.cell} area=${ar} />`)}</div>` : null}
			${home.areasExcluded?.length ? html`<div class="muted note">Have a setup of their own: ${home.areasExcluded.join(", ")}</div>` : null}<//>` : null}

		${home.enabled ? html`<${Fold} id="keep" title="Keep on player & restock" tip=${TIPS.foldKeep} summary=${!everyOn ? "This home" : ownOf(keep) ? "This home + every home" : "Every home"} ...${f}>
			${keepPicking ? null : html`<${Toggle} label="Also apply every home's rules" on=${everyOn} tip=${TIPS.keepInherit} onChange=${(on) => saveKeep({ ...(keep ?? {}), inherit: on })} />`}
			<${KeepEditor} keep=${keep ?? {}} onSave=${saveKeep} inherited=${everyOn ? home.globalKeep : null} onActive=${setKeepPicking}
				after=${html`<${RestockEditor} keep=${keep ?? {}} onSave=${saveKeep} inherited=${everyOn ? home.globalKeep : null} />
				${home.doors?.length ? html`<div class="section" data-tip=${TIPS.foldDoors}>Doors</div>
					${home.doors.map((d) => html`<${DoorRow} key=${d.ref} door=${d} />`)}` : null}`} /><//>` : null}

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
			${home.backups.length ? html`<${Btn} buttonRef=${restoreButton} kind="disclosure" expanded=${restoring} tip=${TIPS.restoreBackup} icon="restore" onClick=${() => { const on = !restoring; setRestoring(on); if (on) requestAnimationFrame(() => document.querySelector(".detail .list-row.btn.backup")?.focus()); }}>Restore backup<span class="chevron" aria-hidden="true"></span><//>` : null}
			${home.backups.length && restoring ? html`<div class="list dates">${home.backups.map((b) => restoreAsk === b.path
				? html`<div key=${b.path} class="list-row backup-ask"><${InlineConfirm} text=${`Restore ${b.date}?`} note=${home.enabled ? "Replaces your setup." : ""} label="Restore" icon="restore" danger=${home.enabled}
					onYes=${() => { setRestoreAsk(null); act("restoreBackup", { path: b.path }); }}
					onCancel=${() => { setRestoreAsk(null); requestAnimationFrame(() => backupButtons.current[b.path]?.focus()); }} /></div>`
				: html`<button class="list-row btn backup" ref=${(el) => { backupButtons.current[b.path] = el; }} aria-label=${`Restore ${b.date}`} onClick=${() => (home.enabled || home.broken ? setRestoreAsk(b.path) : act("restoreBackup", { path: b.path }))}>
					<span class="grow num">${b.date}</span></button>`)}</div>` : null}
			${home.enabled || home.broken ? html`<div class="save-row">${resetAsk
				? null : html`<${Btn} tip=${TIPS.resetHome} icon="reset" onClick=${() => confirmBox(`Reset ${home.name}'s setup?\n${home.broken ? "The broken file is kept as .bak." : "A backup is kept."}`,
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
		const wait = { pad, keysOnly, done: (code) => { capture = null; setWaiting(false); if (code != null) onChange(code); } };
		capture = wait;
		// In game the plugin's input listener hands over the press too (`captured`): Ultralight's key events may not name
		// the key, and Typing Mode never holds that listener.
		send({ t: "capture", on: true, pad: !!pad, keysOnly: !!keysOnly });
		return () => { if (capture === wait) capture = null; if (!capture) send({ t: "capture", on: false }); };
	}, [waiting]);
	return html`<span class="keybind">
		<button class=${"btn framed" + (waiting ? " waiting" : "")} data-tip=${waiting ? undefined : tip} onClick=${() => setWaiting(!waiting)}>${waiting ? (pad ? "Press a button" : "Press a key") : shown ?? keyName(value)}</button>
		${allowOff && !waiting && value >= 0 ? html`<${Btn} icon="off" onClick=${() => onChange(-1)}>Off<//>`
			: html`<span class="btn iconed off-slot" aria-hidden="true"><${UiIcon} name="off" />Off</span>`}</span>`;
}

function setting(section, key, value) {
	act("applySettings", { settings: { [section]: { [key]: value } } });
}

// Quick keys: held with the modifier, in a set-up home, each runs its verb without a menu ([Input] iQuick*).
// `tip`: what the verb does; every quick key's tip ends with where it works (QUICK_WHERE).
const QUICK_WHERE = " Held with the modifier in a home you set up; elsewhere the key works as usual.";
const QUICK = [{ key: "quickDeposit", label: "Deposit", tip: "Moves your items into their containers; keep rules decide what stays with you." },
	{ key: "quickSortAll", label: "Sort all", tip: "Moves everything in the master and in containers with categories to where it belongs." },
	{ key: "quickRestock", label: "Restock", tip: "Tops you up from your containers to your restock targets." },
	{ key: "quickOpenMaster", label: "Open master", tip: "Opens the master, or the area's own master where an area has one." },
	{ key: "quickSell", label: "Sell", tip: "Sells what is in the sell chest; asks first while Ask before selling is on." },
	// Not a verb (docs/PRISMA-UI.md §4.5): it works wherever the hotkey does, so its tip says where of its own.
	{ key: "quickSearch", label: "Search", tip: "Opens the search: over the game, a search bar; in a menu, the manager's search.",
		where: " Held with the modifier, wherever the hotkey works; elsewhere the key works as usual." }];
// Shift, Ctrl and Alt count on either side (DX codes), so the modifier is named without one.
const sideless = (code) => ({ 54: 42, 157: 29, 184: 56 })[code] ?? code;
const modifierName = (code) => ({ 42: "Shift", 29: "Ctrl", 56: "Alt" })[sideless(code)] ?? keyName(code);
// -2: the modifier is the hotkey, following it (none while the hotkey is a mouse button).
const HOTKEY_MODIFIER = -2;
const modifierKey = (input) => input.quickModifier !== HOTKEY_MODIFIER ? input.quickModifier : input.hotkey > 0 && input.hotkey <= 255 ? input.hotkey : -1;

// Quick keys stay where the player put them (DESIGN §11.1): one key per verb, never the modifier's. A key the modifier or
// another verb has is refused, and the row says whose it is; nothing moves or turns off behind the player's back. Off
// on a row is the one way to unbind a verb. The plugin refuses the same (Settings::Update, core/QuickKeys.h).
function quickHolder(input, which, key) {
	if (key == null || key < 0) return null;
	if (which !== "quickModifier" && sideless(key) === sideless(modifierKey(input))) return "the modifier";
	const q = QUICK.find((q) => q.key !== which && input[q.key] >= 0 && sideless(input[q.key]) === sideless(key));
	return q ? `${q.label}'s key` : null;
}
// Binds `which` (a verb, or the modifier) to `code`; returns why not ("1 is Deposit's key"), or null once sent.
function bindQuick(input, which, code) {
	const key = which === "quickModifier" && code === HOTKEY_MODIFIER ? modifierKey({ ...input, quickModifier: code }) : code;
	const holder = quickHolder(input, which, key);
	if (holder) return `${which === "quickModifier" ? modifierName(key) : keyName(key)} is ${holder}`;
	act("applySettings", { settings: { input: { [which]: code } } });
	return null;
}
// The hotkey, while the modifier follows it (-2), is the modifier: a verb's key is refused the same way.
function bindHotkey(input, code) {
	const holder = input.quickModifier === HOTKEY_MODIFIER && code > 0 && code <= 255 ? quickHolder(input, "quickModifier", code) : null;
	if (holder) return `${keyName(code)} is ${holder}`;
	setting("input", "hotkey", code);
	return null;
}
// Put back: every verb's default key at once (DESIGN §11.1), the modifier left as it is.
const QUICK_KEYS_DEFAULT = { ...QUICK_DEFAULTS, quickSearch: 33 };
const quickKeysDefault = (input) => QUICK.every((q) => input[q.key] === QUICK_KEYS_DEFAULT[q.key]);
function quickKeysPutBack(input) {
	const taken = QUICK.find((q) => sideless(QUICK_KEYS_DEFAULT[q.key]) === sideless(modifierKey(input)));
	if (taken) return `${keyName(QUICK_KEYS_DEFAULT[taken.key])} is the modifier`;
	act("applySettings", { settings: { input: { ...QUICK_KEYS_DEFAULT } } });
	return null;
}

// The Settings section a row is drawn in (SettingsTab), so the manager's search (§4.5) dims the rows it doesn't find there
// and marks the hits; elsewhere (a card's switches) rows are left alone.
const SettingsSection = preact.createContext(null);
function settingDim(section, label) {
	const found = section ? searchNow() : null;
	return { found, dim: found && typeof label === "string" && !found.keys.has(`s:${section}:${label}`.toLowerCase()) ? " gs-dim" : "" };
}

// Ask only for the transition that stops use of an existing container or forgets a learned placement.
function ConfirmToggle({ question, onChange, buttonRef, ...props }) {
	const own = useRef(null);
	const trigger = buttonRef ?? own;
	const [asking, setAsking] = useState(false);
	const close = () => { setAsking(false); focusAfterRender(trigger); };
	if (asking && question) return html`<${InlineConfirm} ...${question} onCancel=${close} onYes=${() => { close(); onChange(!props.on); }} />`;
	return html`<${Toggle} ...${props} buttonRef=${trigger} onChange=${question ? () => setAsking(true) : onChange} />`;
}

// `first`: the card's first focus. `mark`: the icon placed in the world, shown before its switch.
function Toggle({ label, on, onChange, disabled, tip, first, mark, kind, buttonRef, ariaLabel }) {
	const { found, dim } = settingDim(useContext(SettingsSection), label);
	return html`<button ref=${buttonRef} class=${"btn disclosure setting" + dim} role="switch" aria-label=${ariaLabel} aria-checked=${!!on} disabled=${disabled} data-tip=${tip} data-first=${first ? "" : undefined} onClick=${() => onChange(!on)}>
		${kind ? html`<${KindIcon} kind=${kind} />` : null}<span class="grow">${hi(label, found)}</span>${mark ?? null}<span aria-hidden="true" class=${"switch" + (on ? " on" : "")}></span></button>`;
}

function Row({ label, children, disabled, tip }) {
	const { found, dim } = settingDim(useContext(SettingsSection), label);
	return html`<div class=${"line setting" + (disabled ? " off" : "") + dim}><span class="grow" data-tip=${tip}>${hi(label, found)}</span>${children}</div>`;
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
	quickDefaults: "Puts every quick key back to its own: Deposit 1, Sort all 2, Restock 3, Open master 4, Sell 5, Search F.",
	// Settings › Menus
	menuScale: "Makes these menus bigger or smaller. 100 % matches SkyUI's menus and follows your screen height.",
	matchGameUI: "Adapts Dova Stash's colours and font to match your installed Skyrim UI reskin and font mod. Off: uses Dova Stash's default monochrome Jost look.",
	pauseGame: "Stops the world while a Dova Stash menu is open. Off: time runs, and a menu closes when combat starts or you leave.",
	windows: "Moves every window you dragged or resized back to where it started.",
	// Settings › QuickLoot
	quickLoot: "Shows what a container holds and where the selected item goes in QuickLoot's info bar, with a Stash button. Off: QuickLoot looks as it does without Dova Stash.",
	quickLootTags: "Tags items that belong elsewhere in QuickLoot's list, as “Iron Sword > Weapon Rack”. Only in your homes.",
	quickLootIcons: "Shows a container's categories as your SkyUI or I4 icons in QuickLoot's corner, instead of their names.",
	// Settings › World
	activatePrompt: "Looking at a container shows what it takes, as “Chest (Weapons)”. Off: just its name. Nothing is written to your save.",
	overlay: "Floats your own category icons above the containers around you, in your homes.",
	lineOfSight: "Hides the icons of containers behind walls.",
	range: "Icons show for containers up to this far away.",
	maxIcons: "Only the nearest ones show, up to this many.",
	iconSize: "Their size up close; icons shrink with distance.",
	// Settings › Sorting
	sortOnArrival: "Anything put into the master sorts automatically once neither QuickLoot IE nor the container menu is active on it.",
	sortOnClose: "Closing the master sorts what is left in it.",
	restockAfterDeposit: "After a Deposit, tops you up from your containers to every restock target. Without one, nothing happens.",
	restockOnLeave: "When you leave a home, tops you up from its containers to every restock target. Without one, nothing happens. A door can be marked to always or never do it: press the hotkey at the door.",
	// A door's card
	doorRestock: "What taking this door does about Restock: tops you up from this home's containers to every restock target, before the door moves you.",
	doorAuto: "As Restock on leaving says: restocks when the door leads out of the home and it can tell.",
	doorAutoPlain: "Nothing: this door leads to no other cell.",
	doorAlways: "Restocks every time you take this door, wherever it leads, even with Restock on leaving off.",
	doorNever: "Never restocks because of this door, not even on leaving through it.",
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
	// Keep on player & restock (Settings › Keep on player & restock and the Home tab)
	keepAlways: "Deposit leaves these on you: all of each, or the number before it. What is kept whole a sell chest never sells. Worn, favorited and quest items stay without a rule.",
	keepNever: "Deposit takes these even when a keep rule or a restock target would leave some. Keep wins over Never.",
	keepNeverHome: "Deposit takes these even when a keep rule, a restock target or every home's rules would leave some. Keep wins over Never.",
	keepRestocked: "Deposit also leaves what Restock tops you up to.",
	restockTargets: "Carry this many: Restock tops you up from your containers, and Deposit leaves them on you.",
	countChip: "Set how many",
	missingFilter: "This filter was deleted, or Filters.json lost it. The rule stays and does nothing until a filter of that name is made again or restored.",
	countKeep: "How many to keep; empty keeps all. ↑ ↓ change it, Enter saves.",
	countRestock: "How many to carry. ↑ ↓ change it, Enter saves.",
	inheritedRules: "Every home's rules (Settings › Keep on player & restock). They apply here after this home's own.",
	keepInherit: "This home's rules come first; every home's rules cover the rest. Off: only this home's rules.",
	// Settings › Templates
	autoEnable: "Sets a home up from its template as soon as you walk in, instead of asking. Not in a home you reset.",
	saveTemplate: "Saves this home's setup as a template, to bring back after a reset or to share.",
	catalogue: "Every template in Data/SKSE/Plugins/DovaStash/Templates. One is offered in its home when its plugins are loaded.",
	homeTemplates: "The templates this home offers, the one in use first. Use, hide or reapply them in Manage home › Home › Templates.",
	everyHomeTemplates: "What applies in every home: setting homes up from templates, and every template installed.",
	catalogueInstalled: "Only templates for homes whose mods are loaded.",
	catalogueAll: "Every template, its home's mods loaded or not.",
	// Settings › Troubleshooting
	problems: "What went wrong loading categories, templates and settings, mods that sort homes themselves, and this home's warnings.",
	logLevel: "How much goes into DovaStash.log (About says where it is). Trace logs everything, for a bug report.",
	resetSettings: "Puts every setting back to its default. Your hotkeys, quick keys and keep rules stay.",
	spotLand: "Opens the menu on the row where it is kept",
	// Home tab
	foldTemplates: "Templates made for this home. Using one sets the master, sell chest and categories; learned items and keep rules stay, and nothing is moved.",
	foldAreas: "The cells this home spans. Containers in another area are used while it is loaded or when persistent; displays fill only in the area you are in.",
	foldKeep: "What Deposit leaves on you in this home, and what Restock tops you up to.",
	foldDoors: "Doors you marked to restock when used, or never. Mark one with the hotkey at the door; Automatic takes it off this list.",
	foldSelling: "Sells what is in the sell chest at a merchant's price, only when you choose Sell or after the auto-sell delay. Stolen, improved, quest and kept items stay.",
	foldFile: "This home's setup and its last 5 versions, in the DovaStash/Layouts folder beside the log (About says where). Restore one or start over.",
	useTemplate: "Sets this home up from this template: master, sell chest and categories. Learned items and keep rules stay; nothing is moved.",
	reapplyTemplate: "Puts the template's master, sell chest and categories back, undoing your changes to them. Nothing is moved.",
	hideTemplate: "Stops offering this template in this home. The file stays; Add back undoes it.",
	addBackTemplate: "Offers this template in this home again.",
	exportLearned: "Saves where you put items by hand, so they go to the same containers for anyone using the template. Off: share it without your habits.",
	restoreBackup: "Puts this home's setup back to an earlier copy; the current one is backed up first.",
	resetHome: "Clears this home's setup to start over; it is backed up first.",
	removeArea: "Takes this area out of the home: its containers are no longer used from here. No items are moved.",
	// A container
	storage: "On: Deposit and Sort all send it the items of its categories. Off: nothing is sorted or learned into it; what is inside and its categories stay.",
	roleMaster: "Items with no other container go here. Making it the master clears its categories and what it learned.",
	roleSell: "What goes in is sold when you choose Sell, or after the auto-sell delay. Stolen, improved, quest and kept items stay.",
	stopSelling: "It stays Storage with its categories; nothing in it is sold.",
	clearCategories: "Removes every category; its learned items stay.",
	removeContainer: "Takes it out of the setup; what is inside stays. Put items in by hand and it is learned again; Off keeps it out for good.",
	learned: "Items that go here because you put them here by hand.",
	forgetLearned: "Forgets the items learned for this container: they go by category again. No items are moved.",
	askAgain: "Lets Dova Stash suggest this category for this container again.",
	askAgainAll: "Lets Dova Stash suggest every declined category for this container again.",
	// A display, a mannequin
	autoFill: "Deposit, Sort all and Fill now fill it with what fits, from what you carry and store. Nothing is taken off it.",
	autoDress: "Deposit, Sort all and Redress dress it from what you carry and store.",
	manualFill: "Use Fill now to fill this display. Deposit and Sort all leave it alone.",
	manualDress: "Use Redress to dress this mannequin. Deposit and Sort all leave it alone.",
	includeWhenEnabled: "Use this display when its type is enabled in the home's Fill menu.",
	fillNow: "Fills it now with what fits: what Deposit would move, and what you store.",
	learnedDisplay: "Dova Stash remembers what you placed by hand, puts it back with priority on Deposit and Sort all, and never puts anything else on it.",
	autoFillLearned: "Turning this on forgets what you placed by hand and follows the home's fill settings.",
	putBack: "Puts back what you placed on it that is gone, from what you carry and store. Nothing else goes on it.",
	dressByCategory: "Choose categories for its best matching armor set. Leave them empty for any armor.",
	dressSet: "Choose an armor set to use when dressing this mannequin, including sets from mods.",
	dressOutfit: "Choose its current outfit or one you saved. Dova Stash remembers the pieces in your setup and templates.",
	outfitRow: "Pick a saved outfit, or name and save this one",
	newOutfit: "Saves what it wears under a name, to dress any mannequin in it",
	nameOutfit: "Saves its outfit under a name, to dress any mannequin in it",
	customOutfit: "It wears pieces its set or outfit wouldn't put on. Keep outfit makes them its outfit; Redress puts back what it should wear.",
	keepOutfit: "Makes what it wears its outfit",
	keepOutfitSet: "Makes what it wears its outfit, in place of its set",
	redress: "Puts worn armor that doesn't match back in your containers and dresses it now.",
	putBackOutfit: "Dresses it again in what you put on it by hand, from what you carry and store. Nothing else goes on it.",
	dressByHand: "Opens its inventory to dress it yourself. With learning on, what it wears when you close it becomes its outfit.",
	stashArmor: "Takes off all its armor and puts it in your containers.",
	stashArmorAutoFill: "Auto-fill would dress it again at the next Deposit: turn Auto-fill off first",
	unownedSets: "Lists every armor set in your load order, not only the ones you have pieces of.",
	displaysToFill: "Choose which displays to use in this home and when to fill them.",
	useAll: "Adds every one of these not in the setup yet; ignored ones stay off.",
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
const SECTION_GROUPS = [
	["Hotkey", "Menus", "World", "QuickLoot"],
	["Sorting", "Keep rules", "Learning"],
	["Displays", "Crafting", "Selling"],
	["Templates", "Custom filters", "Troubleshooting"],
];
const SECTIONS = SECTION_GROUPS.flat();
// A section's name as shown, where it differs from its key: the key stays what store.prefs ("settings.section", the
// scroll places) and the search's nav hold (the user's rename, 2026-12-11: "Keep rules" to "Keep on player & restock",
// since the section has the Restock switches too).
const SECTION_LABELS = { "Keep rules": "Keep on player & restock" };
const sectionLabel = (name) => SECTION_LABELS[name] ?? name;

// The section rail: picks the one section the pane shows.
function SectionRail({ body, active, onPick }) {
	const found = searchNow();  // the manager's search (§4.5): a section with nothing it finds dims
	return html`<div class="rail sections"><div class="rail-list">${SECTIONS.map((name) => html`<button key=${name} class=${"item" + (active === name ? " on" : "") + (SECTION_GROUPS.some((g, i) => i && g[0] === name) ? " group-start" : "")
		+ (found && !found.sections.has(name) ? " gs-dim" : "")} aria-current=${active === name} onClick=${() => onPick(name)}><span class="name">${hi(sectionLabel(name), found)}</span></button>`)}</div></div>`;
}

// Every template installed or not, as the old Templates page listed them: what it needs, what stops it.
// Settings › Templates' first group (the user's ask, 2026-12-10): "This Home <name>", the templates the plugin offers the
// home the player is in (`home.templates`: its own match, the chosen one first, then the others and the hidden ones,
// as the Home tab lists them), in the catalogue's rows with their state (In use, Hidden), then Save as template for
// <name>, whose form opens under it (never the Home tab: backing out stays here). Outside a home, or in one nothing
// fits and not set up, the group is not shown.
function HomeTemplates() {
	const home = store.home;
	const [saving, setSaving] = useState(false);
	const saveRow = useRef(null);
	const closeSave = () => { setSaving(false); focusAfterRender(saveRow); };
	useLayer(saving, closeSave);
	if (!homeTemplatesShown()) return null;
	return html`<div class="section" data-tip=${TIPS.homeTemplates}>This Home ${home.name}</div>
		${home.templates.length ? html`<div class="list">${home.templates.map((t) => {
			const credit = templateCredit(t, [t.best && !t.applied ? "best fit" : "", t.autoDraft ? "draft" : ""]);
			return html`<div key=${t.source} class="list-row catalogue"><span class="grow">${t.name}${credit ? html`<span class="muted"> · ${credit}</span>` : null}</span>
				${t.applied ? html`<span class="muted status">In use</span>` : t.hidden ? html`<span class="muted status">Hidden</span>` : null}</div>`;
		})}</div>` : null}
		${home.enabled ? html`<button ref=${saveRow} class="btn disclosure setting" aria-expanded=${saving} data-tip=${TIPS.saveTemplate} onClick=${() => (saving ? closeSave() : setSaving(true))}>
			<span class="grow">Save as template for ${home.name}</span><span class="chevron" aria-hidden="true"></span></button>
			${saving ? html`<${SaveTemplate} home=${home} onCancel=${closeSave} onDone=${closeSave} />` : null}` : null}`;
}
function homeTemplatesShown() {
	const home = store.home;
	return store.ctx?.kind !== "settings" && !!home?.inHome && (home.templates?.length > 0 || !!home.enabled);
}

// The catalogue folds (the user's ask, 2026-12-10: "Catalogue should be collapsed by default"): one row with its count,
// kept open or closed as it was left (settings.catalogue); Esc folds it back, focus on its row.
function TemplateCatalogue({ templates }) {
	const [all, setAll] = usePref("settings.allTemplates", false);
	const [open, setOpen] = usePref("settings.catalogue", false);
	const head = useRef(null);
	useLayer(open && templates.length > 0, () => { setOpen(false); focusAfterRender(head); });
	const shown = templates.filter((t) => all || t.installed);
	const status = (t) => t.homeMissing ? "home not loaded" : t.missing?.length ? `needs ${t.missing.join(", ")}` : t.conflicts?.length ? `off beside ${t.conflicts.join(", ")}` : "";
	const more = templates.some((t) => !t.installed);
	const installed = templates.filter((t) => t.installed).length;
	if (!templates.length) return html`<div class="line setting"><span class="grow" data-tip=${TIPS.catalogue}>Catalogue</span><span class="muted">No templates</span></div>`;
	const fold = html`<button ref=${head} class="btn disclosure setting catalogue-fold" aria-expanded=${open} data-tip=${TIPS.catalogue} onClick=${() => setOpen(!open)}>
		<span class="grow">Catalogue</span><span class="muted num">${plural(shown.length, "template", "templates")}</span><span class="chevron" aria-hidden="true"></span></button>`;
	if (!open) return fold;
	// The filter is a setting's row (its name left, the dropdown at the right), as Materials is: not a bar across the pane.
	return html`${fold}${more ? html`<${Row} label="Show"><${Dropdown} label="Show" shown=${false} value=${all} onChange=${setAll} options=${[
		{ value: false, label: "Installed", count: installed, tip: TIPS.catalogueInstalled },
		{ value: true, label: "All", count: templates.length, tip: TIPS.catalogueAll }]} /><//>` : null}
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

// Settings › Custom filters (the user's ask, 2026-12-11: "a dedicated view that shows all custom filters, which could then
// track where it's being used and the option to delete them when none of them are being used"). Every saved filter, its
// mark and how many places use it; a row unfolds under itself (one at a time, folded at first, kept as left) into where it
// is used and its builder, whose bin deletes it once nothing uses it (DESIGN §7.3). Nothing of it shows anywhere else.
function CustomFilters() {
	const filters = store.home?.filters ?? [];
	const [open, setOpen] = usePref("settings.filter", "");
	const list = useRef(null);
	const shown = filters.find((f) => f.id === open) ?? null;
	const fold = () => {
		const was = open;
		setOpen("");
		requestAnimationFrame(() => list.current?.querySelector(`[data-filter-row="${CSS.escape(was)}"]`)?.focus());
	};
	useLayer(!!shown && !shown.spec, fold);  // the builder has its own Esc
	if (!filters.length) return html`<div class="muted note">None saved · make one with Advanced in any category picker</div>`;
	return html`<div class="custom-filters" ref=${list}>${filters.map((f) => {
		const uses = f.uses ?? [];
		const on = shown?.id === f.id;
		return html`<${preact.Fragment} key=${f.id}><button class="btn disclosure setting custom-filter" data-filter-row=${f.id} aria-expanded=${on}
			data-tip=${on ? "Fold" : "Where it's used, and its conditions"} onClick=${() => (on ? fold() : setOpen(f.id))}>
			<${Mark} p=${f.id} /><span class="grow">${f.name}</span><span class="muted num">${uses.length ? placesText(uses.length) : "Unused"}</span><span class="chevron" aria-hidden="true"></span></button>
			${on ? html`<div class="custom-filter-open">${uses.length ? html`<${FilterPlaces} uses=${uses} />` : null}
				${f.spec ? html`<div class="picker"><${FilterBuilder} id=${f.id} patterns=${[]} inSettings=${true} onClose=${fold} onDone=${fold} /></div>`
					: html`<${HandWrittenFilter} filter=${f} uses=${uses} onDeleted=${fold} />`}</div>` : null}<//>`;
	})}</div>`;
}

// Where a filter is used, one line each: this home's places, and every home's keep rules, go there (a container's or
// display's card, the home's keep rules, Settings' keep rules); another home's are named only, as it isn't loaded.
function FilterPlaces({ uses }) {
	return html`<div class="filter-places" role="list" aria-label="Used in">${uses.map((u, i) => {
		const nav = useNav(u);
		const kind = u.kind === "display" ? store.displays?.rows?.find((r) => u.ref && refKey(r.ref) === refKey(u.ref))?.kind : null;
		const icon = kind && KIND_ICONS[kind] ? html`<svg class="ui-icon kind-icon" viewBox="0 0 32 32" aria-hidden="true">${KIND_ICONS[kind]}</svg>` : html`<${UiIcon} name=${USE_ICONS[u.kind] ?? "chest"} />`;
		return nav ? html`<button key=${i} role="listitem" class="btn iconed place-link" data-tip=${`Go to ${useName(u)}`} onClick=${() => searchGo({ nav, key: "", label: useName(u) })}>${icon}${useName(u)}</button>`
			: html`<div key=${i} role="listitem" class="line place-far muted" data-tip=${u.home ? `${u.home} isn't loaded` : undefined}>${icon}<span>${useName(u)}</span></div>`;
	})}</div>`;
}
const USE_ICONS = { container: "chest", sell: "sell", display: "chest", keep: "remember", everyHome: "remember", file: "warn" };
// Where a place is in the menus: this home's (while the manager is on it), and every home's keep rules; else nowhere.
function useNav(u) {
	if (u.kind === "everyHome") return { tab: "settings", section: "Keep rules" };
	if (!u.here || !store.home?.inHome || !store.home.enabled) return null;
	if (u.kind === "keep") return { tab: "home", part: "keep" };
	if (u.kind === "display") return { tab: "displays", sel: u.ref };
	if (u.kind === "container" || u.kind === "sell") return { tab: "containers", sel: u.ref };
	return null;
}

// A filter written by hand with something the builder has no row for (formLists, say): no builder; deleted the same way,
// only once nothing uses it.
function HandWrittenFilter({ filter, uses, onDeleted }) {
	const [asking, setAsking] = useState(false);
	const bin = useRef(null);
	if (asking && !uses.length) return html`<div class="line"><${InlineConfirm} text=${`Delete ${filter.name}?`} note="Nothing uses it." label="Delete" icon="trash"
		onYes=${() => { setAsking(false); act("deleteFilter", { id: filter.id }); onDeleted(); }} onCancel=${() => { setAsking(false); focusAfterRender(bin); }} /></div>`;
	return html`<div class="line"><span class="muted grow">Written by hand · edit it in Filters.json</span>
		<${IconBtn} buttonRef=${bin} cls=${"filter-delete" + (uses.length ? " in-use" : "")} icon="trash" label=${FILTER_TIPS.del}
			tip=${uses.length ? `Used in ${placesText(uses.length)}: delete it once nothing uses it` : FILTER_TIPS.del} disabled=${uses.length > 0} onClick=${() => setAsking(true)} /></div>`;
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
			<div class="muted">Log: Documents/My Games/${g.vr ? "Skyrim VR" : "Skyrim Special Edition"}/SKSE/DovaStash.log · your setups and templates in SKSE/DovaStash</div>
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
	// A key binding refused in place: { row, text } under the row that asked ("1 is Deposit's key"), until the next try.
	const [keyNote, setKeyNote] = useState(null);
	useSolo(keepPicking);
	if (!g?.settings) return html`<div class="manager-main"><div class="detail"></div></div>`;
	const pick = (name) => {
		setKeyNote(null);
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
	// Only the player's removal of a rule may leave none (Controller::SetGlobalKeep).
	const saveGlobalKeep = (keep, removed) => act("setGlobalKeep", { keep, ...(removed ? { clear: true } : {}) });
	// Each section lists every setting under the rail's name for it: nothing hides behind a disclosure (the user's rule,
	// 2026-12-08: "Its just 3 more options"). The rail names the section, so the pane doesn't again; a group inside a
	// section gets a heading (Quick keys).
	const head = (text, tip) => html`<div class="section" data-tip=${tip}>${text}</div>`;
	const tryKey = (row, why) => setKeyNote(why ? { row, text: why } : null);
	const keyNoteFor = (row) => keyNote?.row === row ? html`<div class="reason note" role="status">${keyNote.text}</div>` : null;
	return html`<div class="manager-main">${keepPicking ? null : html`<${SectionRail} active=${active} onPick=${pick} />`}<${SettingsSection.Provider} value=${active}><div key=${active} class=${"detail settings" + (keepPicking ? " solo" : "")} ref=${body}>
		${active === "Hotkey" ? html`		<${Row} label="Keyboard" tip=${TIPS.hotkey}><${KeyBind} value=${v.input.hotkey} tip=${TIPS.hotkey} onChange=${(x) => tryKey("hotkey", bindHotkey(v.input, x))} /><//>
		${keyNoteFor("hotkey")}
		${g.hotkeyClash ? html`<div class="reason note">${keyName(v.input.hotkey)} is also ${g.hotkeyClash}</div>` : null}
		<${Row} label="Gamepad" tip=${TIPS.gamepad}><${KeyBind} pad=${true} allowOff=${true} value=${v.input.gamepadHotkey} tip=${TIPS.gamepad} onChange=${(x) => set1("input", "gamepadHotkey", x)} /><//>
		${g.gamepadClash ? html`<div class="reason note">${keyName(v.input.gamepadHotkey)} is also ${g.gamepadClash}</div>` : null}
		${g.vr ? null : html`${head("Quick keys", "In a home you set up: hold the modifier and press a key.")}
		<${Toggle} label="Modifier same as hotkey" on=${v.input.quickModifier === HOTKEY_MODIFIER} tip=${TIPS.quickSame}
			onChange=${(x) => tryKey("quickSame", bindQuick(v.input, "quickModifier", x ? HOTKEY_MODIFIER : modifierKey(v.input) >= 0 ? modifierKey(v.input) : 42))} />
		${keyNoteFor("quickSame")}
		${v.input.quickModifier === HOTKEY_MODIFIER ? null : html`<${Row} label="Modifier" tip=${TIPS.quickModifier}><${KeyBind} keysOnly=${true} allowOff=${true} value=${v.input.quickModifier} shown=${v.input.quickModifier >= 0 ? modifierName(v.input.quickModifier) : null}
			tip=${TIPS.quickModifier} onChange=${(x) => tryKey("quickModifier", bindQuick(v.input, "quickModifier", x))} /><//>${keyNoteFor("quickModifier")}`}
		${modifierKey(v.input) >= 0 ? QUICK.map((q) => html`<${Row} key=${q.key} label=${q.label} tip=${q.tip + (q.where ?? QUICK_WHERE)}><${KeyBind} allowOff=${true} value=${v.input[q.key]} tip=${q.tip + (q.where ?? QUICK_WHERE)}
			onChange=${(x) => tryKey(q.key, bindQuick(v.input, q.key, x))} /><//>${keyNoteFor(q.key)}`) : null}
		${modifierKey(v.input) >= 0 && !quickKeysDefault(v.input) ? html`<${Row} label="Default keys" tip=${TIPS.quickDefaults}><${Btn} kind="framed" tip=${TIPS.quickDefaults} icon="reset"
			onClick=${() => tryKey("quickDefaults", quickKeysPutBack(v.input))}>Put back<//><//>` : null}
		${keyNoteFor("quickDefaults")}`}
		` : null}
		${active === "Menus" ? html`		<${Row} label="Size" tip=${TIPS.menuScale}>${step("ui", "scale", 85, 190, 5, (x) => `${x}%`)}<//>
		${tog("Match game UI skin and font", "ui", "matchGameUI", TIPS.matchGameUI)}
		${tog("Pause the game", "ui", "pauseGame", TIPS.pauseGame)}
		${hasLayout ? html`<${Row} label="Windows" tip=${TIPS.windows}><${Btn} kind="framed" tip=${TIPS.windows} icon="reset" onClick=${resetLayout}>Put back<//><//>` : null}
		` : null}
		${active === "Sorting" ? html`		${tog("Sort what reaches the master", "sorting", "sortOnArrival", TIPS.sortOnArrival)}
		${tog("Sort when the master closes", "sorting", "distributeOnMasterClose", TIPS.sortOnClose)}
		` : null}
		${active === "Displays" ? html`
		${head("Defaults for all homes", "Override these settings in a home's Displays tab under Fill. Learned displays stay as you placed them.")}
		${FILL_SWITCHES.map((k) => html`<${FillRule} key=${k.kind} k=${k} mode=${v.sorting.fillDisplays} manual=${v.sorting.manualFill ?? 0}
			onEnable=${(next) => set1("sorting", "fillDisplays", next)} onTiming=${(next) => set1("sorting", "manualFill", next)} />`)}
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
		${active === "World" ? html`		${tog("Categories in the prompt", "integrations", "activatePrompt", TIPS.activatePrompt)}
		${head("Icons over containers", TIPS.overlay)}
		${g.vr ? html`<div class="muted note">No floating icons on VR</div>` : html`${tog("Show", "overlay", "enabled", TIPS.overlay)}
		${tog("Only in line of sight", "overlay", "requireLineOfSight", TIPS.lineOfSight, overlayOff)}
		<${Row} label="Range" tip=${TIPS.range} disabled=${overlayOff}>${step("overlay", "radius", 100, 5000, 100, (x) => `${Math.round(x / 70)} m`, overlayOff)}<//>
		<${Row} label="Icons at most" tip=${TIPS.maxIcons} disabled=${overlayOff}>${step("overlay", "maxIcons", 1, 32, 1, null, overlayOff)}<//>
		<${Row} label="Icon size" tip=${TIPS.iconSize} disabled=${overlayOff}>${step("overlay", "iconSize", 8, 128, 4, null, overlayOff)}<//>`}
		` : null}
		${active === "Keep rules" ? html`		${g.globalKeep ? html`<${KeepEditor} keep=${g.globalKeep} onSave=${saveGlobalKeep} onActive=${setKeepPicking}
			after=${html`<${RestockEditor} keep=${g.globalKeep} onSave=${saveGlobalKeep} />`} />` : null}
		${tog("Restock after Deposit", "sorting", "restockAfterDeposit", TIPS.restockAfterDeposit)}
		${tog("Restock on leaving", "sorting", "restockOnLeave", TIPS.restockOnLeave)}
		` : null}
		${active === "Custom filters" ? html`<${CustomFilters} />` : null}
		${active === "Templates" ? html`		<${HomeTemplates} />
		${homeTemplatesShown() ? head("Every home", TIPS.everyHomeTemplates) : null}
		${tog("Set up homes from templates", "templates", "autoEnable", TIPS.autoEnable)}
		<${TemplateCatalogue} templates=${g.templates ?? []} />
		` : null}
		${active === "Troubleshooting" ? html`		<${Row} label="Log" tip=${TIPS.logLevel}><${Dropdown} label="Log" shown=${false} value=${v.general.logLevel} options=${LEVELS.map((label, value) => ({ value, label }))}
			onChange=${(x) => set1("general", "logLevel", x)} /><//>
		<${Btn} kind="framed" tip=${TIPS.resetSettings} icon="reset" onClick=${() => confirmBox("Reset every setting?\nThe hotkey stays.", "Reset settings", () => act("resetSettings", {}))}>Reset settings<//>
		<${Diagnostics} g=${g} />
		<${About} g=${g} v=${v} />
		` : null}
	</div><//></div>`;
}

// ---- Global search (docs/PRISMA-UI.md §4.5) ------------------------------------------------------------------------
// One search for everything the menus already search, from one index built from the snapshots the page has (home,
// displays, global) and rebuilt only when one of them changes: no plugin round trip per key. In the manager (the icon
// after the tabs, or the search chord) the tabs and rows that don't match dim and the hits are marked; over the game (the
// chord, PrismaStashUI::OpenSearch) the spotlight lists the matches by kind.

// Settings' rows as the Settings tab draws them: [section, the row's label, its tip, the heading it sits under, the name
// a result shows when the label alone says too little]. A row is found by its label, its heading and its tip.
const SETTING_ROWS = [
	["Hotkey", "Keyboard", TIPS.hotkey], ["Hotkey", "Gamepad", TIPS.gamepad],
	["Hotkey", "Modifier same as hotkey", TIPS.quickSame, "Quick keys"], ["Hotkey", "Modifier", TIPS.quickModifier, "Quick keys"],
	...QUICK.map((q) => ["Hotkey", q.label, q.tip, "Quick keys"]), ["Hotkey", "Default keys", TIPS.quickDefaults, "Quick keys"],
	["Menus", "Size", TIPS.menuScale], ["Menus", "Match game UI skin and font", TIPS.matchGameUI], ["Menus", "Pause the game", TIPS.pauseGame], ["Menus", "Windows", TIPS.windows],
	["QuickLoot", "Info bar and button", TIPS.quickLoot], ["QuickLoot", "Where items belong", TIPS.quickLootTags], ["QuickLoot", "Category icons", TIPS.quickLootIcons],
	["World", "Categories in the prompt", TIPS.activatePrompt], ["World", "Show", TIPS.overlay, "Icons over containers", "Show icons over containers"],
	["World", "Only in line of sight", TIPS.lineOfSight, "Icons over containers"], ["World", "Range", TIPS.range, "Icons over containers"],
	["World", "Icons at most", TIPS.maxIcons, "Icons over containers"], ["World", "Icon size", TIPS.iconSize, "Icons over containers"],
	["Sorting", "Sort what reaches the master", TIPS.sortOnArrival], ["Sorting", "Sort when the master closes", TIPS.sortOnClose],
	...FILL_SWITCHES.map((k) => ["Displays", k.label, k.tip, "Defaults for all homes"]),
	["Learning", "Learn where you put things", TIPS.learn], ["Learning", "Suggest a category after", TIPS.suggest],
	["Crafting", "Materials", TIPS.materials], ["Crafting", "Include weapons, armor and ammo", TIPS.craftingGear],
	["Selling", "Price", TIPS.price], ["Selling", "Auto-sell delay", TIPS.autoSell], ["Selling", "Ask before selling", TIPS.confirmSell],
	["Keep rules", "Restock after Deposit", TIPS.restockAfterDeposit], ["Keep rules", "Restock on leaving", TIPS.restockOnLeave],
	["Templates", "Set up homes from templates", TIPS.autoEnable],
	["Troubleshooting", "Log", TIPS.logLevel], ["Troubleshooting", "Reset settings", TIPS.resetSettings],
];
const ROLE_WORDS = { master: "Master", sell: "Sell chest", off: "Off", sorted: "" };
const HOME_PARTS = [["templates", "Templates", TIPS.foldTemplates], ["areas", "Areas", TIPS.foldAreas], ["keep", "Keep on player & restock", TIPS.foldKeep],
	["selling", "Selling", TIPS.foldSelling], ["file", "Setup file", TIPS.foldFile]];
const SEARCH_GROUPS = { containers: "Containers", displays: "Displays", categories: "Categories", learned: "Learned", home: "Home", settings: "Settings" };

// An entry: `group` (the spotlight's heading), `tab` (the manager's), `key` (what a pane dims by), `label` and `sub` (what a
// result reads), `value` (a count with its unit), `terms` (more it is found by), `tip` (found by too, ranked last), `nav`
// (where picking it goes: tab, sel, rail search, part, section, row, item), `card` (the card the spotlight opens for it),
// and its mark (`p` a category, `logo`, `kind` a display kind, `ui` one of ours).
function searchEntry(e) {
	const terms = (e.terms ?? []).filter((t) => typeof t === "string" && t);
	e.terms = terms;
	e.lower = e.label.toLowerCase();
	e.termsLower = terms.map((t) => t.toLowerCase());
	e.hay = [e.lower, ...e.termsLower].join(" · ");
	e.tipLower = (e.tip ?? "").toLowerCase();
	return e;
}

const searchCache = { home: undefined, displays: undefined, global: undefined, index: [], q: null, of: null, result: null };

// The index, rebuilt only when a snapshot it reads was replaced (each message brings a new object).
function searchIndex() {
	const c = searchCache;
	if (c.home === store.home && c.displays === store.displays && c.global === store.global) return c.index;
	Object.assign(c, { home: store.home, displays: store.displays, global: store.global });
	const out = [];
	const add = (e) => out.push(searchEntry(e));
	const home = store.home;
	const g = store.global;
	if (home?.inHome && home.enabled) {
		const tree = categoryTree();
		const parentOf = new Map();
		for (const n of tree?.nodes ?? []) for (const i of n.children ?? []) parentOf.set(tree.nodes[i].id, n);
		const takes = (r, id) => r.patterns.some((p) => patternMatches(p, id));
		for (const row of home.containers) {
			const role = roleOf(row);
			const routes = uncovered(row.patterns);
			const covered = tree ? tree.nodes.filter((n) => takes(row, n.id)).map((n) => n.name) : [];
			const learnedHere = (home.learned ?? []).filter((l) => l.container === row.ref).map((l) => l.name);  // past learnedText's four
			add({ group: SEARCH_GROUPS.containers, tab: "containers", key: "c:" + row.ref, label: row.label, learned: row.learned > 0,
				sub: !row.available ? containerStatus(row) ?? "" : role === null ? "Not set up" : [ROLE_WORDS[role], role === "master" ? "" : row.patterns.includes("*") ? "Everything" : routesText(row.patterns)].filter(Boolean).join(" · "),
				terms: [row.gameName, ROLE_WORDS[role], role === "sell" ? "sell" : "", ...routes.map(patternName), ...covered, row.learnedText, ...learnedHere, row.area],
				items: learnedHere.map((name) => ({ name })),
				nav: { tab: "containers", sel: row.ref }, card: { kind: "container", ref: row.ref, name: row.label },
				logo: role === "master", p: role === "sell" ? (store.icons?.has("@sell") ? "@sell" : "*") : role === "sorted" && routes.length ? routes[0] : null, ui: "", boost: 6 });
		}
		const ds = store.displays;
		if (ds?.rows?.length && ds.enabled !== false) {
			const entries = displayEntries(ds.rows);
			for (const row of entries) {
				const name = displayName(row, entries);
				// "empty" and "full" are summaries, never item names. Keep actual contents first when
				// the same name is also in an outfit, a learned list or the display's own targets.
				const held = row.empty || (!row.holdsNames && row.holds === "full") ? [] : heldNames(row);
				const items = displayItems(row);
				const kind = FILL_KINDS.find((k) => k.kind === row.kind);
				const first = row.isCase ? row.slots[0] : row;
				const kindWord = row.kindName ?? kind?.label ?? "";
				const shownHeld = held.filter((h) => h.toLowerCase() !== name.toLowerCase());
				add({ group: SEARCH_GROUPS.displays, tab: "displays", key: "d:" + row.ref, label: name, ring: displayRing(row), learned: !!row.learned,
					sub: [name.toLowerCase().includes(kindWord.toLowerCase()) ? "" : kindWord,
						shownHeld.length > 2 ? `${shownHeld.slice(0, 2).join(", ")} +${shownHeld.length - 2}` : shownHeld.join(", ")].filter(Boolean).join(" · "),
					terms: [row.kindName, kind?.label, row.area, ...items.map((it) => it.name), ...(row.categories ?? []).map(patternName), row.categoriesText],
					nav: { tab: "displays", sel: row.ref },
					card: { kind: first.kind === "mannequin" || first.mannequin ? "mannequin" : "display", ref: first.ref, label: name, displayKind: first.kind, plaque: !!first.plaque },
					kind: row.isCase ? "case" : row.kind, boost: 5,
					items,
					kindSub: name.toLowerCase().includes(kindWord.toLowerCase()) ? "" : kindWord });
			}
		}
		// The category tree, with what is stored of each (Retrieve's counts) and which containers take it: picking one lists
		// those containers (the Containers rail's own search finds a container by its categories).
		for (const n of tree?.nodes ?? []) {
			if (isFilterId(n.id) || n.id === "user") continue;
			const takers = home.containers.filter((r) => takes(r, n.id)).map((r) => r.label);
			add({ group: SEARCH_GROUPS.categories, tab: "containers", key: "k:" + n.id, label: n.name,
				sub: takers.length ? (takers.length > 2 ? `${takers.slice(0, 2).join(", ")} +${takers.length - 2}` : takers.join(", ")) : parentOf.get(n.id)?.name ?? "",
				value: n.count > 0 ? `${grouped(n.count)} ${n.count === 1 ? "item" : "items"}` : "",
				terms: [parentOf.get(n.id)?.name], nav: { tab: "containers", rail: n.name }, p: (n.children ?? []).length ? n.id + ".*" : n.id, boost: 4 });
		}
		for (const f of home.filters ?? []) {
			add({ group: SEARCH_GROUPS.categories, tab: "containers", key: "k:" + f.id, label: f.name, sub: "Filter", terms: ["filter", f.parent ? patternName(f.parent) : ""],
				nav: { tab: "containers", rail: f.name }, p: f.id, boost: 4 });
		}
		for (const l of home.learned ?? []) {
			add({ group: SEARCH_GROUPS.learned, tab: "containers", key: "l:" + l.item, label: l.name, sub: l.containerLabel, terms: [l.containerLabel], learned: true,
				nav: { tab: "containers", sel: l.container, learned: l.container, item: l.item }, ui: "deposit", boost: 2 });
		}
		const multi = (home.areas?.length ?? 0) > 1;
		for (const [id, label, tip] of HOME_PARTS) {
			if ((id === "areas" && !multi) || (id === "doors" && !home.doors?.length) || (id === "selling" && !home.sell && !home.sales?.length)) continue;
			add({ group: SEARCH_GROUPS.home, tab: "home", key: "part:" + id, label, sub: "Home", tip, nav: { tab: "home", part: id }, ui: "home", boost: 1 });
		}
		for (const t of home.templates ?? []) {
			add({ group: SEARCH_GROUPS.home, tab: "home", key: "t:" + t.source, label: t.name, sub: t.applied ? "Template · In use" : "Template", terms: ["template", t.author],
				nav: { tab: "home", part: "templates" }, ui: "template", boost: 1 });
		}
		if (multi) for (const ar of home.areas) add({ group: SEARCH_GROUPS.home, tab: "home", key: "a:" + ar.cell, label: ar.name, sub: "Area", terms: ["area"], nav: { tab: "home", part: "areas" }, ui: "home", boost: 1 });
		for (const d of home.doors ?? []) {
			add({ group: SEARCH_GROUPS.home, tab: "home", key: "door:" + d.ref, label: d.name, sub: d.mark === "never" ? "Door · Never restocks" : "Door · Restocks when used",
				terms: ["door", "restock"], nav: { tab: "home", part: "keep" }, ui: "restock", boost: 1 });
		}
		keepEntries(home.keep, "This home", { tab: "home", part: "keep" }, SEARCH_GROUPS.home, add);
	}
	// Settings: every home's, so they are found outside a home too.
	for (const name of SECTIONS) add({ group: SEARCH_GROUPS.settings, tab: "settings", key: "sec:" + name, label: sectionLabel(name), sub: "Section", nav: { tab: "settings", section: name }, ui: "settings", boost: 2 });
	for (const [section, label, tip, heading, shown] of SETTING_ROWS) {
		add({ group: SEARCH_GROUPS.settings, tab: "settings", key: `s:${section}:${label}`.toLowerCase(), label: shown ?? label, sub: [sectionLabel(section), heading].filter(Boolean).join(" · "), tip,
			terms: section === "Displays" ? [heading, "Auto-fill displays", ...FILL_TIMING.map((t) => t.label)] : [heading],
			nav: { tab: "settings", section, row: label }, ui: "settings", boost: 3 });
	}
	keepEntries(g?.globalKeep, "Every home", { tab: "settings", section: "Keep rules" }, SEARCH_GROUPS.settings, add);
	// Settings › Custom filters: each saved filter, found by its name; picking it opens its row there.
	for (const f of store.home?.filters ?? []) {
		const n = f.uses?.length ?? 0;
		add({ group: SEARCH_GROUPS.settings, tab: "settings", key: "cf:" + f.id, label: f.name, sub: `Custom filters · ${n ? `Used in ${placesText(n)}` : "Unused"}`,
			terms: ["filter", "custom filter"], nav: { tab: "settings", section: "Custom filters", row: f.name, filter: f.id }, p: f.id, boost: 2 });
	}
	for (const t of g?.templates ?? []) {
		add({ group: SEARCH_GROUPS.settings, tab: "settings", key: "cat:" + t.source, label: t.name, sub: t.installed ? "Templates · Catalogue" : "Templates · Not installed",
			terms: ["template", t.cell, t.author], nav: { tab: "settings", section: "Templates", catalogue: true }, ui: "template", boost: 0 });
	}
	c.index = out;
	return out;
}

// A home's or every home's keep rules: each Keep and Never rule and each restock target.
function keepEntries(keep, scope, nav, group, add) {
	if (!keep) return;
	const at = scope === "This home" ? "h" : "g";
	for (const [list, word, ui] of [[keep.always, "Keep", "remember"], [keep.never, "Never keep", "remember"], [keep.restock, "Restock", "restock"]]) {
		for (const e of list ?? []) {
			const sel = entryThing(e);
			const n = entryCount(e);
			add({ group, tab: nav.tab, key: `keep:${at}:${word}:${sel ?? entryName(e)}`, label: entryName(e), sub: `${word}${n == null ? "" : ` ${grouped(n)}`} · ${scope}`, terms: ["keep", word],
				nav, ui, img: sel ? keepItemIcon(sel) : null, p: !sel ? null : sel.includes("|") ? keepCategoryOf(sel) : TOKENS.some((t) => t.id === sel.toLowerCase()) ? null : sel, boost: 1 });
		}
	}
}

// `q` at a word's start in `text` (the start, or after a space or a mark).
function atWordStart(text, q) {
	for (let i = text.indexOf(q); i >= 0; i = text.indexOf(q, i + 1)) if (i === 0 || !/[\p{L}\p{N}]/u.test(text[i - 1])) return true;
	return false;
}

// How a word typed meets an entry: 2 at a word's start in its name or what else it is found by, or (four letters or more:
// a tip is prose) in its tip; 1 inside a word of its name or terms ("res" in Ores); 0 not at all.
function wordHit(e, w) {
	if (atWordStart(e.lower, w) || e.termsLower.some((t) => atWordStart(t, w)) || (w.length >= 4 && atWordStart(e.tipLower, w))) return 2;
	return e.hay.includes(w) ? 1 : 0;
}

// How well an entry answers the query, as Google completes a name: its name first (whole, its start, a word's start), then
// what else it is found by, then its tip. 0: not a match (every word typed must be in it). Under 10: found only inside a
// word, which searchResults keeps only when nothing better matches.
function searchScore(e, q, words) {
	let weak = false;
	for (const w of words) {
		const h = wordHit(e, w);
		if (!h) return 0;
		if (h === 1) weak = true;
	}
	if (weak) return 1 + Math.min(e.boost ?? 0, 8);
	const s = e.lower === q ? 120 : e.lower.startsWith(q) ? 100 : atWordStart(e.lower, q) ? 85 : words.every((w) => atWordStart(e.lower, w)) ? 70
		: e.termsLower.some((t) => atWordStart(t, q)) ? 50 : words.every((w) => atWordStart(e.lower, w) || e.termsLower.some((t) => atWordStart(t, w))) ? 40 : 20;
	return s + (e.boost ?? 0);
}

// What matches `query`: the entries best first, and what the panes need (the keys that light, counts per tab, the Settings
// sections and Home parts that hold a match). Kept for the last query, so every pane drawing it reads one result.
function searchResults(query) {
	const q = String(query ?? "").trim().toLowerCase();
	if (!q) return null;
	const index = searchIndex();
	const c = searchCache;
	if (c.q === q && c.of === index) return c.result;
	const words = q.split(/\s+/);
	const scored = [];
	for (const e of index) { const s = searchScore(e, q, words); if (s > 0) scored.push({ e, s }); }
	// What is found only inside a word ("res" in Ores) shows only when nothing is found at a word's start.
	if (scored.some((x) => x.s >= 10)) for (let i = scored.length - 1; i >= 0; i--) if (scored[i].s < 10) scored.splice(i, 1);
	// A display or a container found by an item it holds or is for, not by its own name, reads as that item (the user,
	// 2026-12-11: "it should show the full item name & corresponding rack display"): the best of its items found, "+N" for
	// the others, then where it is. An item's whole name ranks over names a word of it found.
	for (const x of scored) {
		const e = x.e;
		if (!e.items?.length) continue;
		const byName = words.every((w) => e.lower.includes(w));
		if (byName && e.tab !== "displays") continue;
		const hit = itemsHit(e.items, q, words);
		if (!hit) continue;
		const lower = hit.best.name.toLowerCase();
		// A plaque named for the item (Shellbug Helmet) is already labelled. Give it the
		// item's mark without repeating the name or listing what's on it beside the match.
		if (byName && !e.lower.includes(lower) && lower !== q) continue;
		const ring = e.tab === "displays" ? pieceRing(hit.best) : e.ring;
		x.e = { ...e, ring, sub: e.kindSub ?? e.sub, p: hit.best.p ?? e.p, img: itemIconUrl(hit.best.icon) ?? e.img };
		if (!byName) Object.assign(x.e, { label: hit.best.name, lower, via: e.label, more: hit.count - 1 });
		if (e.tab === "displays") x.e.pieces = hit.pieces;
		if (x.e.lower === q) x.s = Math.max(x.s, 110 + (e.boost ?? 0));
	}
	scored.sort((a, b) => b.s - a.s || a.e.label.length - b.e.label.length || a.e.label.localeCompare(b.e.label));
	const list = scored.map((x) => x.e);
	const keys = new Set(), tabs = {}, sections = new Set(), parts = new Set();
	for (const e of list) {
		keys.add(e.key);
		tabs[e.tab] = (tabs[e.tab] ?? 0) + 1;
		if (e.nav.section) sections.add(e.nav.section);
		if (e.nav.part) parts.add(e.nav.part);
	}
	const displayHits = new Map();
	for (const e of list) if (e.pieces) {
		displayHits.set(e.nav.sel, e.pieces.map((p) => ({ ...p, ring: pieceRing(p) })));
	}
	const result = { q, displayHits, words: [...new Set(words)].sort((a, b) => b.length - a.length), list, keys, tabs, sections, parts };
	Object.assign(c, { q, of: index, result });
	return result;
}

// The items the query finds among `items` (a word typed at a word's start, else inside one when none is so found; with
// several words, those holding the most of them: "ebony dagger" is the dagger, not the axe), and the best: its whole name, more of the words, its start, else the first held (a mannequin's cuirass before its boots).
function itemsHit(items, q, words) {
	const seen = new Set();
	const all = [];
	for (const it of items) {
		const l = (it?.name ?? "").toLowerCase();
		const key = it?.slot ? `${it.slot}:${l}` : l;
		if (!l || seen.has(key)) continue;
		seen.add(key);
		all.push({ it, l, starts: words.filter((w) => atWordStart(l, w)).length, inside: words.filter((w) => l.includes(w)).length });
	}
	const most = (f) => Math.max(0, ...all.map((x) => x[f]));
	const by = most("starts") ? "starts" : "inside";
	const top = most(by);
	if (!top) return null;
	const found = all.filter((x) => x[by] === top);
	found.sort((a, b) => (b.l === q) - (a.l === q) || b.starts - a.starts || b.inside - a.inside || b.l.startsWith(q) - a.l.startsWith(q));
	return { best: found[0].it, count: found.length, pieces: found.map((x) => x.it) };
}

// Complete the best prefix until the player picks a row. Never suggest another item behind that selection.
function searchCompletion(typed, r, selected) {
	if (!r || !typed || /\s$/.test(typed)) return "";
	const t = typed.toLowerCase();
	const extendsQuery = (e) => e?.lower?.startsWith(t) && e.label.length > typed.length;
	if (selected !== undefined) return extendsQuery(selected) ? selected.label : "";
	for (const e of r.list) if (extendsQuery(e)) return e.label;
	for (const e of r.list) for (const term of e.terms) if (term.toLowerCase().startsWith(t) && term.length > typed.length) return term;
	return "";
}

// Keep the preview in the player's case. Tab or Right accepts the item's actual spelling.
function completionTail(typed, match) {
	const tail = match.slice(typed.length);
	return typed === typed.toLowerCase() ? tail.toLowerCase() : tail;
}

// Keep one count per display, but never hide a missing or available piece behind another state's +N.
function itemResults(list, separate = false) {
	return list.flatMap((e) => {
		if (!e.pieces?.some((p) => p.slot || (e.via && (separate || p.state !== e.pieces[0].state)))) return [e];
		return e.pieces.map((p, i) => ({ ...e, key: e.key + ":" + i, label: p.name, lower: p.name.toLowerCase(),
			piece: p, via: p.slot ? `${e.via ?? e.label} · slot ${p.slot}` : e.via,
			img: itemIconUrl(p.icon), p: p.p, ring: pieceRing(p), more: 0 }));
	});
}

// Unlike Spotlight's compact preview, every matching piece can be selected here.
const SUGGESTION_PAGE = 6;
function searchSuggestions(r) {
	const out = [];
	const seen = new Set();
	for (const e of itemResults(r?.list ?? [], true)) {
		const name = e.via ? `${e.lower} · ${e.via}` : e.lower;  // an item on two racks: both
		if (seen.has(name)) continue;
		seen.add(name);
		out.push(e);
	}
	return out;
}

// Filters a search result by learned / not-learned choices (used by Everywhere search and Spotlight).
function filterSearchByLearned(r, learnedSet) {
	if (!r || !learnedSet?.length) return r;
	const keep = (e) => (!!e.learned && learnedSet.includes("learned")) || (!e.learned && learnedSet.includes("not-learned"));
	const list = r.list.filter(keep);
	const keys = new Set(), tabs = {}, sections = new Set(), parts = new Set();
	const displayHits = new Map();
	for (const e of list) {
		keys.add(e.key);
		tabs[e.tab] = (tabs[e.tab] ?? 0) + 1;
		if (e.nav.section) sections.add(e.nav.section);
		if (e.nav.part) parts.add(e.nav.part);
		if (e.pieces) displayHits.set(e.nav.sel, e.pieces.map((p) => ({ ...p, ring: pieceRing(p) })));
	}
	return { ...r, list, keys, tabs, sections, parts, displayHits };
}

function learnedFilterOptions(entries, tipLearned = "Learned placements and items", tipNotLearned = "Not learned") {
	const learnedCount = entries.filter((e) => !!e.learned).length;
	const notLearnedCount = entries.length - learnedCount;
	const counts = { all: entries.length, learned: learnedCount, "not-learned": notLearnedCount };
	return [
		{ value: "all", label: "All", uiIcon: "learned", count: counts.all },
		{ value: "learned", label: "Learned", uiIcon: "learned", tip: tipLearned, count: counts.learned, disabled: !counts.learned },
		{ value: "not-learned", label: "Not learned", uiIcon: "unused", tip: tipNotLearned, count: counts["not-learned"], disabled: !counts["not-learned"] },
	];
}

// The manager's search while it has a query (the panes dim what doesn't match and mark the hits), else null.
function searchNow() {
	if (store.view !== "manager" || !store.gs?.q?.trim()) return null;
	const r = searchResults(store.gs.q);
	const learnedSet = store.gs.wide ? choiceSet(store.gs.learned).filter((v) => v === "learned" || v === "not-learned") : NO_CHOICE;
	return learnedSet.length ? filterSearchByLearned(r, learnedSet) : r;
}

// `text` with what the query matched marked (`r`: a result, else the manager's open search): each word typed where it
// starts a word, else its first place, so "e" marks End Table's E, not every e in the name.
function hi(text, r = searchNow(), typed = false) {
	if (!r || typeof text !== "string" || !text) return text;
	const lower = text.toLowerCase();
	const spans = [];
	for (const w of r.words) {
		let at = -1;
		for (let i = lower.indexOf(w); i >= 0; i = lower.indexOf(w, i + 1)) if (i === 0 || !/[\p{L}\p{N}]/u.test(lower[i - 1])) { at = i; break; }
		if (at < 0) at = lower.indexOf(w);
		if (at >= 0 && !spans.some(([a, b]) => at < b && at + w.length > a)) spans.push([at, at + w.length]);
	}
	if (!spans.length) return text;
	spans.sort((a, b) => a[0] - b[0]);
	const out = [];
	let from = 0;
	for (const [a, b] of spans) { out.push(text.slice(from, a), typed ? html`<span class="typed">${text.slice(a, b)}</span>` : html`<mark class="hit">${text.slice(a, b)}</mark>`); from = b; }
	out.push(text.slice(from));
	return out;
}

// " gs-dim" when the manager's search is on and `key` is not among its matches (a pane's row greyed out, still usable).
function dimUnless(key, r = searchNow()) {
	return r && !r.keys.has(key) ? " gs-dim" : "";
}

// A completion as Google shows one: what was typed plain and muted, the rest of the name in the text's colour.
function completion(label, r) {
	return hi(label, r, true);
}

// A result's name, its query marked by `mark`: its own, or for one found by an item it holds or is for, that item, how
// many more it found there ("2 more"), and the display or container.
function resultName(e, mark) {
	if (!e.via) return mark(e.label);
	return html`<span class="via-item">${mark(e.label)}</span>${e.more > 0 ? html`<span class="via-more num">· ${grouped(e.more)} more</span>` : null}<span class="via-at">· ${e.via}</span>`;
}

// Where a result lives in the manager: its tab ("Containers"), or for one of Settings' the line the spotlight shows under
// its Settings heading ("Hotkey · Quick keys"), so both read the same; the gear says it is a setting.
function whereOf(e) {
	return e.tab === "settings" ? e.sub : TABS.find((t) => t.id === e.tab)?.label ?? "";
}

// A result's mark: the master's logo, a category's icon (or dot), a display kind's icon, else one of ours.
function ResultIcon({ e }) {
	if (e.logo) return html`<span class="icon-slot" aria-hidden="true"><img class="logo-mark" src="img/logo-small.png" alt="" /></span>`;
	if (e.img) return html`<span class="icon-slot" aria-hidden="true"><img src=${e.img} alt="" /></span>`;  // one item's own icon (a keep rule's)
	if (e.p) return html`<span class="icon-slot" aria-hidden="true"><${Mark} p=${e.p} /></span>`;
	if (e.kind && KIND_ICONS[e.kind]) return html`<span class="icon-slot" aria-hidden="true"><svg class="kind-icon" viewBox="0 0 32 32">${KIND_ICONS[e.kind]}</svg></span>`;
	// A container with no mark (not set up, off, everything) keeps its row's room empty, as the rail does.
	return html`<span class="icon-slot" aria-hidden="true">${e.ui === "" ? null : html`<${UiIcon} name=${e.ui ?? "search"} />`}</span>`;
}

// The manager's context, for a search that leaves the spotlight (outside a home you set up: Settings alone).
function managerCtx() {
	const home = store.home;
	return home?.inHome && home.enabled ? { kind: "manager", cell: home.cell } : { kind: "settings", cell: 0 };
}

// Goes to a result in the manager: its tab, its row selected (the tab's own search and filters give way so it is listed),
// a Home part or a Settings section open, and the focus on it. The tab's pane is drawn anew (store.nav).
let revealPiece = null;  // only while mounting the destination of an item search
function searchGo(e) {
	revealPiece = e.piece ?? e.pieces?.[0] ?? null;
	const n = e.nav;
	const patch = { view: "manager", tab: n.tab, nav: (store.nav ?? 0) + 1, detailSolo: false };
	if (store.view !== "manager" || store.ctx?.kind === "spotlight") patch.ctx = store.ctx?.kind === "spotlight" ? managerCtx() : store.ctx;
	if (n.sel) patch.sel = n.sel;
	// A category lists the containers that take it. A scoped piece already passed the current filters,
	// so keep the comparison intact. Other destinations drop the filters so the chosen row is visible.
	if (n.rail) patch.gs = { q: n.rail, wide: false };
	else if (store.gs && store.view === "manager" && !(e.pieces && scopedTo("displays"))) patch.gs = { ...store.gs, kind: [], show: [], learned: [] };
	if (n.learned) savePref(`card.learned.${n.learned}`, true, false);
	if (n.section) savePref("settings.section", n.section, SECTIONS[0]);
	if (n.catalogue) savePref("settings.catalogue", true, false);  // a template found in it: the catalogue opens
	if (n.filter) savePref("settings.filter", n.filter, "");  // a custom filter found: its row opens
	if (n.part) patch.openPart = n.part;  // HomeTab opens it as it mounts (as the home card's Restock does)
	set(patch);
	requestAnimationFrame(() => requestAnimationFrame(() => {
		revealPiece = null;
		if (store.view === "manager" && store.nav === patch.nav && store.tab === n.tab) searchFocus(e);
	}));
}

function searchFocus(e) {
	const n = e.nav;
	let el = null;
	// A landing (the spotlight's Enter): the row where the result is kept, scrolled to and marked.
	if (e.pieces) {
		const hit = e.piece ?? e.pieces[0];
		const piece = [...document.querySelectorAll("#root .manager .detail .held > .grow")]
			.find((el) => el.textContent === hit.name && el.closest(".held-list")?.dataset.display === hit.ref);
		if (piece) { landAt(piece.parentElement, document.querySelector(".manager .rail-list .item.on")); return; }
	}
	const landing = n.land?.();
	if (landing) { landAt(landing.el, landing.focus); return; }
	if (n.row) {
		const want = n.row.toLowerCase();
		const pane = document.querySelector(".detail.settings");
		const row = [...(pane?.querySelectorAll(".setting") ?? [])].find((x) => (x.querySelector(":scope > .grow")?.textContent ?? "").trim().toLowerCase() === want) ?? null;
		el = row && !row.matches("button") ? row.querySelector("button:not([disabled])") : row;
		if (row && n.mark) { landAt(row, el); return; }
		el ??= focusables(pane)[0] ?? null;
	} else if (n.part) el = document.querySelector(`.fold > [data-fold="${n.part}"]`);
	else if (n.item) el = document.querySelector(`.learned-items [data-item="${CSS.escape(n.item)}"] button`);
	else if (n.section) el = document.querySelector(".sections .item.on");
	else el = document.querySelector(".manager .rail-list .item.on");
	if (el) { el.focus(); el.scrollIntoView?.({ block: "nearest" }); } else focusFirst();
}

// The manager's one search bar (§4.5; the user, 2026-12-10: "This is the search bar going forward"): no tab has a search
// of its own. It searches the tab it is on: that tab's list narrows to the query and the tab's filters (Displays' Kind
// and Status) sit in the bar; one press widens it to every tab (`wide`: the matches of each, the rest dimmed, a count on
// each tab), and a tab switched to while searching takes the query, scoped to it again. `store.gs = { q, wide, kind,
// show }`, null while closed; nothing of it is kept for the next open. The spotlight over the game is always everywhere.
const scopedTo = (tab) => store.view === "manager" && !!store.gs && !store.gs.wide && store.tab === tab;
const scopedQuery = (tab) => (scopedTo(tab) ? store.gs.q : "");
const setSearch = (patch) => set({ gs: { q: "", wide: false, ...store.gs, ...patch } });
// Rows a tab narrowed to: what its own matching finds (a name, a category, a held item), and what the bar finds there.
const barFinds = (key) => !!searchNow()?.keys.has(key);

// Opens the manager's search (the icon, or the chord in any menu), keeping a query already typed; focus in its field.
function openManagerSearch() {
	const patch = { gs: store.gs ?? { q: "", wide: false }, focusSearch: "select" };
	if (store.view !== "manager") patch.view = "manager";
	set(patch);
}

function closeManagerSearch() {
	set({ gs: null });  // its query and filters with it: no tab is left narrowed
	requestAnimationFrame(() => (document.querySelector(".tab-search") ?? document.querySelector(".tabs .tab.on"))?.focus());
}

// The search field in place of the tab bar's search icon: Google's autocomplete (the best completion after the caret, Tab
// or Right takes it; a few completions under it, arrows move, Enter goes). Esc clears it, then closes it.
function ManagerSearch({ df, cf }) {
	const gs = store.gs;
	const field = useRef(null);
	const [active, setActive] = useState(-1);
	const [focused, setFocused] = useState(false);
	const [picked, setPicked] = useState(false);
	const suggestions = useRef(null);
	const [limit, setLimit] = useState(SUGGESTION_PAGE);
	// Claim the first keystroke on mount. Waiting a frame lets H, D, etc. switch tabs instead of typing.
	useLayoutEffect(() => {
		if (!store.focusSearch || !field.current) return;
		const select = store.focusSearch === "select";
		store.focusSearch = null;
		field.current.focus();
		if (select) field.current.select();
	});
	// Use the detail's width below its heading. Never cover the display name or move the field or rail.
	useLayoutEffect(() => {
		const list = suggestions.current;
		if (!list) return;
		const pane = list.closest(".manager").querySelector(".manager-main .detail");
		const rect = pane?.getBoundingClientRect();
		const card = pane && [...pane.querySelectorAll(".card")].find((el) => el.getBoundingClientRect().bottom > rect.top);
		const head = card?.querySelector(".card-head");
		// Removing max-height even briefly resets the scroll position of an expanded list.
		const reset = () => Object.assign(list.style, { left: "", right: "", top: "", maxHeight: "", minWidth: "" });
		if (!head) { reset(); return; }
		card.classList.add("suggesting");
		const anchor = list.parentElement.getBoundingClientRect();
		const y = Math.max(anchor.bottom + 2, head.getBoundingClientRect().bottom);
		if (rect.bottom - y >= 2 * rootRem()) Object.assign(list.style, {
			left: rect.left - anchor.left + "px", right: anchor.right - rect.right + "px",
			top: y - anchor.top + "px", maxHeight: rect.bottom - y - 1 + "px", minWidth: "0"
		});
		else reset();
		return () => card.classList.remove("suggesting");
	});
	useLayoutEffect(() => {
		const list = suggestions.current;
		if (!list) return;
		if (active < 0) list.scrollTop = 0;
		else list.querySelector(".on")?.scrollIntoView?.({ block: active && active % SUGGESTION_PAGE === 0 ? "center" : "nearest" });
	}, [active, gs?.q, focused, limit]);
	// Esc: the query, then the tab's filters, then the bar (focus back on its icon).
	useLayer(!!gs, () => {
		const now = store.gs;
		if (now?.q || now?.kind?.length || now?.show?.length || now?.learned?.length) {
			setSearch(now.q ? { q: "" } : { kind: [], show: [], learned: [] });
			setPicked(false);
			requestAnimationFrame(() => field.current?.focus());
		} else closeManagerSearch();
	});
	// A tab switched to while searching: the query stays, scoped to that tab (a result gone to from everywhere too); the
	// tab left takes its filters with it.
	const tabWas = useRef(store.tab);
	useEffect(() => {
		if (tabWas.current === store.tab) return;
		tabWas.current = store.tab;
		if (store.gs && (store.gs.wide || store.gs.kind?.length || store.gs.show?.length || store.gs.learned?.length)) setSearch({ wide: false, kind: [], show: [], learned: [] });
	});
	const tabs = tabsNow();
	const here = tabs.find((t) => t.id === store.tab) ?? tabs[0];
	const several = tabs.length > 1;
	// The same space before the first click and after it, including the widest tab's filters.
	const slots = several ? 4 : 1;
	if (!gs) return html`<div class="gs-field" style=${`--slots: ${slots}`}><${IconBtn} icon="search" label=${several ? `Search ${here.label}` : "Search"} cls="tab-search" onClick=${openManagerSearch} /></div>`;
	const wide = !!gs.wide || !several;
	const label = wide ? (several ? "Search everywhere" : `Search ${here.label}`) : `Search ${here.label}`;
	const rawR = gs.q.trim() ? searchResults(gs.q) : null;
	const wideLearnedNow = wide && several ? choiceSet(gs.learned).filter((v) => v === "learned" || v === "not-learned") : NO_CHOICE;
	const r = wide && wideLearnedNow.length ? filterSearchByLearned(rawR, wideLearnedNow) : rawR;
	// Scoped: this tab's matches, then one row that widens it when other tabs have some.
	const elsewhere = !wide && r ? r.list.filter((e) => e.tab !== here.id).length : 0;
	// The same set drives the rail, count, suggestions and inline completion.
	const scoped = wide || !r ? r : { ...r, list: r.list.filter((e) => e.tab === here.id && (!df || df.visible.has(e.nav.sel)) && (!cf || cf.visible.has(e.nav.sel))).map((e) => {
		const pieces = df?.itemHits.get(e.nav.sel);
		if (!pieces || pieces.length === e.pieces.length) return e;
		const first = pieces[0];
		return { ...e, pieces, label: first.name, lower: first.name.toLowerCase(), terms: pieces.map((p) => p.name),
			ring: first.ring, img: itemIconUrl(first.icon), p: first.p, more: pieces.length - 1 };
	}) };
	const options = searchSuggestions(scoped);
	const sugs = [...options.slice(0, limit),
		...(options.length > limit ? [{ key: "@more", expand: true, label: "Show more", value: `${grouped(options.length - limit)} remaining` }] : []),
		...(elsewhere ? [{ key: "@wide", wide: true, label: "Search everywhere", value: plural(elsewhere, "more match", "more matches") }] : [])];
	const at = Math.min(active, sugs.length - 1);
	const match = focused ? searchCompletion(gs.q, scoped, sugs[at]) : "";
	const ghost = completionTail(gs.q, match);
	const listOpen = focused && !picked && sugs.length > 0;
	// Containers and Displays already show their own empty state when scoped.
	const noHits = focused && !picked && r && !sugs.length && (wide || here.id === "home" || here.id === "settings");
	const setQ = (q) => { setSearch({ q }); setActive(-1); setLimit(SUGGESTION_PAGE); setPicked(false); };
	const widen = (on) => { setSearch({ wide: on }); setActive(-1); setLimit(SUGGESTION_PAGE); requestAnimationFrame(() => field.current?.focus()); };
	const pick = (e) => {
		if (e.wide) { widen(true); return; }
		if (e.expand) { setActive(limit); setLimit(limit + SUGGESTION_PAGE); return; }
		setPicked(true); setActive(-1);
		// Picking one piece should leave its neighbours available for comparison.
		if (!e.pieces) setSearch({ q: e.label });
		searchGo(e);
	};
	// The tab's own filters, in the bar while it is scoped to that tab (and Learned / Not learned in Everywhere mode).
	const wideLearnedOpts = wide && several ? learnedFilterOptions(rawR ? rawR.list : searchIndex()) : null;
	const filters = df ? [df.kindOptions.length ? { label: "Kind", tip: "Filter by display type or show only uniques", icon: "kind", value: df.kindNow, options: df.kindOptions, onChange: (v) => setSearch({ kind: v }) } : null,
		{ label: "Status", tip: df.pieces ? "Filter matching pieces by availability" : "Filter by how full a display is, learned state, or whether it’s in use", icon: "status", value: df.showNow, options: df.statusOptions, onChange: (v) => setSearch({ show: v }) }].filter(Boolean)
		: cf ? [{ label: "Learned", tip: "Filter containers by whether they have learned items", icon: "learned", value: cf.learnedNow, options: cf.learnedOptions, onChange: (v) => setSearch({ learned: v }) }]
		: wideLearnedOpts ? [{ label: "Learned", tip: "Filter results by learned or not learned", icon: "learned", value: wideLearnedNow, options: wideLearnedOpts, onChange: (v) => setSearch({ learned: v }) }]
		: [];
	const onKey = (ev) => {
		const end = ev.target.selectionStart === ev.target.value.length && ev.target.selectionEnd === ev.target.value.length;
		if (ev.key === "ArrowDown" || ev.key === "ArrowUp") {
			ev.preventDefault(); ev.stopPropagation();
			if (!sugs.length) return;
			setPicked(false);
			setActive(ev.key === "ArrowDown" ? (at + 1) % sugs.length : at <= 0 ? sugs.length - 1 : at - 1);
		} else if (((ev.key === "Tab" && !ev.shiftKey) || (ev.key === "ArrowRight" && end)) && ghost) {
			ev.preventDefault(); ev.stopPropagation();
			setQ(match);
		} else if (ev.key === "Enter" && !ev.repeat) {
			ev.preventDefault(); ev.stopPropagation();
			const e = sugs[at] ?? sugs[0];
			if (e) pick(e);
		}
	};
	// The scope in the bar, one press: this tab, or everywhere (lit). Outside a home there is one tab, so none.
	const scope = several ? html`<button key="scope" class=${"search-filter scope" + (wide ? " on" : "")} aria-pressed=${wide} aria-label="Everywhere"
		data-tip=${wide ? `Searching every tab · press for ${here.label} only` : "Search every tab"} onMouseDown=${(ev) => ev.preventDefault()} onClick=${() => widen(!wide)}><${UiIcon} name="everywhere" /></button>` : null;
	const close = html`<button key="close" class="search-filter" aria-label="Close search" data-tip="Close search · Esc" onClick=${closeManagerSearch}><${UiIcon} name="close" /></button>`;
	// --filters: the icons it holds now (the text stops short of them); --slots: the most it holds on any tab (Displays'
	// Kind and Status, the globe, ×), which sizes the bar, so it keeps one size on every tab and either scope.
	const icons = `--filters: ${filters.length + (scope ? 2 : 1)}; --slots: ${slots}`;
	return html`<div class=${"gs-field" + (wide ? " wide" : "")} style=${icons}>
		<div class="search-box" style=${icons}><label data-tip=${label}><${UiIcon} name="search" />
			<span class="gs-ghost" aria-hidden="true"><span class="gs-typed">${gs.q}</span>${ghost}</span>
			<input ref=${field} class="search" value=${gs.q} aria-label=${label} placeholder=${label} role="combobox" aria-autocomplete="both" aria-expanded=${listOpen}
				aria-controls=${listOpen ? "gs-options" : undefined} aria-activedescendant=${listOpen && at >= 0 ? "gs-option-" + at : undefined}
				onInput=${(ev) => setQ(ev.target.value)} onKeyDown=${onKey} onFocus=${() => { setPicked(false); setActive(-1); setLimit(SUGGESTION_PAGE); setFocused(true); }} onBlur=${() => setFocused(false)} /></label>
			<div class="search-filters">${filters.map((x) => html`<${FilterMenu} key=${x.label} section=${x} />`)}${scope}${close}</div></div>
		${noHits ? html`<div ref=${suggestions} class="dropdown-list gs-list" role="status"><div class="spot-empty">No matches</div></div>` : null}
		${listOpen ? html`<div ref=${suggestions} id="gs-options" class="dropdown-list gs-list" role="listbox" aria-label="Suggestions">${sugs.map((e, i) => html`<button key=${e.key} id=${"gs-option-" + i} role="option" tabIndex="-1"
			aria-selected=${i === at} class=${(i === at ? "on" : "") + (e.wide ? " gs-wide" : e.expand ? " gs-more" : "")} onMouseDown=${(ev) => ev.preventDefault()} onClick=${() => pick(e)}>
			${e.wide || e.expand ? html`<span class="icon-slot" aria-hidden="true"><${UiIcon} name=${e.wide ? "everywhere" : "more"} /></span><span class="grow">${e.label}</span><span class="muted where">${e.value}</span>`
				: html`<${ResultIcon} e=${e} /><span class=${"grow" + (e.via ? " via" : "")}>${resultName(e, (s) => completion(s, r))}</span><span class="muted where">${e.ring?.label ?? (wide ? whereOf(e) : e.tab === "settings" ? e.sub : "")}</span>${e.ring ? html`<${StateMark} ring=${e.ring} named=${!!e.ring.label} />` : null}`}</button>`)}</div>` : null}</div>`;
}

// ---- Key art: the player's own button art -----------------------------------------------------------------------------
// SkyUI's ButtonArt as the player's UI skin draws it, sent by the plugin (global.keyArt: SKSE code -> SVG); without it the
// key's name in plain text, as the game names keys without SkyUI (docs/PRISMA-UI.md §4.5).
const keyArtUrls = new Map();  // svg -> its data URI
function KeyArt({ code }) {
	const svg = store.global?.keyArt?.[code];
	if (!svg) return html`<span class="key-name">${keyName(code)}</span>`;
	let url = keyArtUrls.get(svg);
	if (!url) {
		if (keyArtUrls.size > 32) keyArtUrls.clear();
		url = "data:image/svg+xml," + encodeURIComponent(svg);
		keyArtUrls.set(svg, url);
	}
	return html`<img class="key-art" src=${url} alt=${keyName(code)} />`;
}

// ---- Landing: where Dova Stash keeps a result ---------------------------------------------------------------------
// The spotlight's Enter (A, a click; §4.5) goes to the thing itself in the manager, not to a search there: a container's or
// a display's detail; a learned item's row in its container's Learned list (opened); a category's chip on the container
// Sort all sends it to (the master when none takes it); a setting's row; a Home part's or a Settings section's entry.
function landingOf(e) {
	const n = { ...e.nav, mark: true };
	const home = store.home;
	const cut = e.key.indexOf(":");
	const kind = e.key.slice(0, cut), id = e.key.slice(cut + 1);
	const inDetail = (sel, test) => [...document.querySelectorAll(`.manager .detail ${sel}`)].find(test) ?? null;
	if (kind === "l") {
		const l = home?.learned?.find((x) => x.item === id);
		const row = l && home.containers.find((c) => c.ref === l.container);
		if (!row) return { tab: "containers", rail: "", mark: true,
			land: () => { const el = document.querySelector(".manager .orphan-learned"); return el && { el, focus: el.querySelector("button") }; } };
		return { tab: "containers", sel: row.ref, rail: "", learned: row.ref, mark: true,
			land: () => { const el = inDetail(".learned-items [data-item]", (x) => x.dataset.item === id); return el && { el, focus: document.querySelector(".manager .detail [data-learned]") }; } };
	}
	if (kind === "k" && home?.containers) {
		const best = takerOf(home, id);
		const row = best?.row ?? home.containers[home.masterRow];
		if (!row) return n;
		return { tab: "containers", sel: row.ref, rail: "", mark: true,
			land: () => {
				const remove = best && `Remove ${patternName(best.chip)} category`;
				const el = best && inDetail(".chip", (x) => x.dataset.pattern === best.chip || x.querySelector(".x")?.getAttribute("aria-label") === remove);
				return el && { el, focus: el.querySelector(".chip-open") ?? el };
			} };
	}
	if (/^(t|a|door|keep|quota|cat)$/.test(kind)) {
		const want = e.label.toLowerCase();
		n.land = () => {
			const root = n.part ? document.querySelector(`.fold > [data-fold="${n.part}"]`)?.closest(".fold") : document.querySelector(".detail.settings");
			const hits = [...(root?.querySelectorAll(".list-row, .line, .setting, .chip, .btn") ?? [])]
				.filter((x) => x.offsetParent !== null && !x.matches("[data-fold]") && x.textContent.trim().toLowerCase().startsWith(want));
			const el = hits.sort((a, b) => a.textContent.length - b.textContent.length)[0];
			// Focus never lands on a verb inside the row (its Remove is one Enter away): the row's fold, else its section.
			return el && { el, focus: el.matches("button:not(.x)") && !el.closest(".chip") ? el
				: n.part ? root.querySelector(":scope > [data-fold]") : document.querySelector(".sections .item.on") };
		};
	}
	return n;
}

// The container Sort all sends a category to, as the planner picks it (DESIGN §7.4): the one whose route names it most
// narrowly (Skill books over Books over Everything; Notes & recipes, bound alone, over Books for a journal), an exact id
// before a group of the same depth, the first of equals. A filter only by a route that names it, never by Everything.
// `chip` is the chip its card shows for that route (a wider one of its own covers it).
function takerOf(home, id) {
	let best = null;
	for (const row of home.containers) {
		if (row.ignored || row.master) continue;
		for (const p of row.patterns ?? []) {
			if (isFilterId(p) !== isFilterId(id) || !(patternMatches(p, id) || (!p.endsWith("*") && id.startsWith(p + ".")))) continue;
			const named = p === "*" ? "" : p.replace(/\.\*$/, "");
			const rank = (named ? named.split(".").length : 0) * 2 + (p.endsWith("*") ? 0 : 1);
			if (!best || rank > best.rank) best = { row, rank, pattern: p };
		}
	}
	if (best) best.chip = uncovered(best.row.patterns).find((q) => q === best.pattern || covers(q, best.pattern)) ?? best.pattern;
	return best;
}

// Goes to a landing's row: the panes' remembered scroll gives way, the row is scrolled to the middle and marked until the
// next key, click or button; `focus` (else the row) takes the focus.
let landedEl = null;
function landAt(el, focus) {
	for (const pane of document.querySelectorAll(SCROLL_PANES.join(","))) { const k = paneKey(pane); if (k) scrollRestored.set(pane, k); }
	document.querySelector(".manager .rail-list .item.on")?.scrollIntoView?.({ block: "nearest" });
	(focus ?? el).focus?.();
	// Keep the title in view when the piece fits without scrolling the rest of the card away.
	el.scrollIntoView?.({ block: el.matches(".held") ? "nearest" : "center" });
	unmarkLanded();
	landedEl = el;
	el.classList.add("landed");
	if (el.matches(".held")) pinPiece(el);
}
function pinPiece(el) {
	const card = el.closest(".card");
	const head = card?.querySelector(".card-head");
	const pane = card?.closest(".detail");
	if (head && pane && head.getBoundingClientRect().top < pane.getBoundingClientRect().top) {
		card.classList.add("piece-landing");
		// Align the next complete row below the pinned title instead of bisecting its text.
		const edge = head.getBoundingClientRect().bottom;
		const next = [...card.querySelectorAll(".held")].find((row) => row.getBoundingClientRect().top >= edge);
		if (next && next !== el) pane.scrollTop += next.getBoundingClientRect().top - edge;
	}
}
function unmarkLanded() {
	const el = landedEl;
	landedEl = null;
	if (!el) return;
	el.closest(".piece-landing")?.classList.remove("piece-landing");
	el.classList.replace("landed", "landed-out");
	setTimeout(() => el.classList.remove("landed-out"), 400);
}
for (const type of ["keydown", "mousedown", "wheel"]) window.addEventListener(type, (e) => {
	if (!landedEl || e.repeat) return;
	const win = type === "mousedown" && e.target.closest?.(".manager-win");
	if (win && (e.target.closest(".grip") || edgeAt(win, "manager", e.clientX, e.clientY, e.target))) return;
	unmarkLanded();
}, true);
window.prismaUi?.controls?.addEventListener("gamepadbuttondown", () => unmarkLanded());

function spotLand(e) {
	searchGo({ ...e, nav: landingOf(e) });
}

// ---- Spotlight: the search chord over the game ---------------------------------------------------------------------
// One field near the top third of the screen and, under it, the matches as they come, grouped by kind (the best group
// first), each with its mark and a count with its unit; the last row opens the manager with the same search. Arrows (the
// d-pad) move, Enter (A, a click) goes to where Dova Stash keeps the result in the manager (landingOf); Esc (B) closes.
// No chord: the hotkey + Enter that went there before never worked in game, and Shift + Enter would not either (the user,
// 2026-12-11), so the one key does it.
let spot = null;  // the open spotlight's moves, for the gamepad
const SPOT_PER_GROUP = 5;

function spotGroups(r) {
	if (!r) return [];
	const by = new Map();
	for (const e of itemResults(r.list)) { if (!by.has(e.group)) by.set(e.group, []); by.get(e.group).push(e); }
	return [...by].map(([name, all]) => ({ name, count: all.length, items: all.slice(0, SPOT_PER_GROUP) }));
}

// The manager with the spotlight's search applied, on the tab of its best match.
function spotOpenManager(q) {
	const r = q.trim() ? searchResults(q) : null;
	const ctx = managerCtx();
	const tab = ctx.kind === "settings" ? "settings" : r?.list[0]?.tab ?? (store.prefs.tab ?? "containers");
	set({ view: "manager", ctx, gs: { q, wide: true }, focusSearch: "focus", tab, nav: (store.nav ?? 0) + 1 });
}

// The hotkey and the quick-key modifier as the game reads them: `held`, from the plugin's input sink (Host::HeldKey). In
// game Ultralight's key events carry no code, so a key the page's own events cannot name (keyIs) is read from here (a
// key without a character, a mouse button past 5). A key they do name keeps to them: they come in order with the other
// keys, the game's in its own time. Cleared when the page opens (a key let go while it was closed sends nothing).
const gameDown = new Map();  // SKSE code -> when it went down
const domNames = new Set();  // DirectInput keys the page's own events have named
function gameKey(code, down) {
	if (!down) gameDown.delete(code);
	else if (!gameDown.has(code)) gameDown.set(code, performance.now());
	if (!down && pending?.gameMod === code && !domNames.has(code)) rollChord();
}
function typeInto(f, ch) {
	const from = f.selectionStart, to = f.selectionEnd;
	if (from == null) f.value += ch;  // a number field has no caret to read
	else { f.value = f.value.slice(0, from) + ch + f.value.slice(to); f.setSelectionRange(from + 1, from + 1); }
	f.dispatchEvent(new Event("input", { bubbles: true }));
}

// A chord typed into a text field fires only on purpose: its key goes down and up while the modifier is still held (the
// hotkey held, the search key tapped). Typing rolls over: the modifier let go first ("breakfast": k up before f up), the
// key down right after the modifier, or another key down before the key is let go. Then the key types (or does its own
// job), in order. Shift's job is capitals, so a Shift modifier needs a longer lead: a typed "F" brings Shift in just before.
// The keys are the player's (settings.input), read when pressed.
const ROLL_MS = 30, SHIFT_LEAD_MS = 200;
let pending = null;  // the chord's key, held back: { code, ch, el, isMod(e), gameMod, fire(), roll() }
const inField = (el) => !!el?.matches?.(TEXT_FIELD);
// Holds the key back as a chord, unless it came too soon after the modifier to be one (false: it types).
function holdChord(e, since, lead, chord) {
	if (performance.now() - since < lead) return false;
	e.preventDefault();
	e.stopPropagation();
	pending = { code: keyId(e), ch: e.key.length === 1 ? e.key : null, el: e.target, ...chord };
	return true;
}
function rollChord() {
	const p = pending;
	pending = null;
	if (p.ch && p.el.isConnected) typeInto(p.el, p.ch);
	p.roll?.();
}
window.addEventListener("keydown", (e) => {
	if (!pending) return;
	if (keyId(e) === pending.code) { if (e.repeat) { e.preventDefault(); e.stopPropagation(); } return; }
	if (!e.repeat && !pending.isMod(e)) rollChord();
}, true);
window.addEventListener("keyup", (e) => {
	if (!pending) return;
	if (keyId(e) === pending.code) { const p = pending; pending = null; p.fire(); } else if (pending.isMod(e)) rollChord();
}, true);
window.addEventListener("mouseup", (e) => { if (pending?.isMod(e)) rollChord(); }, true);
window.addEventListener("blur", () => { pending = null; });

// The chosen row's key, in the player's button art: Enter and what it does, Go to (with a gamepad: A). `e` null: the "Open
// in Dova Stash" row, whose label is its verb. A click on the key does it.
function SpotHint({ e, onRun }) {
	const verb = e ? "Go to" : "";
	const step = (cls, code) => html`<span class=${"hint-step " + cls} data-tip=${e ? TIPS.spotLand : undefined} onClick=${(ev) => { ev.stopPropagation(); onRun(); }}>
		<${KeyArt} code=${code} />${verb ? html`<span class="hint-verb">${verb}</span>` : null}</span>`;
	return html`<span class="spot-hint" onMouseDown=${(ev) => ev.preventDefault()}>${step("chord-kb", 28)}${step("chord-pad", 276)}</span>`;
}

function Spotlight() {
	const [q, setQ] = useState("");
	const [active, setActive] = useState(-1);
	const field = useRef(null);
	const list = useRef(null);
	useLayoutEffect(() => field.current?.focus(), []);
	useEffect(() => () => { spot = null; }, []);
	const home = store.home;
	const inHome = !!(home?.inHome && home.enabled);
	const r = q.trim() ? searchResults(q) : null;
	const groups = spotGroups(r);
	const rows = groups.flatMap((gr) => gr.items);
	const total = r ? rows.length + 1 : 0;  // the last row opens the manager
	const at = Math.max(0, Math.min(active, total - 1));
	const match = searchCompletion(q, r, active < 0 ? undefined : rows[at] ?? null);
	const ghost = completionTail(q, match);
	useLayoutEffect(() => { list.current?.querySelector(".spot-row.on")?.scrollIntoView?.({ block: "nearest" }); }, [at, q]);
	// Enter, A and a click go to the result's place (landingOf); the last row opens the manager.
	const run = (i) => (i >= rows.length ? spotOpenManager(q) : spotLand(rows[i]));
	const step = (d) => { if (total) setActive((at + d + total) % total); };
	spot = { move: step, act: () => { if (total) run(at); } };
	const onKey = (ev) => {
		const end = ev.target.selectionStart === ev.target.value.length && ev.target.selectionEnd === ev.target.value.length;
		if (ev.key === "ArrowDown" || ev.key === "ArrowUp") { ev.preventDefault(); ev.stopPropagation(); step(ev.key === "ArrowDown" ? 1 : -1); }
		else if (((ev.key === "Tab" && !ev.shiftKey) || (ev.key === "ArrowRight" && end)) && ghost) { ev.preventDefault(); ev.stopPropagation(); setQ(match); setActive(-1); }
		else if (ev.key === "Tab") { ev.preventDefault(); ev.stopPropagation(); }
		else if (ev.key === "Enter" && !ev.repeat) {
			ev.preventDefault(); ev.stopPropagation();
			if (total) run(at);
		}
	};
	const row = (e, i) => html`<button key=${e.key} role="option" tabIndex="-1" aria-selected=${i === at} class=${"spot-row" + (i === at ? " on" : "")}
		onMouseMove=${() => i !== at && setActive(i)} onMouseDown=${(ev) => ev.preventDefault()} onClick=${() => run(i)}>
		<${ResultIcon} e=${e} /><span class=${"spot-label" + (e.via ? " via" : "")}>${resultName(e, (s) => hi(s, r))}</span>${e.sub ? html`<span class="spot-sub">${e.sub}</span>` : null}
		${e.ring?.label ? html`<span class="spot-value">${e.ring.label}</span>` : e.value ? html`<span class="spot-value num">${e.value}</span>` : null}
		${i === at ? html`<${SpotHint} e=${e} onRun=${() => run(i)} />` : null}${e.ring ? html`<${StateMark} ring=${e.ring} named=${!!e.ring.label} />` : null}</button>`;
	return html`<div class="win spotlight-win"><div class="spotlight" role="dialog" aria-label="Search">
		<div class="spot-field"><${UiIcon} name="search" />
			<label class="spot-input"><span class="gs-ghost" aria-hidden="true"><span class="gs-typed">${q}</span>${ghost}</span>
				<input ref=${field} data-first="" value=${q} aria-label="Search" role="combobox" aria-autocomplete="both" aria-expanded=${!!r} aria-controls="spot-results"
					onInput=${(ev) => { setQ(ev.target.value); setActive(-1); }} onKeyDown=${onKey} /></label>
			${inHome ? null : html`<span class="spot-scope" data-tip="Not in a home you set up: only Settings are searched">Settings</span>`}</div>
		${r ? html`<div class="spot-list" id="spot-results" role="listbox" aria-label="Results">
			<div class="spot-results" ref=${list}>${groups.map((gr) => html`<div key=${gr.name} class="spot-group" role="group" aria-label=${gr.name}>
				<div class="spot-head"><span>${gr.name}</span><span class="num">${gr.count}</span></div>
				${gr.items.map((e) => row(e, rows.indexOf(e)))}</div>`)}
				${!rows.length ? html`<div class="spot-empty">No matches</div>` : null}</div>
			<button role="option" tabIndex="-1" aria-selected=${at === rows.length} class=${"spot-row spot-open" + (at === rows.length ? " on" : "")}
				onMouseMove=${() => at !== rows.length && setActive(rows.length)} onMouseDown=${(ev) => ev.preventDefault()} onClick=${() => spotOpenManager(q)}>
				<span class="icon-slot" aria-hidden="true"><${UiIcon} name="home" /></span><span class="spot-label">Open in Dova Stash</span>
				${at === rows.length ? html`<${SpotHint} e=${null} onRun=${() => spotOpenManager(q)} />` : null}</button></div>` : null}
	</div></div>`;
}

// The search chord inside the page: the quick-key modifier held, then the search key ([Input] iQuickSearch). Over the
// game the plugin reads it (the spotlight); while the page has the keys the page does, wherever it is.
let chordMod = false;  // the modifier's key down, as the page's events tell it
let chordAt = 0;  // when it went down
let chordUndo = null;  // the field and its text before the modifier's own key typed into it (the hotkey's letter)
function chordModifierHeld(e, mod) {
	const side = sideless(mod);
	if (side === 42 || side === 29 || side === 56) return side === 42 ? e.shiftKey : side === 29 ? e.ctrlKey : e.altKey;
	return domNames.has(mod) ? chordMod : gameDown.has(mod);
}
// When it went down: by the page's events, or by the game's (gameKey) for a key they cannot name.
function chordSince(mod) {
	const side = sideless(mod);
	return side === 42 || side === 29 || side === 56 || domNames.has(mod) ? chordAt : gameDown.get(mod) ?? chordAt;
}
// The modifier's own key (Shift, Ctrl and Alt on either side).
function isModifier(e, mod) {
	const side = sideless(mod);
	return side === 42 ? e.key === "Shift" : side === 29 ? e.key === "Control" : side === 56 ? e.key === "Alt" : keyIs(e, mod);
}
function searchChord() {
	const undo = chordUndo;
	chordUndo = null;
	if (undo?.el.isConnected && undo.el.value !== undo.value) { undo.el.value = undo.value; undo.el.dispatchEvent(new Event("input", { bubbles: true })); }
	if (store.asks.length || store.confirming) return;  // Changing views would detach an inline question from its verb.
	if (store.view === "spotlight") { const f = document.querySelector(".spot-field input"); f?.focus(); f?.select(); return; }
	if (store.view === "manager" && managerBusy()) return;
	openManagerSearch();
}
window.addEventListener("keyup", (e) => {
	const input = store.global?.settings?.input;
	if (input && isModifier(e, modifierKey(input))) chordMod = false;
}, true);
window.addEventListener("blur", () => { chordMod = false; });
window.addEventListener("keydown", (e) => {
	const input = store.global?.settings?.input;
	if (!store.open || capture || !input) return;
	const mod = modifierKey(input);
	if (mod < 0 || !(input.quickSearch >= 0)) return;
	if (isModifier(e, mod)) {
		if (!e.repeat) { chordMod = true; chordAt = performance.now(); chordUndo = e.target instanceof HTMLInputElement ? { el: e.target, value: e.target.value } : null; }
		return;
	}
	if (!keyIs(e, input.quickSearch) || !chordModifierHeld(e, mod)) return;
	if (inField(e.target)) {  // typing there: on purpose only
		if (!e.repeat) holdChord(e, chordSince(mod), sideless(mod) === 42 ? SHIFT_LEAD_MS : ROLL_MS, { isMod: (x) => isModifier(x, mod), gameMod: mod, fire: searchChord });
		return;
	}
	e.preventDefault();
	e.stopPropagation();
	if (!e.repeat) searchChord();
}, true);

const TABS = [
	{ id: "containers", label: "Containers", body: ContainersTab, home: true, tip: "Each container's role, categories and learned items" },
	{ id: "displays", label: "Displays", body: DisplaysTab, home: true, tip: "What each display holds and fills with" },
	{ id: "home", label: "Home", body: HomeTab, home: true, tip: "Template, areas, keep rules, sales and backups" },
	{ id: "settings", label: "Settings", body: SettingsTab, tip: "Every home's hotkeys, menus, sorting and selling" },
];

// A picker, a form or a question holds the manager: no bumper switching. A picker or a form also hides the tabs and the
// X (Manager); a question in place only dims them (useInert), so nothing moves.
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
	// A picker or a form has the manager to itself: its own Done, Back or Cancel is the one exit. A question opens in
	// place at its verb (InlineAsk) and leaves the tabs and the X where they are, dimmed.
	const busy = !!(store.detailSolo || store.changingMaster);
	// The manager's search (§4.5): the tabs without a match dim, the others count theirs.
	const found = searchNow();
	const df = scopedTo("displays") ? displayFilters() : null;
	const cf = scopedTo("containers") ? containerFilters() : null;
	const counts = found ? { ...found.tabs, ...(df ? { displays: df.visible.size } : null), ...(cf ? { containers: cf.visible.size } : null) } : null;
	return html`<div class="manager">
		<div class="manager-head"><img class="brand" src="img/logo.png" alt="" /><h2 class="title">${store.ctx?.kind === "settings" ? "Settings" : home?.inHome && tab.id !== "settings" ? home.name : "Dova Stash"}${!home?.inHome && home?.notHomeReason ? html`<span class="head-note">${home.notHomeReason}</span>` : null}</h2>
			${busy ? null : html`${tabs.length > 1 ? null : html`<${ManagerSearch} />`}<${CloseX} />`}</div>
		${tabs.length > 1 && !busy ? html`<nav class="tabs" aria-label="Sections">${tabs.map((t) => html`<button key=${t.id}
			class=${"tab" + (t.id === tab.id ? " on" : "") + (counts && !counts[t.id] ? " gs-dim" : "")}
			aria-current=${t.id === tab.id} data-tip=${t.tip} onClick=${() => set({ tab: t.id })}><span class="tab-name"><span class="mnemonic">${t.label[0]}</span>${t.label.slice(1)}</span>${counts?.[t.id] ? html`<span class="tab-count num">${counts[t.id]}</span>` : null}</button>`)}
			<${ManagerSearch} df=${df} cf=${cf} /></nav>` : null}
		<${Body} df=${df} cf=${cf} key=${`${tab.id}:${store.nav ?? 0}`} /></div>`;
}

// ---- Question, toasts, app ------------------------------------------------------------------------------------

let askReturn = null;  // the button that led to the open questions

// Settings › Menus › Size ([UI] iMenuSize, 85-190): every size is in rem, so the root size scales the whole page; 100
// is SkyUI's menu size (style.css bakes in the 0.8).
function applyScale(percent) {
	if (typeof percent !== "number" || !isFinite(percent)) return;
	document.documentElement.style.setProperty("--scale", String(Math.min(190, Math.max(85, percent)) / 100));
}
let pageAsks = 0;

// A destructive verb asks before it runs (docs/PRISMA-UI.md §4.4), in place at that verb (InlineAsk): the short question
// ("Remove Notes?", then what goes, muted), the verb and Cancel, Cancel focused. `danger`: the verb loses something (red).
// `opts.icon`: the verb's icon; `opts.more`: other answers between it and Cancel ({ label, icon, tip, onYes }). The
// page's own question: the plugin never sees it.
function confirmBox(text, yes, onYes, onNo, danger = true, opts = {}) {
	const anchor = recentVerb() ?? document.activeElement?.closest?.("button") ?? null;
	if (!store.asks.length) askReturn = anchor;
	const more = opts.more ?? [];
	set({ asks: [...store.asks, { id: `page-${++pageAsks}`, local: true, danger, text, anchor, buttons: [yes, ...more.map((m) => m.label), "Cancel"],
		icons: [opts.icon, ...more.map((m) => m.icon)], tips: [opts.tip, ...more.map((m) => m.tip)],
		resolve: (b) => (b === 0 ? onYes() : b > 0 && b <= more.length ? more[b - 1].onYes() : onNo?.()) }] });
	requestAnimationFrame(focusFirst);
}

// Answers a question, inline or in its window: the page's own runs its callback, the plugin's goes back as `answer`
// (button null: Esc or a click outside). Focus goes back to the control that asked.
function answerAsk(ask, button) {
	if (!store.asks.includes(ask)) return;  // answered already
	const rest = store.asks.filter((a) => a.id !== ask.id);
	const closing = ask.alone && !rest.length;
	const windowed = !!ask.alone || !!ask.windowed;
	if (ask.local) ask.resolve(button);
	else send({ t: "answer", id: ask.id, button, close: closing });
	// Only a question window fades out as itself; an inline one goes with its row.
	set({ asks: rest, open: closing ? false : store.open, askGone: closing || !windowed ? null : ask });
	if (!closing && windowed) setTimeout(() => store.askGone === ask && set({ askGone: null }), 180);
	const back = rest.length ? null : windowed ? askReturn : ask.anchor ?? askReturn;
	requestAnimationFrame(() => {
		// A new question or a search opened immediately after Cancel already owns focus.
		if (!store.open || store.asks !== rest || document.activeElement?.matches(".gs-field input")) return;
		if (back?.isConnected && !back.disabled && back.offsetParent) back.focus(); else focusFirst();
	});
}

function Ask({ ask }) {
	const answer = (button) => answerAsk(ask, button);
	useLayer(true, () => answer(null));
	useLayoutEffect(() => { if (ask.wasInline) focusFirst(); }, [ask]);
	return html`<${AskView} ask=${ask} answer=${answer} />`;
}

function AskView({ ask, answer, leaving }) {
	return html`<div class=${"scrim" + (leaving ? " leaving" : "")}></div>
		<${Win} kind="ask" leaving=${leaving}><div class=${"ask" + (leaving ? " leaving" : "")} role="dialog" aria-modal=${!leaving} aria-labelledby=${leaving ? null : "question"}>
			<div id=${leaving ? null : "question"} class="text" data-drag>${ask.text}</div>
			<div class="verbs">${ask.buttons.map((b, i) => html`<${Btn} kind="framed wrap" hotkey=${ask.wasInline ? undefined : String(i + 1)} icon=${answerIcon(b)}
				first=${ask.buttons.length > 1 && i === ask.buttons.length - 1} onClick=${() => answer?.(i)}>${b}<//>`)}</div></div><//>`;
}

function CardFor() {
	const ctx = store.ctx;
	if (!ctx) return null;
	switch (ctx.kind) {
	case "home": return html`<${HomeCard} />`;
	case "container": {
		const row = containerByRef(store.home, ctx.ref);
		return row?.master ? html`<${HomeCard} />` : row ? html`<${ContainerCard} key=${row.ref} row=${row} />`
			: html`<${Card} title=${ctx.name ?? "Container"} foot=${html`<${Btn} kind="primary" hotkey="1" icon="open" onClick=${() => act("browse", { ref: ctx.ref }, true)}>Open<//>`} />`;
	}
	case "setup": return html`<${SetupCard} />`;
	case "partOf": return html`<${PartOfCard} />`;
	case "area": return html`<${AreaCard} />`;
	case "display": return html`<${DisplayCard} key=${ctx.ref} ctx=${ctx} />`;
	case "mannequin": return html`<${MannequinCard} key=${ctx.ref} ctx=${ctx} />`;
	case "door": return html`<${DoorCard} key=${ctx.ref} ctx=${ctx} />`;
	default: return null;
	}
}

// ---- Windows: move, resize, remember ----------------------------------------------------------------------------

// Each kind of window (the card, the manager, a question) is one frame the player can drag by its head and size by
// the corner grip. Where it was left is remembered per kind, as fractions of the screen (so a new resolution keeps
// it on screen) and sizes in rem (so it scales with the text). A double click on the head puts it back.
const WIN_MIN = { card: [18, 12], manager: [44, 27], ask: [22, 10] };  // rem: width, height (a card's is style.css's least)
const RESIZE_H = { manager: true };  // the card and a question grow with their content; their height is a cap only
const WIN_MAXW = { card: 0.86, ask: 0.86, manager: 1 };  // of the screen's width (style.css's max-width)

// Any edge or corner sizes a window (the user's ask, 2026-12-10): the outer EDGE_PX inside its border, so no grab zone
// lies outside the window (lint `gutter`), the corners 1rem along each side. A card and a question size in width only,
// so they have their sides. A scrollbar there stays the scrollbar's. Returns "n", "se", ... or "".
const EDGE_PX = 5;
const EDGE_CURSOR = { n: "ns", s: "ns", e: "ew", w: "ew", nw: "nwse", se: "nwse", ne: "nesw", sw: "nesw" };
function edgeAt(el, kind, x, y, target) {
	const r = el.getBoundingClientRect();
	if (x < r.left || x > r.right || y < r.top || y > r.bottom) return "";
	const W = x - r.left < EDGE_PX, E = r.right - x < EDGE_PX, N = y - r.top < EDGE_PX, S = r.bottom - y < EDGE_PX;
	if (!W && !E && !N && !S) return "";
	let dir = W ? "w" : E ? "e" : "";
	if (RESIZE_H[kind]) {
		const c = rootRem();
		const v = N || ((W || E) && y - r.top < c) ? "n" : S || ((W || E) && r.bottom - y < c) ? "s" : "";
		const h = W || ((N || S) && x - r.left < c) ? "w" : E || ((N || S) && r.right - x < c) ? "e" : "";
		dir = v + h;
	}
	return dir && !onScrollbar(target, x, y, el) ? dir : "";
}
function onScrollbar(target, x, y, stop) {
	for (let el = target; el && el !== stop && el.nodeType === 1; el = el.parentElement) {
		const cs = getComputedStyle(el);
		if (!/(auto|scroll)/.test(cs.overflowX + cs.overflowY)) continue;
		const r = el.getBoundingClientRect();
		const bl = parseFloat(cs.borderLeftWidth) || 0, br = parseFloat(cs.borderRightWidth) || 0;
		const bt = parseFloat(cs.borderTopWidth) || 0, bb = parseFloat(cs.borderBottomWidth) || 0;
		const vx = r.left + bl + el.clientWidth, hy = r.top + bt + el.clientHeight;
		if (el.offsetWidth - bl - br - el.clientWidth > 0 && x >= vx && x <= r.right - br) return true;
		if (el.offsetHeight - bt - bb - el.clientHeight > 0 && y >= hy && y <= r.bottom - bb) return true;
	}
	return false;
}

// Toasts keep out of the windows' way (the user's ask, 2026-12-10): the stack stands in the first screen corner (top
// left, top right, bottom left, bottom right) whose room, 34rem by 9rem or the stack's own size when bigger, no window
// overlaps; with none free, the one overlapped least, a bottom one on a tie (a window's head and verbs are at its top). A stack showing lines keeps its corner while that stays free, so a
// line never moves because a window closed or another line came; it is placed again when a window covers it, never
// while one is dragged or sized. Empty, it goes back to the top left.
const TOAST_CORNERS = ["tl", "tr", "bl", "br"];
function placeToasts() {
	const stack = document.querySelector(".toasts");
	if (!stack) return;
	const wins = [...document.querySelectorAll(".win")].filter((w) => !w.matches(".leaving, .behind"));
	if (wins.some((w) => w.matches(".moving, .sizing"))) return;
	const shown = stack.children.length > 0;
	const rem = rootRem();
	const mx = innerWidth * 0.025, my = innerHeight * 0.03;
	const w = Math.max(Math.min(34 * rem, innerWidth - 2 * mx), shown ? stack.offsetWidth : 0);
	const h = Math.max(9 * rem, shown ? stack.offsetHeight : 0);
	const boxes = wins.map((b) => b.getBoundingClientRect());
	const cover = (c) => {
		const l = c[1] === "l" ? mx : innerWidth - mx - w, t = c[0] === "t" ? my : innerHeight - my - h;
		return boxes.reduce((a, b) => a + Math.max(0, Math.min(l + w, b.right) - Math.max(l, b.left)) * Math.max(0, Math.min(t + h, b.bottom) - Math.max(t, b.top)), 0);
	};
	const now = stack.dataset.corner || "tl";
	const best = shown && cover(now) === 0 ? now
		: TOAST_CORNERS.find((c) => cover(c) === 0) ?? ["bl", "br", "tl", "tr"].reduce((a, c) => (cover(c) < cover(a) ? c : a));
	if (now !== best || !stack.dataset.corner) stack.dataset.corner = best;
}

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
		const y = Math.min(Math.max(l.y, 0), 0.9);
		Object.assign(style, { left: `${x * 100}vw`, top: `${y * 100}vh`, right: "auto", transform: "none", "--maxh": `${(1 - y) * 100}vh` });
	}
	if (l.w) style["--w"] = `${l.w}rem`;
	if (l.h) style["--h"] = `${l.h}rem`;
	return style;
}

function Win({ kind, leaving, behind, children }) {
	const ref = useRef(null);
	const begin = (e, mode, dir = "se") => {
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
		el.style.setProperty("--maxh", `${innerHeight - r.top}px`);
		if (mode === "size") { el.querySelector(":scope > .card")?.style.removeProperty("min-width"); held.current = null; }
		el.classList.add(mode === "move" ? "moving" : "sizing");
		if (mode === "size") document.documentElement.dataset.cursor = EDGE_CURSOR[dir];  // kept while the mouse leaves the edge
		const [minW, minH] = WIN_MIN[kind];
		const maxW = innerWidth * (WIN_MAXW[kind] ?? 1);
		const onMove = (ev) => {
			const dx = ev.clientX - sx;
			const dy = ev.clientY - sy;
			if (mode === "move") {
				// Flush with the screen's edges at most (the user's asks: 2026-12-08 the top, 2026-12-10 the sides, "invisible
				// padding"): no room is kept around a window, so where it stops is its own edge.
				const x = Math.min(Math.max(r.left + dx, 0), Math.max(0, innerWidth - r.width));
				const y = Math.min(Math.max(r.top + dy, 0), Math.max(0, innerHeight - r.height));
				el.style.left = `${x}px`;
				el.style.top = `${y}px`;
				el.style.setProperty("--maxh", `${innerHeight - y}px`);
			} else {
				// The edge held moves; the opposite one stays where it was.
				const clamp = (v, lo, hi) => Math.min(Math.max(v, lo), Math.max(lo, hi));
				if (dir.includes("e")) el.style.setProperty("--w", `${clamp(r.width + dx, minW * rem, Math.min(maxW, innerWidth - r.left)) / rem}rem`);
				else if (dir.includes("w")) {
					const w = clamp(r.width - dx, minW * rem, Math.min(maxW, r.right));
					el.style.setProperty("--w", `${w / rem}rem`);
					el.style.left = `${r.right - w}px`;
				}
				if (RESIZE_H[kind] && dir.includes("s")) el.style.setProperty("--h", `${clamp(r.height + dy, minH * rem, innerHeight - r.top) / rem}rem`);
				else if (RESIZE_H[kind] && dir.includes("n")) {
					const h = clamp(r.height - dy, minH * rem, r.bottom);
					el.style.top = `${r.bottom - h}px`;
					el.style.setProperty("--maxh", `${innerHeight - (r.bottom - h)}px`);
					el.style.setProperty("--h", `${h / rem}rem`);
				}
			}
		};
		const onUp = (ev) => {
			document.removeEventListener("mousemove", onMove);
			document.removeEventListener("mouseup", onUp);
			el.classList.remove("moving", "sizing");
			delete document.documentElement.dataset.cursor;
			if (Math.abs(ev.clientX - sx) < 3 && Math.abs(ev.clientY - sy) < 3) {
				// A click, not a drag: the frame stays exactly where it was (a lifted picker stays lifted).
				el.style.cssText = before;
				return;
			}
			const n = el.getBoundingClientRect();
			// A move sets a new resting place (a picker open across it stays where it was dropped); a resize keeps the
			// resting top, not where an open picker lifted it.
			const resting = mode === "size" && !dir.includes("n") && pin.current !== null ? pin.current : null;
			if (mode !== "size") { pin.current = null; lift.current = null; }
			const entry = { ...(store.layout[kind] ?? {}), x: n.left / innerWidth, y: resting ?? n.top / innerHeight };
			if (mode === "size") {
				const frame = el.firstElementChild;  // the window
				const box = frame.getBoundingClientRect();
				entry.w = Math.round((box.width / rem) * 4) / 4;
				if (RESIZE_H[kind]) entry.h = Math.round((box.height / rem) * 4) / 4;
				// Sized from the left or the top, the size's rounding goes to the edge held, so the opposite one stays put.
				if (dir.includes("w")) entry.x = Math.max(0, box.right - entry.w * rem) / innerWidth;
				if (RESIZE_H[kind] && dir.includes("n")) entry.y = Math.max(0, box.bottom - entry.h * rem) / innerHeight;
			}
			saveLayout(kind, entry);
			if (mode === "size" && kind === "manager") requestAnimationFrame(() => {
				el.querySelector(".rail-list .item.on")?.scrollIntoView({ block: "nearest" });
				if (!landedEl?.isConnected) return;
				landedEl.closest(".piece-landing")?.classList.remove("piece-landing");
				landedEl.scrollIntoView({ block: "nearest" });
				if (landedEl.matches(".held")) pinPiece(landedEl);
			});
		};
		document.addEventListener("mousemove", onMove);
		document.addEventListener("mouseup", onUp);
	};
	// A saved place can leave part of the frame off screen (another resolution, a taller manager): pull it back in.
	const pin = useRef(null);
	const lift = useRef(null);
	const hadSaved = useRef(!!store.layout?.[kind]);
	// A card is as wide as what it shows (style.css, .card) but never narrows while it is open: the widest it has been is
	// held as its min-width, so a picker, a builder or a question closing moves nothing. Another card (a new context),
	// another text size (a new resolution or Size) or a width the player saved starts over.
	const held = useRef(null);
	const holdWidth = (el, saved) => {
		const card = kind === "card" ? el.querySelector(":scope > .card") : null;
		if (!card) return;
		const rem = rootRem();
		const h = held.current;
		if (saved?.w || !h || h.ctx !== store.ctx || h.rem !== rem || h.card !== card) {
			card.style.removeProperty("min-width");
			held.current = { ctx: store.ctx, rem, card, w: 0 };
		}
		if (saved?.w) return;
		const w = card.offsetWidth;
		if (w > held.current.w + 0.5) { held.current.w = w; card.style.minWidth = `${w}px`; }
	};
	useLayoutEffect(() => {
		const fit = () => {
			const el = ref.current;
			if (!el || el.classList.contains("moving") || el.classList.contains("sizing")) return;
			const saved = store.layout[kind];
			holdWidth(el, saved);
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
				const top = Math.max(0, Math.min(((searching ? lift.current : null) ?? pin.current) * innerHeight, innerHeight - r0.height));
				const left = Math.min(Math.max(r0.left, 0), Math.max(0, innerWidth - r0.width));
				lift.current = searching ? top / innerHeight : null;
				Object.assign(el.style, { left: `${left}px`, top: `${top}px`, right: "auto", transform: "none" });
				el.style.setProperty("--maxh", `${innerHeight - top}px`);
				return;
			}
			if (anchored) el.style.removeProperty("--maxh");  // measured at the normal cap, not the room left below
			const r = el.getBoundingClientRect();
			const want = anchored ? Math.min(Math.max(saved.y, 0), 0.9) * innerHeight : r.top;
			const wantX = anchored && typeof saved.x === "number" ? Math.min(Math.max(saved.x, 0), 0.95) * innerWidth : r.left;
			const x = Math.min(Math.max(wantX, 0), Math.max(0, innerWidth - r.width));
			const y = Math.min(Math.max(want, 0), Math.max(0, innerHeight - r.height));
			if (anchored) el.style.setProperty("--maxh", `${innerHeight - y}px`);
			if (Math.abs(x - r.left) <= 0.5 && Math.abs(y - r.top) <= 0.5) return;
			Object.assign(el.style, { left: `${x}px`, top: `${y}px`, right: "auto", transform: "none" });
			el.style.setProperty("--maxh", `${innerHeight - y}px`);
		};
		const refit = () => { fit(); placeToasts(); };  // a window grown by what it shows may now cover the toasts
		fit();
		addEventListener("resize", refit);
		let queued = false;
		const observer = typeof MutationObserver === "function" ? new MutationObserver(() => {
			if (queued) return;
			queued = true;
			requestAnimationFrame(() => { queued = false; refit(); });
		}) : null;
		if (ref.current) observer?.observe(ref.current, { childList: true, subtree: true });
		return () => { removeEventListener("resize", refit); observer?.disconnect(); };
	}, [kind, leaving, store.layout[kind], store.ctx, store.global?.settings?.ui?.scale]);
	// Hover on an edge shows its cursor. A press there sizes at once on the window's own surface (its head, a pane); on a
	// row, a button or a switch it waits for the mouse to move 3 px, so a click still clicks (a rail row's outer pixels
	// stay the row's) and only a drag sizes, its click then dropped.
	const onHover = (e) => {
		const el = ref.current;
		if (!el || leaving || el.classList.contains("moving") || el.classList.contains("sizing")) return;
		const dir = edgeAt(el, kind, e.clientX, e.clientY, e.target);
		const cursor = dir ? EDGE_CURSOR[dir] : "";
		if ((el.dataset.cursor ?? "") !== cursor) { if (cursor) el.dataset.cursor = cursor; else delete el.dataset.cursor; }
	};
	const onLeave = () => { if (ref.current) delete ref.current.dataset.cursor; };
	const onEdgeDown = (e) => {
		const el = ref.current;
		if (!el || leaving || e.button !== 0 || e.target.closest?.(".grip")) return;
		const dir = edgeAt(el, kind, e.clientX, e.clientY, e.target);
		if (!dir) return;
		if (!e.target.closest?.("button, input, textarea, select, a, .chip, [role=switch], [role=option], [role=tab]")) { begin(e, "size", dir); return; }
		const sx = e.clientX, sy = e.clientY;
		const stop = () => { document.removeEventListener("mousemove", wait); document.removeEventListener("mouseup", stop); };
		const wait = (ev) => {
			if (Math.abs(ev.clientX - sx) < 3 && Math.abs(ev.clientY - sy) < 3) return;
			stop();
			const eat = (c) => { c.stopPropagation(); c.preventDefault(); };
			document.addEventListener("click", eat, true);
			document.addEventListener("mouseup", () => setTimeout(() => document.removeEventListener("click", eat, true), 0), { once: true });
			begin(e, "size", dir);
		};
		document.addEventListener("mousemove", wait);
		document.addEventListener("mouseup", stop);
	};
	const onDown = (e) => {
		const handle = e.target.closest?.(".card-head, .manager-head, [data-drag]");
		if (!handle || e.target.closest("button, input, textarea, select, a, .chip")) return;
		begin(e, "move");
	};
	const onDouble = (e) => {
		if (!e.target.closest?.(".card-head, .manager-head, [data-drag]") || e.target.closest("button, input")) return;
		if (store.layout[kind]) saveLayout(kind, null);
	};
	return html`<div ref=${ref} class=${`win ${kind}-win` + (leaving ? " leaving" : "") + (behind ? " behind" : "")} style=${winStyle(kind)} onMouseDown=${onDown} onMouseDownCapture=${onEdgeDown} onMouseMove=${onHover} onMouseLeave=${onLeave} onDblClick=${onDouble}>
		${children}
		${leaving ? null : html`<div class="grip" aria-hidden="true" onMouseDown=${(e) => begin(e, "size")}></div>`}</div>`;
}

const FADE_MS = 180;

// ---- Exit fades ---------------------------------------------------------------------------------------------------
// What closes inside a window (a list, a picker, a fold, an inline question, a tab's pane, the detail of another rail
// row) is gone at once: focus, Esc, keys and clicks move on. A still copy of it fades out where it stood (docs/PRISMA-UI.md
// §2 "Motion"). Preact calls options.unmount before it removes a node; the copy goes in a layer of its own after the
// page, under copies of its ancestors (display: contents, so every selector still styles it), clipped by the panes
// that clipped it, backed by the surface it sat on so the new state shows through as it fades. It keeps no ids, data
// or tab stops, takes no clicks, and is dropped at its animation's end or when its window goes. Windows, the page and
// toasts fade on their own (.stage, .leaving).
const EXIT_FADE = ".dropdown-list, .picker, .confirm-row, .ask-row, .fold-body, .upkeep, .sale-lines, .retrieve, .set-picker-body, "
	+ ".title-edit, .manager-main, .detail > .card, .detail.settings";
const EXIT_MAX_NODES = 2500;  // a bigger pane just goes (its successor still fades in)
const exitGhosts = [];        // { box, win }
const exitSeen = new Map();   // element -> covered (it or an ancestor already fades, or its window goes), this render
let exitLayer = null;
const opaque = (c) => !!c && c !== "transparent" && !/rgba\([^)]*,\s*0\)$/.test(c);

function dropGhosts(win) {
	for (let i = exitGhosts.length - 1; i >= 0; i--) {
		if (!win || exitGhosts[i].win === win) { exitGhosts[i].box.remove(); exitGhosts.splice(i, 1); }
	}
}

// The DOM node `el` is about to be removed.
function exitFade(el) {
	if (!exitSeen.size) queueMicrotask(() => exitSeen.clear());
	if (exitSeen.get(el.parentElement)) { exitSeen.set(el, true); return; }
	if (el.classList.contains("win") || el.classList.contains("stage")) { dropGhosts(el.classList.contains("win") ? el : null); exitSeen.set(el, true); return; }
	const fades = el.isConnected && (el.matches(EXIT_FADE) || disclosed(el)) && ghost(el);
	exitSeen.set(el, fades);
}

// A Learned or Routing line under its open disclosure.
function disclosed(el) {
	if (!el.classList.contains("line")) return false;
	for (let s = el.previousElementSibling, n = 0; s && n < 2; s = s.previousElementSibling, n++) {
		if (s.matches(".btn.disclosure")) return s.getAttribute("aria-expanded") === "true";
		if (!s.classList.contains("line")) return false;
	}
	return false;
}

function ghost(el) {
	if (el.getElementsByTagName("*").length > EXIT_MAX_NODES) return false;
	const r = el.getBoundingClientRect();
	if (r.width < 1 || r.height < 1) return false;
	const clip = { l: 0, t: 0, r: innerWidth, b: innerHeight };
	let bg = "";
	const chain = [];
	for (let a = el; a && a !== document.body && a !== document.documentElement; a = a.parentElement) {
		if (a !== el) chain.unshift(a);
		const cs = getComputedStyle(a);
		if (!bg && opaque(cs.backgroundColor)) bg = a === el ? "own" : cs.backgroundColor;
		if (a !== el && (cs.overflowX !== "visible" || cs.overflowY !== "visible")) {
			const p = a.getBoundingClientRect();
			clip.l = Math.max(clip.l, p.left); clip.t = Math.max(clip.t, p.top);
			clip.r = Math.min(clip.r, p.right); clip.b = Math.min(clip.b, p.bottom);
		}
	}
	if (clip.r - clip.l < 1 || clip.b - clip.t < 1) return false;
	const box = document.createElement("div");
	box.className = "ghost-box";
	Object.assign(box.style, { left: `${clip.l}px`, top: `${clip.t}px`, width: `${clip.r - clip.l}px`, height: `${clip.b - clip.t}px` });
	let host = box;
	for (const a of chain) {
		const c = a.cloneNode(false);
		c.removeAttribute("id");
		c.classList.add("ghost-chain");
		host.appendChild(c);
		host = c;
	}
	const copy = el.cloneNode(true);
	const from = [el, ...el.querySelectorAll("*")];
	const to = [copy, ...copy.querySelectorAll("*")];
	const scrolled = [];
	for (let i = 0; i < to.length; i++) {
		const a = from[i], b = to[i];
		if (b instanceof HTMLElement) {
			b.removeAttribute("id");
			for (const k of Object.keys(b.dataset)) if (k !== "key" && k !== "depth") delete b.dataset[k];
			if (b.matches("button, input, textarea, select, a, [tabindex]")) b.tabIndex = -1;
		}
		if (a.scrollTop || a.scrollLeft) scrolled.push([b, a.scrollTop, a.scrollLeft]);
		if (a.tagName === "INPUT" || a.tagName === "TEXTAREA") b.value = a.value;
	}
	copy.classList.add("ghost");
	Object.assign(copy.style, { position: "absolute", left: `${r.left - clip.l}px`, top: `${r.top - clip.t}px`, right: "auto", bottom: "auto",
		width: `${r.width}px`, height: `${r.height}px`, margin: "0", boxSizing: "border-box", transform: "none",
		minWidth: "0", minHeight: "0", maxWidth: "none", maxHeight: "none" });
	if (bg && bg !== "own") copy.style.backgroundColor = bg;
	host.appendChild(copy);
	if (!exitLayer?.isConnected) {
		exitLayer = document.createElement("div");
		exitLayer.className = "ghosts";
		exitLayer.setAttribute("aria-hidden", "true");
		document.body.appendChild(exitLayer);
	}
	exitLayer.appendChild(box);
	for (const [b, top, left] of scrolled) { b.scrollTop = top; b.scrollLeft = left; }
	const entry = { box, win: el.closest(".win") };
	exitGhosts.push(entry);
	const done = () => { clearTimeout(timer); box.remove(); const i = exitGhosts.indexOf(entry); if (i >= 0) exitGhosts.splice(i, 1); };
	const timer = setTimeout(done, 600);  // no animationend (a hidden window, no animations): gone anyway
	copy.addEventListener("animationend", (e) => { if (e.target === copy) done(); });
	// Once the render is done, the window may have shrunk (a card grows with its content): the copy fades inside it.
	queueMicrotask(() => {
		const frame = entry.win?.isConnected ? entry.win.querySelector(":scope > .card, :scope > .manager, :scope > .ask") : null;
		if (!frame) return;
		const f = frame.getBoundingClientRect();
		const l = Math.max(clip.l, f.left + frame.clientLeft), t = Math.max(clip.t, f.top + frame.clientTop);
		const w = Math.min(clip.r, f.left + frame.clientLeft + frame.clientWidth) - l, h = Math.min(clip.b, f.top + frame.clientTop + frame.clientHeight) - t;
		if (w < 1 || h < 1) { done(); return; }
		Object.assign(box.style, { left: `${l}px`, top: `${t}px`, width: `${w}px`, height: `${h}px` });
		Object.assign(copy.style, { left: `${r.left - l}px`, top: `${r.top - t}px` });
	});
	return true;
}

{
	const options = preact.options;
	const before = options.unmount;
	options.unmount = (vnode) => {
		const el = vnode.__e;  // the vnode's DOM node (Preact's _dom)
		if (typeof vnode.type === "string" && el?.nodeType === 1) {
			try { exitFade(el); } catch { /* a fade is never worth a broken page */ }
		}
		before?.(vnode);
	};
}

// ---- Scrolling ----------------------------------------------------------------------------------------------------
// Each scrolling pane opens where the player left it (the user's rule, 2026-12-08: "remember where the user left off"):
// the manager's rail and detail per tab (Settings per section), a card's body per kind of card. Kept in store.prefs
// ("scroll.<where>.<pane>", PrismaView.json); a pane at the top keeps nothing.
const SCROLL_PANES = [".rail-list", ".detail", ".card-body"];
const scrollPlace = () => store.view === "manager"
	? `m.${store.tab}${store.tab === "settings" ? "." + (store.prefs["settings.section"] ?? "") : ""}`
	: `c.${store.ctx?.kind ?? "card"}`;
const paneKey = (el) => {
	if (el.closest?.(".ghosts")) return null;  // an exit fade's copy (Exit fades) keeps no place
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
	const wasOpen = useRef(false);
	const fadeUntil = useRef(0);
	useEffect(() => {
		rerender = () => tick((n) => n + 1);
		rerender();  // messages that came before the first render are in the store already
		send({ t: "ready" });
	}, []);
	// Closing keeps the last view on screen while it fades out, from the render that closes it (the same stage turns
	// .out, so its opacity eases to 0; a close is final at once, the fade is only drawn); opening again mid-fade fades
	// it back in.
	if (wasOpen.current && !store.open) { fadeUntil.current = performance.now() + FADE_MS; setTimeout(() => rerender(), FADE_MS + 20); }
	wasOpen.current = store.open;
	const fading = !store.open && performance.now() < fadeUntil.current;
	// While the page fades out it keeps drawing what it showed: the last view and the last question.
	const last = useRef({ ask: null, alone: false });
	useLayoutEffect(() => placeToasts(), [store.open, store.view, store.tab, store.toasts.length, store.asks.length, store.layout]);  // a window opened, closed, dropped or sized, or a line came or went
	// A question opens at the verb that asked it (InlineAsk); only one with no verb on screen to sit at gets its own window.
	const inline = inlineAsk();
	const ask = inline ? null : store.asks[0];
	// Check only the question this render tried to draw. A previous render's passive effect could see a newer
	// question before its row existed. If an inline row later disappears, its answers must never gain number keys.
	useLayoutEffect(() => {
		if (!inline) return;
		if (document.getElementById(`q-${inline.id}`)) inline.wasInline = true;
		else { inline.windowed = true; rerender(); }
	});
	if (store.open) last.current = { ask: ask ?? null, alone: !!ask?.alone };
	const drawn = store.open || fading;
	const alone = store.open ? !!ask?.alone : last.current.alone;
	const showCard = drawn && !alone;
	const ctx = store.ctx;
	// The frame is keyed by what it shows, so moving between a card and the manager (or to another thing) rises anew.
	const winKey = store.view === "manager" ? "manager" : `card:${ctx?.kind}:${ctx?.ref ?? ctx?.cell}`;
	const banner = store.banner ?? store.bannerGone;
	const bannerLeaving = !store.banner && !!store.bannerGone;
	const padMode = document.body.classList.contains("pad");
	const padCode = store.global?.settings?.input?.gamepadHotkey ?? banner?.gamepadHotkey ?? store.init?.gamepadHotkey ?? 0;
	const keyCode = store.global?.settings?.input?.hotkey ?? banner?.hotkey?.code ?? store.init?.hotkey?.code ?? 0;
	const ackCode = padMode && padCode > 0 ? padCode : keyCode;  // -1: no gamepad hotkey
	return html`
		${banner && !drawn ? html`<div class=${"hud-banner" + (bannerLeaving ? " leaving" : "")} role="status" aria-live="polite">
			<${UiIcon} name="warn" />
			<div class="hud-banner-body">
				${(banner.lines ?? []).map((line) => html`<div class="hud-banner-line">${line}</div>`)}
				<div class="hud-banner-ack">Press ${ackCode ? html`<${KeyArt} code=${ackCode} />` : html`<span class="key-name">${banner.hotkey?.name || "hotkey"}</span>`} to acknowledge</div>
			</div></div>` : null}
		<div class="toasts" role="status">${store.toasts.map((t) => html`<div key=${t.id}
			class=${"toast" + (t.failed ? " failed" : t.idle ? " idle" : "") + (t.leaving ? " leaving" : "")}><${UiIcon} name=${toastIcon(t)} /><span>${t.text}</span></div>`)}</div>
		${drawn ? html`<div class=${"stage" + (store.open ? " in" : " out")}>
			${showCard && store.view === "spotlight" ? html`<${Spotlight} key="spotlight" />`
				: showCard ? html`<${Win} key=${winKey} behind=${!!(store.open && ask)} kind=${store.view === "manager" ? "manager" : "card"}>${store.view === "manager" ? html`<${Manager} />` : html`<${CardFor} />`}<//>` : null}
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
// Ultralight (Prisma UI's browser) leaves KeyboardEvent.code empty in game. A key is named by its code where the event
// has one, else by its Windows key code (keyCode), else by its KeyboardEvent.key (keysOf).
const VK_NAMED = { Backquote: 192, Minus: 189, Equal: 187, BracketLeft: 219, BracketRight: 221, Semicolon: 186, Quote: 222, Backslash: 220,
	Comma: 188, Period: 190, Slash: 191, Tab: 9, Space: 32, Home: 36, End: 35, PageUp: 33, PageDown: 34, Insert: 45, Delete: 46, Backspace: 8,
	Enter: 13, NumpadEnter: 13, CapsLock: 20, ShiftLeft: 16, ShiftRight: 16, ControlLeft: 17, ControlRight: 17, AltLeft: 18, AltRight: 18,
	ArrowUp: 38, ArrowDown: 40, ArrowLeft: 37, ArrowRight: 39, NumpadSubtract: 109, NumpadAdd: 107, NumpadDecimal: 110, NumpadDivide: 111, NumpadMultiply: 106 };
function vkOf(code) {
	const m = /^(?:Key([A-Z])|Digit(\d)|F(\d+)|Numpad(\d))$/.exec(code);
	return !m ? VK_NAMED[code] ?? 0 : m[1] ? m[1].charCodeAt(0) : m[2] ? 48 + Number(m[2]) : m[3] ? 111 + Number(m[3]) : 96 + Number(m[4]);
}
const KEY_CHARS = { Backquote: "`~", Minus: "-_", Equal: "=+", BracketLeft: "[{", BracketRight: "]}", Backslash: "\\|", Semicolon: ";:", Quote: "'\"",
	Comma: ",<", Period: ".>", Slash: "/?", Space: " ", Digit1: "1!", Digit2: "2@", Digit3: "3#", Digit4: "4$", Digit5: "5%", Digit6: "6^", Digit7: "7&",
	Digit8: "8*", Digit9: "9(", Digit0: "0)" };
// The KeyboardEvent.key values a key can have: its characters on a US layout, shifted or not, or its name. The numpad's
// digits are the top row's there, so they have none (the game names them: gameKey).
function keysOf(code) {
	if (/^Key[A-Z]$/.test(code)) return [code[3].toLowerCase(), code[3]];
	if (KEY_CHARS[code]) return [...KEY_CHARS[code]];
	const side = /^(Shift|Control|Alt)(?:Left|Right)$/.exec(code);
	if (side) return [side[1]];
	if (code === "NumpadEnter") return ["Enter"];
	return /^(F\d+|Arrow\w+|Home|End|Page\w+|Insert|Delete|Backspace|Enter|Tab|CapsLock)$/.test(code) ? [code] : [];
}
// The event is DirectInput key `dx`. A key the page has named once keeps to the page's events (gameKey).
function keyIs(e, dx) {
	const code = DX[dx];
	if (!code) return false;
	const k = e.code ? e.code === code : e.keyCode ? e.keyCode === vkOf(code) : keysOf(code).includes(e.key);
	if (k) domNames.add(dx);
	return k;
}
// One key from its press to its release: its code, else its key code, else its character.
const keyId = (e) => e.code || (e.keyCode ? "vk" + e.keyCode : "key:" + (e.key ?? "").toLowerCase());

function scope() {
	const win = document.querySelector(".ask:not(.leaving)") ?? document.querySelector(".manager") ?? document.querySelector(".card") ?? document.querySelector(".spotlight");
	// An open inline confirmation, or a name being edited, takes the keys: number keys and arrows can't reach the verbs
	// behind it.
	return win?.querySelector(".confirm-row") ?? win?.querySelector(".named.editing") ?? win;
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
		const target = (selector && root?.querySelector(selector)) ?? root?.querySelector(".btn.category-trigger, .chip-open") ?? root?.querySelector(".dropdown-trigger[data-first], [role='switch'][data-first]");
		if (target) target.focus();
		else focusFirst();
	});
}

function focusables(root) {
	return root ? [...root.querySelectorAll("button:not([disabled]):not([tabindex='-1']), input")].filter((el) => el.offsetParent !== null && !el.closest("[inert]")) : [];
}

// The manager's first focus is the selected row; a tab with none (Learned, Home, or a list still on its way) holds it on
// its own tab, never the first one (a ring on Containers read as the tab shown). `focusOnTab`: the row takes it when it comes.
let focusOnTab = false;

function focusFirst() {
	const root = scope();
	if (!root) return;
	const primary = root.querySelector(".rail-list .item.on") ?? root.querySelector(".picker .search") ?? root.querySelector("[data-first]") ?? root.querySelector(".btn.primary")
		?? root.querySelector(".card-foot .btn:not([disabled])") ?? root.querySelector(".tabs .tab.on")
		?? focusables(root).find((e) => !e.classList.contains("close-x")) ?? focusables(root)[0];
	focusOnTab = !!primary?.matches(".tab.on");
	primary?.focus();
}

const ROWS = ".chips, .card-foot, .tabs, .verbs";

function move(dir, sideways, rows) {
	const root = scope();
	if (!root) return;
	let list = focusables(root);
	const active = document.activeElement;
	// Down enters the results, never an Apply or Advanced icon. Tab still visits every control.
	const picker = rows && active?.closest(".category-value .dropdown-list, .picker");
	if (picker) {
		const field = picker.querySelector(".search-box input.search");
		const first = picker.querySelector(".options button.opt:not(:disabled)");
		if (field && (dir > 0 && active === field || dir < 0 && active === first)) {
			(dir > 0 ? first : field)?.focus();
			return;
		}
	}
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
		const group = active.closest(".chips, .verbs, .tabs, .card-foot, .confirm-row, .line");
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
	const box = tipBox;
	if (box) { box.classList.add("leaving"); setTimeout(() => box.remove(), 120); }
	tipBox = null;
	tipFor = null;
}
// A tip stays inside the window its control is in (and the screen): centred under the control, slid sideways to fit,
// above it when there is no room below, no wider than the window. A window too short for it uses the screen's height.
function placeTip(box, target) {
	const M = 8, GAP = 6;
	const r = target.getBoundingClientRect();
	const win = target.closest(".win")?.getBoundingClientRect();
	const left = Math.max(M, (win?.left ?? 0) + M), right = Math.min(window.innerWidth - M, (win?.right ?? window.innerWidth) - M);
	const room = Math.max(120, right - left);
	if (box.offsetWidth > room) box.style.maxWidth = `${room}px`;
	const w = box.offsetWidth, h = box.offsetHeight;
	const x = Math.max(left, Math.min(r.left + r.width / 2 - w / 2, right - w));
	const fits = (top, bottom) => (r.bottom + GAP + h <= bottom ? r.bottom + GAP : r.top - GAP - h >= top ? r.top - GAP - h : null);
	const y = fits(Math.max(M, (win?.top ?? 0) + M), Math.min(window.innerHeight - M, (win?.bottom ?? window.innerHeight) - M))
		?? fits(M, window.innerHeight - M) ?? Math.max(M, window.innerHeight - M - h);
	box.style.left = `${x}px`;
	box.style.top = `${y}px`;
}
// A click that puts something new under a pointer that doesn't move (+ opening the picker's search field there) shows
// no tip until the pointer moves: a tip answers a hover, never a click.
let pointerStill = false;
// A shortened name shows itself whole on hover. Fully visible labels need no repeat.
function cutName(el) {
	const name = el?.closest?.(".picker .opt .name, .rail-list .pill-name, .rail-list .row-name");
	return name && name.scrollWidth > name.clientWidth + 1 ? name : null;
}
function hoverTip(el) {
	const target = cutName(el) ?? el?.closest?.("[data-tip]");
	if (target === tipFor) return;
	hideTip();
	if (!(target?.dataset.tip || target?.textContent) || pointerStill) return;
	if (target.getAttribute("aria-haspopup") === "listbox" && target.getAttribute("aria-expanded") === "true") return;
	tipFor = target;
	tipTimer = setTimeout(() => {
		if (!target.isConnected) return;
		tipBox = document.createElement("div");
		tipBox.className = "hover-tip";
		tipBox.textContent = target.dataset.tip || target.textContent.trim();
		document.body.appendChild(tipBox);
		placeTip(tipBox, target);
	}, 350);
}
document.addEventListener("mouseover", (e) => hoverTip(e.target));
document.addEventListener("mousemove", (e) => { if (pointerStill) { pointerStill = false; hoverTip(e.target); } });
document.addEventListener("mousedown", () => { hideTip(); pointerStill = true; }, true);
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

window.addEventListener("mousedown", () => { document.body.classList.add("mouse"); focusOnTab = false; }, true);

window.addEventListener("mousedown", (e) => {
	if (!capture || capture.pad || capture.keysOnly || MOUSE_DX[e.button] == null) return;
	e.preventDefault();
	capture.done(MOUSE_DX[e.button]);
}, true);

// Typing that lost its field (a render took the field away or moved the focus while the player typed) is still typing:
// a letter or digit within a moment of the last key typed into a text field is not a shortcut (a tab's letter, a
// verb's number), so a word typed on never switches tabs or runs verbs. It goes on into that field while the field is
// there, else nowhere; each such key keeps the moment going. A deliberate move (a click, Tab, an arrow, Enter, Esc) ends it.
const TYPING_GRACE_MS = 800;
let typedIn = null;  // the text field the last key went to
let typedAt = -Infinity;  // when (performance.now()); never yet
window.addEventListener("keydown", (e) => {
	if (inField(e.target)) { typedIn = e.target; typedAt = performance.now(); }
	else if (e.key.length !== 1) typedAt = -Infinity;
}, true);
window.addEventListener("mousedown", () => { typedAt = -Infinity; }, true);
function strayTyping(e) {
	if (!/^[a-z0-9]$/i.test(e.key) || e.ctrlKey || e.altKey || e.metaKey || performance.now() - typedAt > TYPING_GRACE_MS) return false;
	typedAt = performance.now();
	const f = typedIn;
	if (f?.isConnected && f.offsetParent && !f.disabled && !f.readOnly) {
		f.focus();
		if (!e.repeat) typeInto(f, e.key);
	}
	return true;
}

window.addEventListener("keydown", (e) => {
	document.body.classList.remove("pad", "mouse");
	focusOnTab = false;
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
	// F2 renames what the card or the manager's detail shows (its pencil, InPlaceName), as in a file manager.
	if (e.key === "F2" && !e.repeat && !typing) {
		const pencil = scope()?.querySelector(".detail .name-edit[data-rename], .card .name-edit[data-rename]") ?? scope()?.querySelector(".name-edit[data-rename]");
		if (pencil) { e.preventDefault(); pencil.click(); }
		return;
	}
	// Typing that lost its field is still typing: no tab letter or number key fires mid-word (strayTyping).
	if (!typing && strayTyping(e)) { e.preventDefault(); return; }
	// A tab's letter (its underlined first letter) opens it, as K+letter does from the world.
	if (!typing && !e.repeat && !e.ctrlKey && !e.altKey && !e.metaKey && store.view === "manager" && !managerBusy() && /^[a-z]$/i.test(e.key)) {
		const t = tabsNow().find((x) => x.label[0].toLowerCase() === e.key.toLowerCase());
		// Focus on a tab follows to the new one; focus in the content leaves with it and lands on the new tab's row.
		if (t && tabsNow().length > 1) { e.preventDefault(); const onTabs = !!document.activeElement?.closest?.(".tabs"); set({ tab: t.id }); if (onTabs) requestAnimationFrame(() => document.querySelector(".tab.on")?.focus()); return; }
	}
	if (e.key === "ArrowDown" || (e.key === "Tab" && !e.shiftKey)) { e.preventDefault(); move(1, false, e.key === "ArrowDown" && (!typing || e.target.matches(".picker input.search, .category-value input.search"))); return; }
	if (e.key === "ArrowUp" || (e.key === "Tab" && e.shiftKey)) { e.preventDefault(); move(-1, false, e.key === "ArrowUp" && !typing); return; }
	if (!typing && (e.key === "ArrowRight" || e.key === "ArrowLeft") && twistFocused(e.key === "ArrowRight")) { e.preventDefault(); return; }
	if (!typing && (e.key === "ArrowRight" || e.key === "ArrowLeft") && crossPanes(e.target, e.key === "ArrowRight")) { e.preventDefault(); return; }
	if (!typing && e.key === "ArrowRight") { e.preventDefault(); move(1, true); return; }
	if (!typing && e.key === "ArrowLeft") { e.preventDefault(); move(-1, true); return; }
	// Ctrl+Enter anywhere in a category picker presses its ✓ (Apply, else Done; docs/PRISMA-UI.md §2).
	if (e.key === "Enter" && e.ctrlKey && !e.repeat && e.target.closest?.(".category-control")) {
		const commit = e.target.closest(".category-control").querySelector(".picker-exit.commit");
		if (commit) { e.preventDefault(); commit.click(); return; }
	}
	if (typing && e.key === "Enter" && !e.repeat && e.target.closest(".category-value .dropdown-list, .picker")) {
		const host = e.target.closest(".category-value .dropdown-list, .picker");
		const hits = [...host.querySelectorAll("button.opt:not(:disabled)")].filter((o) => o.offsetParent);
		if (hits.length === 1) { e.preventDefault(); hits[0].click(); return; }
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
		const group = el.closest(".chips, .verbs, .tabs, .card-foot, .confirm-row, .line");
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
	focusOnTab = false;
	if (!store.open) return;
	const { action, w3cButtonIndex: b } = e.detail;
	if (capture) {
		if (capture.pad && PAD[b] != null) capture.done(PAD[b]);
		else if (!capture.pad && action === "cancel") capture.done(null);
		return;
	}
	// The spotlight keeps the focus in its field: A goes to the chosen result in the manager (§4.5); the d-pad's up and down
	// choose.
	if (store.view === "spotlight" && spot && !store.asks.length && (action === "accept" || b === 12 || b === 13)) {
		if (action === "accept") spot.act(); else spot.move(b === 12 ? -1 : 1);
		return;
	}
	// Use the same combobox navigation as the keyboard, keeping the field focused while choosing.
	const field = document.activeElement;
	if (!store.asks.length && field?.matches(".gs-field input[aria-expanded=true]") && (action === "accept" || b === 12 || b === 13)) {
		const key = action === "accept" ? "Enter" : b === 12 ? "ArrowUp" : "ArrowDown";
		field.dispatchEvent(new KeyboardEvent("keydown", { key, bubbles: true, cancelable: true }));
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

// Typing Mode (DESIGN §11.3): while a text field here has the keys the plugin opens its marker menu, which Typing Mode
// (once its list names it) takes for typing: other mods' hotkeys wait. Sent on a change only; a render that closes the
// page or takes the field away ends it.
const TEXT_FIELD = "textarea, input:not([type]), input[type=text], input[type=search], input[type=number], [contenteditable]:not([contenteditable=false])";
let typingSent = false;
function syncTyping() {
	const on = !!store.open && !!document.activeElement?.matches?.(TEXT_FIELD);
	if (on === typingSent) return;
	typingSent = on;
	send({ t: "typing", on });
}
document.addEventListener("focusin", syncTyping);
document.addEventListener("focusout", () => setTimeout(syncTyping));  // field to field: the next focusin comes first
new MutationObserver(syncTyping).observe(document.getElementById("root"), { childList: true, subtree: true, attributes: true, attributeFilter: ["class"] });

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
	// The first focus held on the tab while its list was on its way (the Displays snapshot): the selected row takes it.
	if (focusOnTab && store.open && document.activeElement?.matches?.(".tab.on")) {
		const row = scope()?.querySelector(".rail-list .item.on");
		if (row) { focusOnTab = false; row.focus(); }
	}
}).observe(mount, { childList: true, subtree: true });
