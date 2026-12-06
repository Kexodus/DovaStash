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
	home: null,
	displays: null,
	sets: null,
	global: null,
	ctx: null,      // what the hotkey found: {kind, cell, ref?, name?, ...}
	open: false,
	view: "card",   // "card" | "manager"
	tab: "containers",
	sel: null,      // the manager's selected ref
	toasts: [],
	asks: [],
	askGone: null,  // the question just answered, drawn while it fades out
	layout: {},     // where the player moved and sized each window kind (PrismaLayout.json, through the plugin)
};
let rerender = () => {};
const layers = [];  // Esc closes the newest first (a picker, an inline confirm, a rename)
let toastId = 0;

function set(patch) {
	Object.assign(store, patch);
	rerender();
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

window.dovaReceive = (json) => {
	let m;
	try {
		m = typeof json === "string" ? JSON.parse(json) : json;
	} catch (e) {
		console.error("dovaReceive: not JSON", e);
		return;
	}
	switch (m.t) {
	case "init": set({ init: m, layout: m.layout && typeof m.layout === "object" ? m.layout : store.layout }); break;
	case "home": set({ home: m.data }); break;
	case "displays": set({ displays: m.data }); break;
	case "sets": set({ sets: m.data }); break;
	case "global": set({ global: m.data }); break;
	case "open":
		layers.length = 0;
		store.promoted = null;
		store.focusPromoted = false;
		store.changeFrom = null;
		store.awaitMaster = null;
		set({ ctx: m.ctx, open: true, view: m.ctx.kind === "manager" || m.ctx.kind === "settings" ? "manager" : "card", sel: m.ctx.ref ?? null,
			tab: m.ctx.kind === "settings" ? "settings" : store.tab === "settings" ? "containers" : store.tab });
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
	if (COLOURS[id]) return COLOURS[id];
	const root = id.split(".")[0];
	return COLOURS[root] ?? "#9c9c9c";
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
		rows.push({ pattern: kids.length ? node.id + ".*" : node.id, id: node.id, name: node.name, count: node.count, depth, group: kids.length > 0, open: kids.length > 0 && !folded, match: !q || self || shown });
		let any = false;
		if (!folded) for (const k of kids) any = visit(k, depth + 1, false) || any;
		if (!(shown || self || any)) { rows.length = at; return false; }
		return true;
	};
	for (const root of tree.roots) visit(root, 0, false);
	return rows;
}

function plural(n, one, many) {
	return `${n} ${n === 1 ? one : many}`;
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
function heldCount(holds) {
	const parts = (holds ?? "").split(", ").filter(Boolean);
	const more = parts.length ? /\s\+(\d+)$/.exec(parts[parts.length - 1]) : null;
	return parts.length + (more ? Number(more[1]) : 0);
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

// The n-th action's key: 1–9, or 1–0 without the digit the Dova Stash hotkey sits on (that key closes the page).
function actionKey(n) {
	if (!n) return undefined;
	const code = typeof DX === "undefined" ? null : DX[store.global?.settings?.input?.hotkey ?? store.init?.hotkey?.code];
	const taken = code?.startsWith("Digit") ? code.slice(5) : null;
	return !taken || taken === "0" ? String(n) : "1234567890".split("").filter((d) => d !== taken)[Number(n) - 1];
}

function Btn({ onClick, kind = "", hotkey: n, disabled, children, expanded, buttonRef, ariaLabel, first }) {
	const hotkey = actionKey(n);
	return html`<button ref=${buttonRef} class=${"btn " + kind} data-key=${hotkey} disabled=${disabled} aria-label=${ariaLabel}
		data-first=${first ? "" : undefined} aria-expanded=${expanded} onClick=${onClick}>
		${hotkey ? html`<kbd class="key" aria-hidden="true">${hotkey}</kbd>` : null}${children}</button>`;
}

function Seg({ label, value, options, onChange, disabled }) {
	const resolved = options.find((x) => x.inherited);
	return html`<div class="seg" role="group" aria-label=${label}>${options.map((o) => html`
		<button key=${o.value} ref=${o.buttonRef} data-first=${o.first ? "" : undefined} class=${value === o.value ? "on" : ""} aria-pressed=${value === o.value} disabled=${disabled || o.disabled}
			onClick=${() => (value !== o.value ? onChange(o.value) : o.onReselect?.())}>${o.label}${value === o.value && resolved && resolved !== o ? html` <span class="muted">· ${resolved.label}</span>` : null}</button>`)}</div>`;
}

function DisplayUse({ on, onChange, label = "Auto-fill" }) {
	return html`<${Toggle} label=${label} on=${on} onChange=${onChange} />`;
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

function Search({ value, onInput, placeholder }) {
	const ref = useRef(null);
	useLayoutEffect(() => ref.current?.focus(), []);
	return html`<input ref=${ref} class="search" value=${value} aria-label=${placeholder} placeholder=${placeholder} onInput=${(e) => onInput(e.target.value)} />`;
}

// The category tree with checks: roots as "<root>.*", children by id, "*" first.
function CategoryPicker({ patterns, onToggle, onClose, everything = true, learnedBy }) {
	const [query, setQuery] = useState("");
	const [open, toggleOne] = useFolds();
	const toggle = foldOne(open, toggleOne);
	useLayer(true, onClose);
	const only = useRef(null);
	const box = useRef(null);
	const all = everything && patterns.includes("*");
	useLayoutEffect(() => { if (all) only.current?.focus(); }, [all]);
	const tree = categoryTree();
	if (!tree) return null;
	if (all) return html`<div class="picker"><div class="options"><button ref=${only} class="opt" role="checkbox" aria-checked=${true} onClick=${() => { setQuery(""); onToggle("*"); }}>
		<span class="box on"></span><span class="name">Everything</span></button></div></div>`;
	const q = query.trim().toLowerCase();
	let rows = categoryRows(tree, query, false, open);
	if (!q) {
		// A chosen group opens to its own categories as "Only" rows, each replacing the group in one step.
		const whole = rows.filter((r) => r.group && patterns.includes(r.pattern));
		const wholeOver = (r) => whole.find((g) => r.id.startsWith(g.id + "."));
		rows = rows.filter((r) => { const w = wholeOver(r); return !w || r.depth === w.depth + 1; })
			.map((r) => { const w = wholeOver(r); return w ? { ...r, group: false, open: false, onlyOf: w.pattern } : whole.includes(r) ? { ...r, whole: true } : r; });
	}
	if (everything && (!q || "everything".includes(q))) rows.push({ pattern: "*", name: "Everything", depth: 0 });
	const hits = q ? rows.filter((r) => r.match !== false) : [];
	if (hits.length === 1 && choiceState(patterns, hits[0].pattern) !== "part") rows = [{ ...hits[0], depth: 0, flat: true }];
	const includes = new Map();
	if (q) rows = rows.filter((r) => {
		if (r.match === false || choiceState(patterns, r.pattern) !== "part") return true;
		const by = rows.find((o) => patterns.includes(o.pattern) && covers(o.pattern, r.pattern));
		if (!by) return true;
		includes.set(by.pattern, [...(includes.get(by.pattern) ?? []), { name: r.name, pattern: r.pattern }]);
		return false;
	});
	// The narrower one in, then the group out: never none in between. Categories saved inside the group on their own stay.
	const narrow = (wide, target) => {
		if (!patterns.includes(target)) onToggle(target);
		onToggle(wide);
		requestAnimationFrame(() => box.current?.querySelector(`.opt[data-pattern="${target}"]`)?.focus());
	};
	const pick = (r) => {
		if (r.whole && !open.has(r.id)) toggle(r.id);
		onToggle(r.pattern);
		requestAnimationFrame(() => box.current?.querySelector(`.opt[data-pattern="${r.pattern}"]`)?.focus());
	};
	const quietDot = (r) => r.pattern === "*" || (!q && r.depth > 0 && colourOf(r.pattern) === colourOf(r.pattern.split(".")[0]));
	// What this container learned per category: a hint at what it already takes.
	const learned = (pattern) => learnedBy ? Object.entries(learnedBy).filter(([id]) => patternMatches(pattern, id)).reduce((n, [, c]) => n + c, 0) : 0;
	return html`<div class="picker" ref=${box}>
		<${Search} value=${query} onInput=${setQuery} placeholder="Category" />
		<div class="options">${rows.map((r) => {
			const state0 = choiceState(patterns, r.pattern);
			// A group whose own categories are chosen (Potions under Alchemy) shows a mark, still choosable as a whole.
			const state = !state0 && r.group && patterns.some((p) => p !== "*" && patternMatches(r.pattern, p.replace(/\.\*$/, ""))) ? "some" : state0;
			if (r.onlyOf) return html`<${TreeRow} key=${"only:" + r.pattern} row=${r}><button class="opt only in-tree" data-only=${r.pattern} onClick=${() => narrow(r.onlyOf, r.pattern)}>
				<span class="box-slot"></span><span class="dot" style=${{ background: quietDot(r) ? "transparent" : colourOf(r.pattern) }}></span><span class="name">Only ${r.name}</span></button><//>`;
			if (r.match === false && state !== "on") return html`<${TreeRow} key=${r.pattern} row=${r} searching=${true} inline=${true}><div class="opt path">${r.name}</div><//>`;
			// Unchecking it here would take the whole group off for a narrower search: it says what it covers instead.
			if (q && r.match === false && state === "on") {
				const l = includes.get(r.pattern) ?? [];
				const boxes = rows.some((o) => o !== r && o.match !== false && !patterns.includes(o.pattern) && choiceState(patterns, o.pattern) !== "part");
				const slot = boxes ? html`<span class="box-slot"></span>` : null;
				if (!l.length) return html`<${TreeRow} key=${r.pattern} row=${r} searching=${true} inline=${true}><div class="opt covered-row">${slot}
					<span class="dot" style=${{ background: colourOf(r.pattern) }}></span><span class="name">${r.name}<span class="muted"> · chosen</span></span></div><//>`;
				// Each covered match is its narrowing, in the search: "Only Daggers · replaces Weapons".
				return l.map((one) => html`<${TreeRow} key=${"only:" + one.pattern} row=${r} searching=${true} inline=${true}><button class="opt" data-only=${one.pattern} onClick=${() => narrow(r.pattern, one.pattern)}>${slot}
					<span class="dot" style=${{ background: colourOf(one.pattern) }}></span><span class="name">Only ${one.name}<span class="muted"> · replaces ${r.name}</span></span></button><//>`);
			}
			if (state === "part") return html`<${TreeRow} key=${r.pattern} row=${r} toggle=${toggle} searching=${!!q} inline=${!!q}><div class="opt covered-row"><span class="box-slot"></span>
				<span class="dot" style=${{ background: quietDot(r) ? "transparent" : colourOf(r.pattern) }}></span><span class="name">${r.name}</span><span class="count">Included</span></div><//>`;
			const l0 = r.pattern === "*" ? 0 : learned(r.pattern);
			const l = l0 && r.group && rows.some((o) => o !== r && o.pattern !== "*" && patternMatches(r.pattern, o.pattern.replace(/\.\*$/, "")) && learned(o.pattern) === l0) ? 0 : l0;
			const onlyRows = q && state === "on" ? (includes.get(r.pattern) ?? []).map((one) => html`<${TreeRow} key=${"only:" + one.pattern} row=${r} searching=${true} inline=${true}><button class="opt" data-only=${one.pattern} onClick=${() => narrow(r.pattern, one.pattern)}><span class="box-slot"></span>
					<span class="dot" style=${{ background: colourOf(one.pattern) }}></span><span class="name">Only ${one.name}<span class="muted"> · replaces ${r.name}</span></span></button><//>`) : [];
			return [html`<${TreeRow} key=${r.pattern} row=${r} toggle=${toggle} searching=${!!q} inline=${r.flat || !!q}><button class="opt" role="checkbox" data-pattern=${r.pattern}
				aria-checked=${state === "part" || state === "some" ? "mixed" : state === "on"} disabled=${state === "part"} onClick=${() => pick(r)}>
				<span class=${"box " + state}></span><span class="dot" style=${{ background: quietDot(r) ? "transparent" : colourOf(r.pattern) }}></span>
				<span class="name">${r.name}</span>${state === "part" ? html`<span class="count">Included</span>` : l ? html`<span class="count">${l} learned</span>` : null}
				</button><//>`, ...onlyRows];
		})}${!rows.length ? html`<div class="picker-empty muted">No matching categories</div>` : null}</div></div>`;
}

// A flat list of patterns (a display's choices).
function ChoicePicker({ patterns, choices, onToggle, onClose }) {
	useLayer(true, onClose);
	const list = useRef(null);
	const shownChoices = choices.filter((c) => !(choiceState(patterns, c.pattern) === "part" && patterns.some((p) => covers(p, c.pattern) && choices.some((o) => o.pattern === p))));
	const dots = new Set(shownChoices.map((c) => colourOf(c.pattern))).size > 1;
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
				<span class="box on"></span>${dots ? html`<span class="dot" style=${{ background: colourOf(c.pattern) }}></span>` : null}<span class="name">${choiceLabel(c)}</span></button>
				${many ? html`<button class="twist" tabIndex="-1" aria-expanded=${shown} aria-label=${`${shown ? "Fold" : "Unfold"} ${choiceLabel(c)}`} onClick=${() => toggleOnly(c.pattern)}><span class="chevron" aria-hidden="true"></span></button>` : null}</div>
				${shown ? narrower.map((o) => html`<div key=${"only:" + o.pattern} class="tree-row" data-depth="1"><button class="opt only" data-only=${o.pattern} onClick=${() => narrow(c.pattern, o.pattern)}>
					<span class="box-slot"></span>${dots ? html`<span class="dot" style=${{ background: colourOf(o.pattern) }}></span>` : null}<span class="name">Only ${choiceLabel(o)}</span></button></div>`) : null}</div>`;
		}
		if (state === "part") return html`<div key=${c.pattern} class="opt covered covered-row"><span class="box-slot"></span>
			${dots ? html`<span class="dot" style=${{ background: colourOf(c.pattern) }}></span>` : null}<span class="name">${choiceLabel(c)}</span><span class="count">Included</span></div>`;
		return html`<div key=${c.pattern} class="choice-group"><div class="tree-row choice-row" data-depth="0"><button class="opt" role="checkbox" data-pattern=${c.pattern} aria-checked=${state === "on"}
			onClick=${() => onToggle(c.pattern)}><span class=${"box " + state}></span>
			${dots ? html`<span class="dot" style=${{ background: colourOf(c.pattern) }}></span>` : null}<span class="name">${choiceLabel(c)}</span></button></div></div>`;
	})}</div></div>`;
}

function Categories({ patterns, choices, onToggle, open, setOpen, disabled, learnedBy, headDone, refocus, none }) {
	const trigger = useRef(null);
	const shown = open && !disabled;
	const close = () => { setOpen(false); if (headDone) refocusCard(refocus); else focusAfterRender(trigger); };
	const chips = useRef(null);
	const removeAt = (pattern, i) => { onToggle(pattern); requestAnimationFrame(() => (chips.current?.querySelectorAll(".chip .x")[i] ?? trigger.current)?.focus()); };
	const Picker = choices ? ChoicePicker : CategoryPicker;
	const full = choices ? choices.length > 0 && choices.every((c) => choiceState(patterns, c.pattern)) : patterns.includes("*");
	const chipDots = !choices || new Set(choices.map((c) => colourOf(c.pattern))).size > 1;
	return html`<div class="category-control">
		${shown && headDone ? null : html`<div class="chips" ref=${chips}>${(shown ? [] : patterns.filter((p) => !patterns.some((q) => covers(q, p)))).map((pattern, i) => {
			const choice = choices?.find((c) => c.pattern === pattern);
		const name = choice ? choiceLabel(choice) : patternName(pattern);
			const content = html`${chipDots && pattern !== "*" ? html`<span class="dot" style=${{ background: colourOf(pattern) }}></span>` : null}${name}`;
			if (!disabled && full && !shown) return html`<span key=${pattern} class="chip split"><button ref=${trigger} class="chip-open" aria-label=${`Change ${name}`} aria-expanded=${false}
				onClick=${() => setOpen(true)}>${content}<span class="chevron" aria-hidden="true"></span></button><button class="x" aria-label=${`Remove ${name} category`} onClick=${() => removeAt(pattern, i)}>×</button></span>`;
			return disabled ? html`<span key=${pattern} class="chip static">${content}</span>`
				: html`<span key=${pattern} class="chip removable">${content}<button class="x" aria-label=${`Remove ${name} category`} onClick=${() => removeAt(pattern, i)}>×</button></span>`;
		})}
		${none && !shown && !patterns.length ? html`<span class="chips-none">${none}</span>` : null}
		${!disabled && (shown || !full) ? html`<${Btn} buttonRef=${trigger} kind="category-trigger" expanded=${shown} onClick=${shown ? close : () => setOpen(true)}>
			${shown ? "Done" : "Add category"}<//>` : null}</div>`}
		${shown ? html`<${Picker} patterns=${patterns} choices=${choices} learnedBy=${learnedBy} onToggle=${onToggle} onClose=${close} />` : null}
	</div>`;
}

function Card({ title, meta, wide, children, foot, nav, titleNode, action }) {
	const hasFoot = foot && (Array.isArray(foot) ? foot.some(Boolean) : true);
	const head = titleNode ?? (title ? html`<h2 class="title">${title}</h2>` : null);
	return html`<section class=${"card" + (wide ? " wide" : "")}>
		${head || meta || action ? html`<header class="card-head"><div class="title-row">${head}
			${meta ? html`<div class="meta">${meta}</div>` : null}${action ?? null}</div></header>` : null}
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
	const parts = [routes ? `routing: ${routes}` : "", row.learned ? `${row.learned} learned` : "",
		row.declined?.length ? plural(row.declined.length, "declined suggestion", "declined suggestions") : ""].filter(Boolean);
	return parts.length ? "Clears " + parts.join(" · ") : "";
}

function lossesOf(row) {
	return [routesText(row.patterns), row.learned ? `${row.learned} learned` : "",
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
	return html`<div class="list change-list" ref=${list}>${(asking ? rows.filter((r) => r.ref === asking) : rows).map((r) => {
		const loses = lossesOf(r);
		const note = r.warning || r.note;
		return asking === r.ref ? html`<div key=${r.ref} class="ask-row"><span class="muted grow">${lossText(r)}${note ? html`<span class="sub-line reason">${note}</span>` : null}</span>
			<${ConfirmActions} label=${`Make ${nameOf(r)} master`} danger=${!!lossText(r)} onYes=${() => take(r)} onCancel=${() => setAsking(null)} /></div>`
			: html`<button key=${r.ref} class="list-row btn" data-ref=${r.ref} onClick=${() => { last.current = r.ref; if (loses.length || note) setAsking(r.ref); else take(r); }}>${loses.length
				? html`<span>${nameOf(r)}</span><span class="muted loss">${lossText(r)}</span>`
				: html`<span class="grow">${nameOf(r)}</span>${r.area && !nameOf(r).includes(r.area) ? html`<span class="muted">${r.area}</span>` : null}`}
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
	const [pending, setPending] = useState(false);  // Sorted chosen on an empty Off container: Off ends with its first category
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
	const [removing, setRemoving] = useState(false);
	const [confirming, setConfirming] = useState(null);  // "clear" or "forget"
	const clearButton = useRef(null);
	const forgetButton = useRef(null);
	const [learnedOpen, setLearnedOpen] = useState(false);
	const [routingOpen, setRoutingOpen] = useState(false);
	const routingButton = useRef(null);
	useLayer(routingOpen && !confirming && !!row.declined?.length, () => { setRoutingOpen(false); focusAfterRender(routingButton); });
	useEffect(() => { if (learnedOpen && !row.learned) setLearnedOpen(false); if (routingOpen && !row.declined?.length) setRoutingOpen(false); });
	const learnedButton = useRef(null);
	useLayer(learnedOpen && !confirming && !!row.learned, () => { setLearnedOpen(false); focusAfterRender(learnedButton); });
	const removeButton = useRef(null);
	const closeRemove = () => { setRemoving(false); focusAfterRender(removeButton); };
	const retrieving = !!(row.master && inManager && store.retrieving);
	useSolo(inManager && (categoriesOpen || renaming || !!ask || removing || !!confirming || retrieving));
	const setRole = (r) => {
		// Master clears the container's categories and what it learned (Controller::MakeMaster): asked only when there is any.
		if (r === "master") { setCategoriesOpen(false); setPending(false); if (loses.length || row.warning || row.note) setAsk("master"); else makeMaster(); return; }
		// A sell chest sells by itself only with timed selling on: asked then; otherwise selling waits for Sell (which asks).
		if (r === "sell") { setCategoriesOpen(false); if (sellHours() === 0) { setAsk(null); act("setSell", { ref, on: true }); } else setAsk("sell"); return; }
		setAsk(null);
		if (r === "off") { setCategoriesOpen(false); setPending(false); act("setIgnored", { ref, on: true }); return; }
		if (role === "off" && !row.patterns.length && !row.forms && !row.learned) { setPending(true); setCategoriesOpen(true); return; }
		// r === "sorted": Off keeps the sell flag underneath, unseen in the snapshot, so it is cleared first.
		if (row.sell || role === "off") act("setSell", { ref, on: false });
		if (role === "off") act("setIgnored", { ref, on: false });
		if (role === null) setCategoriesOpen(true);
	};
	const makeMaster = () => {
		setAsk(null);
		setCategoriesOpen(false);
		if (!inManager) { store.promoted = row.ref; store.focusPromoted = true; }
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
	// A new container's categories come with Sorted (it opens the picker); an unbuilt one shows them only in the manager.
	const showCategories = (role === "sorted" || role === "sell" || ((role === null || pending) && categoriesOpen)) && (!unavailable || inManager);
	// In the manager the master's verbs above are the white fill; Open steps back.
	const openKind = inManager || role === null || role === "off" ? "" : "primary";
	const foot = renaming ? html`
		<${Btn} kind="primary" disabled=${!canSave} onClick=${rename}>Save name<//>
		${renamed ? html`<${Btn} onClick=${() => { closeRename(); act("setLabel", { ref, label: "" }); }}>Restore name<//>` : null}
		<${Btn} onClick=${closeRename}>Cancel<//>` : unavailable && !inManager ? null : html`
		${!unavailable && (inManager || role !== null) ? html`<${Btn} kind=${openKind} hotkey=${key()} onClick=${() => act("browse", { ref }, true)}>Open<//>` : null}
		${inManager || (role !== null && role !== "off") ? html`<${Btn} buttonRef=${renameButton} hotkey=${key()} onClick=${() => { setLabel(row.label); setRenaming(true); }}>Rename<//>` : null}
		${role === "sell" && row.available && home?.sell?.items && (home.sell.byChest ? home.sell.byChest[ref] > 0 : true) ? html`<${Btn} hotkey=${key()} onClick=${() => act("sellNow", { ref })}>${home.sell.byChest?.[ref] > 0 ? (home.sell.byChest[ref] === 1 ? "Sell 1 item" : `Sell ${home.sell.byChest[ref]} items`) : "Sell now"}<//>` : null}
		${inManager && row.patterns.length > 1 && (role === "sorted" || role === "sell") ? html`<${Btn} buttonRef=${clearButton} onClick=${() => setConfirming("clear")}>Clear categories<//>` : null}
		${!row.master && (row.managed || row.learned) && (inManager || role === "off") ? html`<${Btn} buttonRef=${removeButton} hotkey=${key()}
			onClick=${() => (loses.length ? setRemoving(true) : act("remove", { ref }))}>Remove from setup<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="containers" sel=${ref} />`;
	const includeBody = unavailable || row.warning || !row.master || inManager;

	// Choosing categories or a name has the card to itself.
	if (categoriesOpen && showCategories) return html`<${Card} titleNode=${titleNode} action=${html`<${Btn} kind="head-action" onClick=${() => { setCategoriesOpen(false); setPending(false); refocusCard(); }}>${(role === null || pending) && !row.patterns.length ? "Back" : "Done"}<//>`}>
		${row.warning || row.note ? html`<div class="reason">${row.warning || row.note}</div>` : null}
		<${Categories} patterns=${row.patterns} open=${true} setOpen=${(on) => { setCategoriesOpen(on); if (!on) setPending(false); }} learnedBy=${inManager ? row.learnedBy : null} headDone=${true}
			onToggle=${(pattern) => { if (pending) { setPending(false); act("setSell", { ref, on: false }); act("setIgnored", { ref, on: false }); } act("toggleCategory", { ref, pattern }); }} /><//>`;
	if (renaming) return html`<${Card} titleNode=${titleNode} foot=${foot} />`;
	// A question, a removal, Retrieve or a new master has the card to itself.
	const roleSeg = html`<${Seg} label="Container role" value=${role} onChange=${setRole} options=${[
		{ value: "sorted", label: "Sorted", first: role === null }, { value: "master", label: "Master", buttonRef: masterButton },
		{ value: "sell", label: "Sell chest", buttonRef: sellButton }, { value: "off", label: "Off" }]} />`;
	if (ask) return html`<${Card} titleNode=${titleNode}>
		${ask === "master" ? html`<div class="ask-row"><span class="muted grow">${lossText(row)}${row.warning || row.note ? html`<span class=${"reason" + (lossText(row) ? " sub-line" : "")}>${row.warning || row.note}</span>` : null}</span>
			<${ConfirmActions} label=${masterNow && masterNow.ref !== ref ? `Replace ${masterNow.label} as master` : "Make master"} danger=${!!lossText(row)} onYes=${makeMaster} onCancel=${() => { setAsk(null); focusAfterRender(masterButton); }} /></div>`
			: html`<div class="ask-row"><span class="muted grow">${sellHours() ? `Auto-sell after ${sellHours()} h` : "Sells what goes in"}</span><${ConfirmActions} label="Make sell chest" onYes=${() => { setAsk(null); setCategoriesOpen(false); focusAfterRender(sellButton); act("setSell", { ref, on: true }); }}
				onCancel=${() => { setAsk(null); focusAfterRender(sellButton); }} /></div>`}<//>`;
	if (removing) return html`<${Card} titleNode=${titleNode}><div class="ask-row"><span class="muted grow">${lossText(row)}</span>
		<${ConfirmActions} label="Remove from setup" onYes=${() => { setRemoving(false); act("remove", { ref }); }} onCancel=${closeRemove} /></div><//>`;
	if (confirming) {
		const done = () => { const b = confirming === "clear" ? clearButton : forgetButton; setConfirming(null); focusAfterRender(b); };
		return html`<${Card} titleNode=${titleNode}><div class="ask-row"><span class="muted grow">${confirming === "clear" ? routesText(row.patterns) : plural(row.learned, "learned item", "learned items")}</span>
			<${ConfirmActions} label=${confirming === "clear" ? "Clear categories" : "Forget"} onYes=${() => { setConfirming(null); act(confirming === "clear" ? "clearCategories" : "forgetLearned", { ref }); }} onCancel=${done} /></div><//>`;
	}
	// Retrieve open on the master keeps this same tree (a remount would close it again): everything else steps aside.
	const r = !retrieving;
	const changeMaster = row.master && inManager && r && masterCandidates(home, row).length
		? html`<${Btn} kind="head-action change-master" onClick=${() => set({ changingMaster: true })}>Change master<//>` : null;
	return html`<${Card} titleNode=${titleNode} meta=${r && !changeMaster ? meta : ""} foot=${r ? foot : null} nav=${r ? nav : null} action=${changeMaster}>
		${includeBody ? html`
		${unavailable && r ? html`<div class="reason">${row.reason ?? "Out of reach"}</div>` : null}
		${row.master && inManager && !unavailable ? html`<${HomeVerbs} />` : null}
		${row.warning && r ? html`<div class="reason">${row.warning}</div>` : null}
			${row.note && r && !inManager && !unavailable && role !== null && row.note !== row.warning ? html`<div class="reason">${row.note}</div>` : null}
		${!row.master && !unavailable ? roleSeg : null}
		${showCategories && r ? html`<${Categories} patterns=${row.patterns} open=${categoriesOpen} setOpen=${setCategoriesOpen} disabled=${unavailable} learnedBy=${inManager ? row.learnedBy : null}
			onToggle=${(pattern) => act("toggleCategory", { ref, pattern })} />` : null}
		${row.learned && inManager && r ? html`<button ref=${learnedButton} class="btn disclosure" aria-expanded=${learnedOpen} onClick=${() => setLearnedOpen(!learnedOpen)}>
			<span class="grow">Learned</span><span class="muted num">${plural(row.learned, "item", "items")}</span><span class="chevron" aria-hidden="true"></span></button>
			${learnedOpen ? html`<div class="line">${row.learnedText ? html`<span class="grow value wrap muted">${row.learnedText}</span>` : html`<span class="grow"></span>`}
				<${Btn} buttonRef=${forgetButton} onClick=${() => setConfirming("forget")}>Forget<//></div>` : null}` : null}
		${inManager && r && row.forms && !row.declined?.length ? html`<${Line} label="Items"><span class="num">${row.forms}</span><//>` : null}
		${inManager && r && row.declined?.length ? html`<button ref=${routingButton} class="btn disclosure" aria-expanded=${routingOpen} onClick=${() => setRoutingOpen(!routingOpen)}>
			<span class="grow">Routing</span>${routingOpen ? null : html`<span class="muted num">${[row.forms ? plural(row.forms, "item", "items") : "", row.declined?.length ? `${row.declined.length} declined` : ""].filter(Boolean).join(" · ")}</span>`}<span class="chevron" aria-hidden="true"></span></button>` : null}
		${row.forms && inManager && r && routingOpen ? html`<${Line} label="Items"><span class="num">${row.forms}</span><//>` : null}
		${inManager && r && routingOpen && row.declined?.length ? html`<${Line} label="Declined"><div class="chips">${row.declined.map((d) => html`
			<button class="chip" onClick=${() => act("clearDeclined", { ref, category: d.category })}>${d.name}<span class="x">↺</span></button>`)}
			${row.declined.length > 1 ? html`<${Btn} onClick=${() => act("clearDeclined", { ref, category: "" })}>Clear all<//>` : null}</div><//>` : null}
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
		for (let at = id.lastIndexOf("."); at > 0; at = id.lastIndexOf(".", at - 1)) if (listedIds.has(id.slice(0, at)) && colourOf(id.slice(0, at) + ".*") === colourOf(pattern)) return true;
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
		return html`<div class="retrieve"><div class="ask-row retrieve-ask"><${ConfirmActions} label=${`Take ${askRow.count} · ${askRow.name}`} danger=${false}
			onYes=${() => act("op", { op: "Retrieve", pattern: askRow.pattern }, true)} onCancel=${cancel} /></div></div>`;
	}
	return html`<div class="retrieve">
		${html`<button ref=${trigger} class="btn disclosure" data-key=${open ? undefined : actionKey(hotkey)} aria-expanded=${open} onClick=${toggle}>
			${hotkey && !open ? html`<kbd class="key" aria-hidden="true">${actionKey(hotkey)}</kbd>` : null}<span class="grow">Retrieve</span>${open ? null : html`<span class="muted num">${home.total}</span>`}<span class="chevron" aria-hidden="true"></span></button>`}
		${open ? html`<div class="picker">${searchable ? html`<${Search} value=${query} onInput=${setQuery} placeholder="Category" />` : null}
			<div class="options" ref=${options}>${rows.map((row) => {
			const { pattern, name, count } = row;
			if (row.match === false) return html`<div key=${row.key} class="retrieve-option"><${TreeRow} row=${row} searching=${true} inline=${true}><div class="opt path">${name}</div><//></div>`;
			if (row.group) return html`<div key=${row.key} class="retrieve-option"><${TreeRow} row=${row} inline=${true}>
				<button class="opt fold-opt" data-fold="" aria-expanded=${row.open} onClick=${() => openOne(row.id)}><span class="twist" aria-hidden="true"><span class="chevron"></span></span>
				<span class="dot" style=${{ background: colourOf(pattern) }}></span>
				<span class="name">${name}</span>${row.open ? null : html`<span class="count num muted">${count}</span>`}</button><//></div>`;
			const retrieve = () => act("op", { op: "Retrieve", pattern }, true);
			return html`<div key=${row.key} class="retrieve-option">
				<${TreeRow} row=${row} toggle=${toggleFold} searching=${searching} inline=${row.flat || searching}><button data-row=${row.key} class="opt" onClick=${() => count > 50 ? setAsking(row.key) : retrieve()}>
					<span class="dot" style=${{ background: pattern === "*" || (!searching && row.depth > 0 && colourOf(pattern) === colourOf(pattern.split(".")[0])) || (searching && parentShown(pattern)) ? "transparent" : colourOf(pattern) }}></span>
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

function HomeVerbs({ keys = {} }) {
	const home = store.home;
	const open = !!store.retrieving;
	return html`${open ? null : html`<div class="verbs home-verbs">
			<${Btn} kind="big primary" hotkey=${keys.deposit} onClick=${() => act("op", { op: "Deposit" }, true)}>Deposit<//>
			<${Btn} kind="big framed" hotkey=${keys.sort} onClick=${() => act("op", { op: "SortAll" }, true)}>Sort all<//>
			${restocks(home) ? html`<${Btn} kind="big framed" hotkey=${keys.restock} onClick=${() => act("op", { op: "Restock" }, true)}>Restock<//>` : null}
		</div>`}
		<${RetrieveRow} hotkey=${keys.retrieve} />
		${open ? null : html`<${SellBlock} sell=${home.sell} quiet=${true} hotkey=${keys.sell} buyBackKey=${keys.buyBack} />`}`;
}

// The home card's number keys, in reading order over what shows.
function homeKeys(home, master) {
	const next = keyCounter(false);
	const keys = { deposit: next(), sort: next() };
	if (restocks(home)) keys.restock = next();
	if (categoryTree() && home.total) keys.retrieve = next();
	if (home.sell?.reachable && home.sell.items > 0) keys.sell = next();
	if (home.sell?.buyBack) keys.buyBack = next();
	if (master?.available) keys.open = next();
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
	const foot = store.retrieving ? null : html`
		${master?.available ? html`<${Btn} kind="framed" hotkey=${keys.open} onClick=${() => act("browse", { ref: master.ref }, true)}>Open ${master.label}<//>` : null}`;
	const nav = store.retrieving ? null : html`<${ManageHome} tab="containers" sel=${master?.ref ?? null} />`;
	const changeBack = !store.retrieving && master && store.promoted === master.ref && masterCandidates(home, master).length
		? html`<${Btn} kind="head-action" buttonRef=${(el) => { if (el && store.focusPromoted) { store.focusPromoted = false; el.focus(); } }}
			onClick=${() => { store.changeFrom = "card"; set({ view: "manager", tab: "containers", sel: master.ref, changingMaster: true }); }}>Change master<//>` : null;
	return html`<${Card} title=${home.name} meta=${store.retrieving ? "" : meta} foot=${foot} nav=${nav} action=${changeBack}>
		${master && !master.available && !store.retrieving ? html`<div class="reason">${master.label}: ${master.reason ?? "out of reach"}</div>` : null}
		<${HomeVerbs} keys=${keys} />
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

// The display as the Displays model has it (fresh after every action), else as the hotkey found it.
function displayOf(ctx) {
	const row = store.displays?.cell === cellId() ? store.displays.rows.find((r) => r.ref === ctx.ref) : null;
	const choices = (row?.fit && store.displays?.choices?.[row.fit]) ?? ctx.choices ?? [];
	return {
		ref: ctx.ref, name: ctx.label ?? row?.name ?? ctx.name, kindName: row?.kindName ?? "", area: row?.area ?? "", kind: row?.kind ?? ctx.displayKind,
		used: row ? row.used : (ctx.used ?? ctx.picker), full: row ? row.full : ctx.full, holds: row?.holds ?? "",
		available: row?.available ?? true, madeFor: row?.madeFor ?? [], here: row?.here ?? true, loaded: row?.loaded ?? true,
		ignored: !!row?.ignored, takes: row?.takes ?? "", empty: row ? !!row.empty : false,
		categories: row ? row.categories : ctx.categories ?? [], choices,
		set: row?.set, setName: row?.setName ?? ctx.set, only: row?.only, hasSet: row ? !!row.set : ctx.hasSet,
		outfit: row ? (row.only && !row.set ? 1 : 0) : ctx.outfit, wearing: row ? !row.empty : ctx.wearing,
	};
}

// Why Fill now can't run (null when it can): the home's fill mode leaves this kind out, it is in another area, or unbuilt.
function fillWhy(d) {
	return fillBlocked(d) ?? dressWhy(d);
}

// Why the home's fill mode leaves this display out, or null.
function fillBlocked(d) {
	const ds = store.displays;
	const mode = ds ? (ds.homeFill ?? ds.globalFill) : 2;
	if (mode === 0) return "Home auto-fill off";
	if (mode === 1 && d.kind !== "item" && d.kind !== "case") return "Auto-fill for plaques and cases only";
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
	useSolo(inManager && (picker || holdsOpen));
	const ref = d.ref;
	const why = d.used && !d.full ? fillWhy(d) : null;
	const canTake = d.available && d.full && d.kind === "item";
	// From the hotkey a plaque's one item rides on its verb ("Take down Golden Claw") instead of a Holds line.
	const takeName = !inManager && canTake && d.holds && !d.holds.includes(", ") ? d.holds : "";
	const canFill = d.used && !d.full && !why;
	const holdsButton = useRef(null);
	const held = heldCount(d.holds);
	const holdsShown = !!d.holds && !d.empty && !takeName && (inManager || d.used || canTake) && d.kind === "bookshelf" && held >= 3 && !picker;
	useLayer(holdsOpen && holdsShown, () => { setHoldsOpen(false); focusAfterRender(holdsButton); });
	useEffect(() => { if (holdsOpen && !holdsShown) setHoldsOpen(false); });
	const moreHeld = Number(/\s\+(\d+)$/.exec(d.holds ?? "")?.[1] ?? 0);
	const placeName = !inManager && canFill && d.kind === "item" && d.madeFor.length === 1 ? d.madeFor[0] : "";
	const foot = html`
		${canFill ? html`<${Btn} kind="primary wrap" hotkey=${inManager ? undefined : "1"} onClick=${() => act("fillDisplay", { ref })}>${placeName ? `Place ${placeName}` : "Fill now"}<//>` : null}
		${canTake ? html`<${Btn} kind="primary wrap" hotkey=${inManager ? undefined : "1"}
			onClick=${() => act("takeDown", { ref }, !inManager)}>${takeName ? `Take down ${takeName}` : "Take down"}<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="displays" sel=${ref} />`;
	// "Weapon Rack" says Rack already: the kind shows only when the name doesn't.
	const kind = d.kindName && !d.name.toLowerCase().includes(d.kindName.toLowerCase()) ? d.kindName : "";
	if (picker && d.used && d.choices.length) return html`<${Card} title=${d.name} action=${html`<${Btn} kind="head-action" onClick=${() => { setPicker(false); refocusCard(); }}>Done<//>`}><${Categories} patterns=${d.categories} choices=${d.choices} open=${true} setOpen=${setPicker} headDone=${true}
		onToggle=${(pattern) => act("toggleDisplayCategory", { ref, pattern })} /><//>`;
	if (holdsOpen && holdsShown) return html`<${Card} title=${d.name} action=${html`<${Btn} kind="head-action" onClick=${() => { setHoldsOpen(false); focusAfterRender(holdsButton); }}>Back<//>`}>
		<div class="line"><span class="grow fold-title">Holds</span><span class="muted num">${moreHeld ? `${held - moreHeld} of ${held} titles` : plural(held, "title", "titles")}</span></div>
		<div class="value wrap wears-list">${d.holds.replace(/\s\+\d+$/, "")}</div><//>`;
	if (!inManager && dressWhy(d)) return html`<${Card} title=${d.name} meta=${[kind, areaMeta(d)].filter(Boolean).join(" · ")} nav=${nav}>
		<div class="reason">${dressWhy(d)}</div><//>`;
	const left = inManager ? null : fillBlocked(d);
	const note = inManager ? (d.used && !d.full ? dressWhy(d) : null) ?? (ctx.barHidden ? fillBlocked(d) : null) : why;
	return html`<${Card} title=${d.name} meta=${[kind, areaMeta(d)].filter(Boolean).join(" · ")} foot=${foot} nav=${nav}>
		${!d.available ? html`<div class="reason">${dressWhy(d) ?? "Not built yet"}</div>` : note || left ? html`<div class="muted note">${note || left}</div>` : null}
		${left ? null : html`<${DisplayUse} label=${inManager && fillBlocked(d) ? "Include when enabled" : "Auto-fill"} on=${d.used} onChange=${(on) => { if (!on) setPicker(false); act("setDisplayUsed", { ref, on }); }} />`}
		${d.used && d.choices.length && !left ? html`<${Categories} patterns=${d.categories} choices=${d.choices} open=${picker} setOpen=${setPicker} none=${ANY_KIND[d.kind]}
			onToggle=${(pattern) => act("toggleDisplayCategory", { ref, pattern })} />` : null}
		${!left && !placeName && d.kind === "item" && (d.used || inManager) && d.madeFor.length && !d.madeFor.includes(d.holds) ? html`<${Line} label="Made for"><span class="value wrap">${d.madeFor.join(", ")}</span><//>` : null}
		${!left && d.used && d.takes && !d.choices.length && !(d.kind === "item" && d.madeFor.length) ? html`<${Line} label="Takes"><span class="value wrap">${d.takes}</span><//>` : null}
		${d.holds && !d.empty && !takeName && (inManager || d.used || canTake) ? (holdsShown ? html`<button ref=${holdsButton} class="btn disclosure setting" aria-expanded=${false} onClick=${() => { setHoldsOpen(true); headBack(); }}>
			<span class="grow">Holds</span><span class="muted num">${ctx.match || plural(held, "title", "titles")}</span><span class="chevron" aria-hidden="true"></span></button>`
			: html`<${Line} label="Holds"><span class="value wrap">${d.holds}</span><//>`) : null}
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
		<${Toggle} label="Include unowned sets" on=${all} onChange=${(on) => { setEvery(on); send({ t: "refresh", what: "sets", all: on }); }} />`;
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
	const setMode = (m) => {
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
	const [wearsOpen, setWearsOpen] = useState(false);
	useSolo(inManager && (picker || cats || outfitAsk || wearsOpen));
	const outfitSeg = useRef(null);
	const [catAsk, setCatAsk] = useState(null);
	const useSet = (id) => { setSetAsk(null); setPicker(false); focusAfterRender(setSeg); act("chooseSet", { ref, set: id }); };
	const chooseSet = (id) => { if (id === d.set) { closeSet(); return; } if (setLoses) setSetAsk(id); else useSet(id); };
	const cancelSet = () => { const id = setAsk; setSetAsk(null); requestAnimationFrame(() => document.querySelector(`.picker .opt[data-set="${CSS.escape(id)}"]`)?.focus()); };
	const why = dressWhy(d);
	const key = keyCounter(inManager);
	const worn = (d.holds ?? "").split(", ").filter(Boolean);
	const wornMore = Number(/\s\+(\d+)$/.exec(d.holds ?? "")?.[1] ?? 0);
	const wearsButton = useRef(null);
	const wearsAt = d.used || inManager;
	const wearsShown = wearsAt && !!d.holds && d.wearing && !picker && !cats && worn.length >= 3;
	useLayer(wearsOpen && wearsShown, () => { setWearsOpen(false); focusAfterRender(wearsButton); });
	useEffect(() => { if (wearsOpen && !wearsShown) setWearsOpen(false); });
	const sameOutfit = d.only && !d.hasSet && d.madeFor.length === worn.length && d.madeFor.every((p) => worn.includes(p));
	const [savedOpen, setSavedOpen] = useState(false);
	const savedButton = useRef(null);
	const savedShown = d.used && !picker && !cats && mode === "outfit" && !sameOutfit && d.only && !d.hasSet && d.madeFor.length >= 3;
	useLayer(savedOpen && savedShown, () => { setSavedOpen(false); focusAfterRender(savedButton); });
	useEffect(() => { if (savedOpen && !savedShown) setSavedOpen(false); });
	const canRemember = d.used && d.available && d.wearing && !why && mode === "outfit" && !sameOutfit;
	const remember = html`<${Btn} onClick=${() => act("rememberOutfit", { ref })}>Remember outfit<//>`;
	const saved = d.only && !d.hasSet ? d.madeFor : [];
	const foot = picker ? null : html`
		${d.used && !why ? html`<${Btn} kind="primary" hotkey=${key()} onClick=${() => act("redress", { ref })}>Redress<//>` : null}
		${!why ? html`<${Btn} kind=${d.used ? "" : "primary"} hotkey=${key()} onClick=${() => act("dressByHand", { ref }, true)}>Dress by hand<//>` : null}
		${d.available && d.used && d.wearing && !why ? html`<${Btn} hotkey=${key()} onClick=${() => act("stashArmor", { ref })}>Stash armor<//>` : null}`;
	const nav = inManager ? null : html`<${ManageHome} tab="displays" sel=${ref} />`;
	if (!inManager && why) return html`<${Card} title=${d.name} meta=${areaMeta(d)} nav=${nav} wide=${true}><div class="reason">${why}</div><//>`;
	if (picker) return html`<${Card} title=${d.name} wide=${true} action=${setAsk ? null : html`<${Btn} kind="head-action" onClick=${closeSet}>Back<//>`}>
		${setAsk ? html`<div class="ask-row"><span class="muted grow">${setLoses}</span><${ConfirmActions} label=${`Use ${(store.sets?.sets ?? []).find((s) => s.id === setAsk)?.name ?? "this set"}`}
			onYes=${() => useSet(setAsk)} onCancel=${cancelSet} /></div>` : null}
		<div class="set-picker-body" hidden=${!!setAsk}><${SetPicker} current=${d.set} currentName=${d.setName} onChoose=${chooseSet} onClose=${closeSet} /></div><//>`;
	// From Set or Outfit, By category applies with the first category picked (All Armor is any armor); Esc changes nothing.
	if (outfitAsk) return html`<${Card} title=${d.name} wide=${true}><div class="ask-row"><span class="muted grow">${routingLoss || setLoss}</span>
		<${ConfirmActions} label="Use outfit" onYes=${() => { setOutfitAsk(false); focusAfterRender(outfitSeg); act("rememberOutfit", { ref }); }}
			onCancel=${() => { setOutfitAsk(false); focusAfterRender(outfitSeg); }} /></div><//>`;
	if (cats && d.choices.length) {
		const pickCat = (pattern) => { setCatAsk(null); setPendingAuto(false); act("toggleDisplayCategory", { ref, pattern });
			requestAnimationFrame(() => document.querySelector(`.picker .opt[data-pattern="${pattern}"]`)?.focus()); };
		const cancelCat = () => { const p = catAsk; setCatAsk(null); requestAnimationFrame(() => document.querySelector(`.picker .opt[data-pattern="${p}"]`)?.focus()); };
		return html`<${Card} title=${d.name} wide=${true} action=${catAsk ? null : html`<${Btn} kind="head-action" onClick=${() => { setCats(false); refocusCard(pendingAuto ? '[aria-label="Dressing mode"] button' : undefined); }}>${pendingAuto ? "Back" : "Done"}<//>`}>
		${catAsk ? html`<div class="ask-row"><span class="muted grow">${mode === "set" ? setLoss : outfitLoss}</span><${ConfirmActions} label=${`Use ${choiceLabel(d.choices.find((x) => x.pattern === catAsk) ?? { pattern: catAsk, label: patternName(catAsk) })}`}
			onYes=${() => pickCat(catAsk)} onCancel=${cancelCat} /></div>` : null}
		<div hidden=${!!catAsk}><${Categories} patterns=${d.categories} choices=${d.choices} open=${true} setOpen=${setCats} headDone=${true} refocus=${pendingAuto ? '[aria-label="Dressing mode"] button' : undefined}
		onToggle=${(pattern) => { if (pendingAuto && ((mode === "outfit" && outfitLoss) || (mode === "set" && setLoss))) setCatAsk(pattern); else pickCat(pattern); }} /></div><//>`;
	}
	if (wearsOpen && wearsShown) return html`<${Card} title=${d.name} action=${html`<${Btn} kind="head-action" onClick=${() => { setWearsOpen(false); focusAfterRender(wearsButton); }}>Back<//>`}>
		<div class="line"><span class="grow fold-title">Wears</span><span class="muted num">${wornMore ? `${heldCount(d.holds) - wornMore} of ${heldCount(d.holds)} pieces` : `${heldCount(d.holds)} pieces`}</span></div>
		<div class="value wrap wears-list">${d.holds.replace(/\s\+\d+$/, "")}</div><//>`;
	const left = inManager ? null : fillBlocked(d);
	return html`<${Card} title=${d.name} meta=${areaMeta(d)} foot=${foot} nav=${nav} wide=${true}>
		${why || left || (inManager && ctx.barHidden && fillBlocked(d)) ? html`<div class="muted note">${why || left || fillBlocked(d)}</div>` : null}
		${left ? null : html`<${DisplayUse} label=${inManager && fillBlocked(d) ? "Include when enabled" : "Auto-fill"} on=${d.used} onChange=${(on) => { if (!on) { setPicker(false); setCats(false); } act("setDisplayUsed", { ref, on }); }} />`}
		${d.used ? html`
			<${Seg} label="Dressing mode" value=${mode} onChange=${setMode} options=${[{ value: "auto", label: "By category" },
				{ value: "set", label: mode === "set" && d.setName ? html`${d.setName}<span class="chevron" aria-hidden="true"></span>` : "Set", buttonRef: setSeg,
					onReselect: () => { opener.current = setSeg; setPicker(true); } },
				...(d.available && d.wearing) || mode === "outfit" ? [{ value: "outfit", label: "Outfit", buttonRef: outfitSeg }] : []]} />
			${mode === "outfit" && !sameOutfit ? (saved.length >= 3 ? html`<button ref=${savedButton} class="btn disclosure" aria-expanded=${savedOpen} onClick=${() => setSavedOpen(!savedOpen)}>
				<span class="grow">Saved outfit</span>${savedOpen ? null : html`<span class="muted num">${saved.length} pieces</span>`}<span class="chevron" aria-hidden="true"></span></button>
				${savedOpen ? html`<div class="value wrap wears-list">${saved.join(", ")}</div>` : null}`
				: html`<div class="line"><span class="grow">Saved outfit</span><span class=${"value wrap" + (saved.length ? "" : " muted")}>${saved.length ? saved.join(", ") : "None"}</span></div>`) : null}
			${mode === "auto" && !picker && d.choices.length ? html`<${Categories} patterns=${d.categories} choices=${d.choices} open=${cats} setOpen=${setCats} none=${ANY_KIND[d.kind]}
				onToggle=${(pattern) => act("toggleDisplayCategory", { ref, pattern })} />` : null}` : null}
		${wearsShown ? html`<button ref=${wearsButton} class="btn disclosure setting" aria-expanded=${false} onClick=${() => { setWearsOpen(true); headBack(); }}>
			<span class="grow">Wears</span><span class="muted num">${ctx.match || `${heldCount(d.holds)} pieces`}</span><span class="chevron" aria-hidden="true"></span></button>
			${canRemember ? html`<div class="save-row">${remember}</div>` : null}` : null}
		${wearsAt && d.holds && d.wearing && !picker && worn.length < 3 ? html`<div class="line"><span class="label">Wears</span><span class="grow value wrap">${d.holds}</span>
			${canRemember ? remember : null}</div>` : null}
	<//>`;
}

// ---- Manager -------------------------------------------------------------------------------------------------

function Rail({ groups, sel, onSelect, filter, setFilter, placeholder, empty }) {
	const marks = groups.some((g) => g.items.some((it) => it.dots?.length));
	return html`<div class="rail"><div class="rail-search"><input class="search" value=${filter} aria-label=${placeholder}
		placeholder=${placeholder} onInput=${(e) => setFilter(e.target.value)} /></div>
		<div class="rail-list">${groups.map((g) => html`<div key=${g.name}>
			${g.name && !g.items.every((it) => it.name.toLowerCase().includes(g.name.toLowerCase())) ? html`<div class="group"><span>${g.name}</span></div>` : null}
			${g.items.map((it) => html`<button key=${it.ref} class=${"item" + (sel === it.ref ? " on" : "") + (it.match && it.sub && (sel !== it.ref || it.keepSub) ? " match" : "")} aria-current=${sel === it.ref}
				onClick=${() => onSelect(it.ref)}><span class="name">${it.name}${it.aimed && sel !== it.ref ? html`<span class="aimed"> · looking at</span>` : null}</span>
				${it.sub && (sel !== it.ref || it.keepSub) ? html`<span class=${"sub" + (it.warn ? " warn" : "")}>${sel === it.ref && it.selSub ? it.selSub : it.sub}</span>` : null}
				${marks ? html`<span class="mark">${(sel === it.ref ? [] : it.dots ?? []).map((p) => html`<span key=${p} class="dot" style=${{ background: colourOf(p) }}></span>`)}</span>` : null}</button>`)}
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
	const [filter, setFilter] = useState("");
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
		groups.get(area).push({ ref: row.ref, name: row.label, warn, aimed: row.ref === aimed, match: !!via && row.available, selSub: via && (role === "off" || role === "sell") ? via.text : "", keepSub: !!via && row.available && (role === "off" || !via.direct), dots: !via && row.available && (role === "sorted" || role === "sell") && !row.patterns.includes("*") ? row.patterns.filter((p) => !row.patterns.some((o) => covers(o, p))).slice(0, 3) : [],
			sub: !row.available ? row.reason
				: role === "master" ? "Master" : role === "off" ? (via ? `Off · ${via.text}` : "Off") : role === "sell" ? (via ? `Sell · ${via.text}` : row.patterns.includes("*") ? "Sell · Everything" : "Sell") : role === null ? "Not set up" : via ? via.text : row.patterns.includes("*") ? "Everything" : row.patterns.length ? "" : (row.learned ? `${row.learned} learned` : "") });
	}
	const sel = stableSelection(shown, track, groups, filter, (ref) => home.containers.some((r) => r.ref === ref));
	const row = home.containers.find((r) => r.ref === sel);
	const master = home.containers[home.masterRow];
	if (changing && master) return html`<div class="manager-main"><div class="detail change-master-pane"><${Card} title=${store.confirming ? null : `Replace ${master.label} as master`}
		action=${store.confirming ? null : html`<${Btn} kind="head-action" onClick=${closeChange}>Back<//>`}><${ChangeMaster} current=${master} onDone=${() => set({ changingMaster: false })} /><//></div></div>`;
	return html`<div class="manager-main">
		${store.detailSolo ? null : html`<${Rail} groups=${[...groups].map(([name, items]) => ({ name: groups.size > 1 ? name : "", items }))} sel=${sel}
			onSelect=${(ref) => { shown.current = ref; set({ sel: ref }); }} filter=${filter} setFilter=${setFilter} placeholder="Container or category" empty=${q ? "No matching containers" : ""} />`}
		<div class=${"detail" + (store.detailSolo ? " solo" : "")}>${row ? html`<${ContainerCard} key=${row.ref} row=${row} inManager=${true}
				railArea=${groups.size > 1 && (groups.get(row.area || home.hereArea || "") ?? []).some((it) => it.ref === row.ref) ? row.area : null} />`
			: q ? null : html`<div class="empty">No containers</div>`}</div></div>`;
}

const FILL_HERE = [{ value: "settings", label: "Default" }, { value: 0, label: "Off" }, { value: 1, label: "Plaques & cases" }, { value: 2, label: "All" }];
const SHOW = [{ value: "all", label: "All" }, { value: "used", label: "Used" }, { value: "unused", label: "Unused" }, { value: "problem", label: "Can't fill" }];

function displayStatus(row, q) {
	if (row.ignored) return "Ignored";
	if (!row.used) return "Unused";
	if (!row.available) return "Not built";
	if (!row.loaded) return "Elsewhere";
	// What it holds shows here only when it is what the filter found.
	return heldMatch(row, q);
}

// The held pieces a search found: the one piece's name, or how many.
function heldMatch(row, q) {
	if (!q || !row?.holds) return "";
	const hits = row.holds.split(", ").filter((p) => p.toLowerCase().includes(q));
	return hits.length === 1 ? (hits[0].toLowerCase() === q ? "" : hits[0]) : hits.length ? `${hits.length} matches` : "";
}

function UseAll({ kind }) {
	const n = kind.unlisted.length;
	return html`<${Btn} kind="framed" onClick=${() => act("useDisplays", { refs: kind.unlisted })}>${n === 1 ? `Use 1 more ${(kind.name ?? "").toLowerCase()}` : `Use ${n} more ${kind.plural}`}<//>`;
}

function DisplaysTab() {
	const displays = store.displays;
	const [filter, setFilter] = useState("");
	const [show, setShow] = useState("all");
	const shown = useRef(null);
	const track = useRef({ filter: `${filter}|${show}`, sel: store.sel });
	const [options, setOptions] = useState(false);
	const optionsButton = useRef(null);
	const closeOptions = () => { setOptions(false); set({ detailSolo: false }); focusAfterRender(optionsButton); };
	useLayer(options, closeOptions);
	useSolo(options);
	// No snapshot yet: the plugin is building it (a moment), so the tab waits blank rather than say there are none.
	if (!displays) return html`<div class="manager-main"><div class="detail"></div></div>`;
	const rescan = html`<${Btn} onClick=${() => send({ t: "refresh", what: "displays", rescan: true })}>Look again<//>`;
	if (!displays.rows.length) return html`<div class="manager-main"><div class="detail"><div class="empty">No displays</div>${rescan}</div></div>`;
	const q = filter.trim().toLowerCase();
	const blocked = (row) => !!dressWhy({ ...row, here: row.here ?? true, loaded: row.loaded ?? true, available: row.available ?? true });
	const named = new Map();
	for (const row of displays.rows) named.set(row.name, [...(named.get(row.name) ?? []), row]);
	const nameOf = (row) => {
		const same = named.get(row.name);
		if (same.length < 2) return row.name;
		if (row.area && same.filter((r) => r.area === row.area).length === 1) return `${row.name} · ${row.area}`;
		return `${row.name} ${same.indexOf(row) + 1}`;
	};
	const textHit = (row) => !q || [nameOf(row), row.holds, row.kindName, row.area ?? "", row.categoriesText ?? "", ...(row.madeFor ?? [])].some((term) => (term ?? "").toLowerCase().includes(q));
	const matched = displays.rows.filter(textHit);
	const counts = { all: matched.length, used: matched.filter((row) => row.used).length, unused: matched.filter((row) => !row.used).length,
		problem: matched.filter((row) => row.used && !row.full && blocked(row)).length };
	const showOptions = SHOW.filter((o) => o.value === "all" || o.value === show || (counts[o.value] > 0 && counts[o.value] < counts.all));
	const showNow = show;
	const keep = (row) => showNow === "all" || (showNow === "used" ? row.used : showNow === "unused" ? !row.used : row.used && !row.full && blocked(row));
	const groups = new Map();
	// Two displays of one name tell themselves apart by area, then by number (nameOf, above).
	for (const row of matched) {
		if (!keep(row)) continue;
		const g = row.kindName || "Other";
		if (!groups.has(g)) groups.set(g, []);
		groups.get(g).push({ ref: row.ref, name: nameOf(row), warn: row.used && !row.available, aimed: displays.rows[displays.aimedRow]?.ref === row.ref, sub: displayStatus(row, q) });
	}
	const sel = stableSelection(shown, track, groups, `${filter}|${showNow}`, (ref) => displays.rows.some((r) => r.ref === ref));
	const row = displays.rows.find((r) => r.ref === sel);
	const ctx = row ? { ref: row.ref, name: nameOf(row), label: nameOf(row), used: row.used, full: row.full, categories: row.categories, displayKind: row.kind, match: heldMatch(row, q), barHidden: !!q } : null;
	const fill = displays.homeFill ?? "settings";
	const editable = displays.enabled && !displays.broken;
	const fillOptions = FILL_HERE.map((o) => ({ ...o, inherited: fill === "settings" && o.value === displays.globalFill }));
	const resolved = FILL_HERE.find((o) => o.value === (fill === "settings" ? displays.globalFill : fill))?.label ?? "";
	const mode = fill === "settings" ? displays.globalFill : fill;
	// DisplayFillTakes: All every kind, Plaques & cases item plaques and cases, Off none.
	const fills = displays.kinds.filter((k) => k.unlisted.length && (mode === 2 || (mode === 1 && (k.kind === "item" || k.kind === "case"))));
	const fillSummary = fill === "settings" ? `Default · ${resolved}` : resolved;
	return html`<div class="displays-tab">
		${editable && (options || (!store.detailSolo && !q)) ? html`<div class="display-bar">${options ? html`<div class="line fill-head"><span class="grow fold-title">Fill here</span>
			<${Btn} onClick=${closeOptions}>Back<//></div>` : html`<button ref=${optionsButton} class="btn disclosure setting" aria-expanded=${false} onClick=${() => setOptions(true)}>
			<span class="grow">Fill here</span><span class="muted num">${fillSummary}</span><span class="chevron" aria-hidden="true"></span></button>`}
			${options ? html`<div class="display-options">
			<${Seg} label="Fill displays here" value=${fill} options=${fillOptions} onChange=${(v) => act("setFillDisplays", { fill: v === "settings" ? null : v })} />
			${fills.map((k) => html`<${UseAll} key=${k.kind} kind=${k} />`)}
			${rescan}</div>` : null}</div>` : null}
		${options ? null : html`<div class="manager-main">
		${store.detailSolo ? null : html`<div class="rail"><div class="rail-search"><input class="search" value=${filter} aria-label="Display or item"
			placeholder="Display or item" onInput=${(e) => setFilter(e.target.value)} />
			${showOptions.length > 1 ? html`<${Seg} label="Show" value=${showNow} options=${showOptions} onChange=${setShow} />` : null}</div>
			<div class="rail-list">${[...groups].map(([name, items]) => html`<div key=${name}>
				${!items.every((it) => it.name.toLowerCase().includes(name.toLowerCase())) ? html`<div class="group"><span>${name}</span></div>` : null}
				${items.map((it) => html`<button key=${it.ref} class=${"item" + (sel === it.ref ? " on" : "")} aria-current=${sel === it.ref}
					onClick=${() => { shown.current = it.ref; set({ sel: it.ref }); }}><span class="name">${it.name}${it.aimed && sel !== it.ref ? html`<span class="aimed"> · looking at</span>` : null}</span>
					${it.sub && sel !== it.ref && !(showNow === "unused" && it.sub === "Unused") ? html`<span class=${"sub" + (it.warn ? " warn" : "")}>${it.sub}</span>` : null}</button>`)}</div>`)}
				${!groups.size ? html`<div class="rail-empty"><div class="empty">No matching displays</div>
					<${Btn} onClick=${() => { setFilter(""); setShow("all"); }}>Clear<//></div>` : null}</div></div>`}
		<div class=${"detail" + (store.detailSolo ? " solo" : "")}>
			${displays.broken ? html`<div class="reason err">Setup file broken · the Home tab can restore or reset it</div>` : null}
			${ctx && editable ? (row.mannequin ? html`<${MannequinCard} key=${row.ref} ctx=${ctx} inManager=${true} />` : html`<${DisplayCard} key=${row.ref} ctx=${ctx} inManager=${true} />`) : null}
		</div></div>`}</div>`;
}

function LearnedTab() {
	const home = store.home;
	const [filter, setFilter] = useState("");
	const q = filter.trim().toLowerCase();
	const rows = home.learned.filter((l) => !q || l.name.toLowerCase().includes(q) || l.containerLabel.toLowerCase().includes(q));
	const unused = home.learned.filter((l) => l.unused).length;
	const [asking, setAsking] = useState(false);
	const forgetButton = useRef(null);
	useSolo(asking);
	if (asking) return html`<div class="manager-main"><div class="detail"><div class="ask-row"><span class="muted grow">${plural(unused, "unused learned item", "unused learned items")}</span>
		<${ConfirmActions} label="Forget unused" onYes=${() => { setAsking(false); act("forgetStale", {}); }} onCancel=${() => { setAsking(false); focusAfterRender(forgetButton); }} /></div></div></div>`;
	return html`<div class="manager-main"><div class="detail">
		<div class="line learned-search"><input class="field grow" value=${filter} aria-label="Item or container" placeholder="Item or container" onInput=${(e) => setFilter(e.target.value)} />
			${unused && !q ? html`<${Btn} buttonRef=${forgetButton} onClick=${() => setAsking(true)}>Forget ${unused} unused<//>` : null}</div>
		<div class="list">${rows.map((l) => html`<div class="list-row"><span class="grow">${l.name}</span>
			<span class="muted">${l.containerLabel}${l.notManaged ? " · not set up" : ""}</span>${l.stale ? html`<span class="reason">${l.stale}</span>` : null}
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
	const statusRow = ([x, why]) => html`<div key=${"added:" + x} class="opt covered-row inline">${rows.some((o) => o.dot) ? html`<span class="dot blank" aria-hidden="true"></span>` : null}<span class="name">${selectorName(x)}</span><span class="count">${why}</span></div>`;
	return html`<div class="picker">
		<${Search} value=${query} onInput=${setQuery} placeholder=${categoriesOnly ? "Category" : "Category or item"} />
		<div class="options">${exactAdded.map(statusRow)}${rows.slice(0, 160).map((r) => r.foldOnly ? html`<${TreeRow} key=${r.id} row=${{ ...r, id: r.key ?? r.id }} toggle=${toggleFold} searching=${false}>
			<button class="opt" aria-expanded=${r.open} onClick=${() => toggleFold(r.key ?? r.id)}><span class="dot" style=${{ background: colourOf(r.id) }}></span><span class="name">${r.name}</span></button><//>`
			: kept.length && !r.item && keptBy(kept, r.id) ? html`<${TreeRow} key=${r.id} row=${{ ...r, group: false, id: r.key ?? r.id }} toggle=${toggleFold} searching=${!!q} inline=${!!q}>
				<div class=${"opt covered-row" + (q ? " inline" : "")}><span class="name">${r.name}</span><span class="count">Always kept here</span></div><//>`
			: html`<${TreeRow} key=${r.id} row=${{ ...r, id: r.key ?? r.id }} toggle=${toggleFold} searching=${!!q} inline=${!!q}><button class=${"opt" + (q ? " inline" : "")} onClick=${() => onPick(r.id)}>
			${r.dot ? html`<span class="dot" style=${{ background: colourOf(r.id) }}></span>` : q && rows.some((o) => o.dot) ? html`<span class="dot blank" aria-hidden="true"></span>` : null}<span class="name">${r.name}${r.item && rows.some((o) => !o.item && (o.name.toLowerCase().startsWith(r.name.toLowerCase()) || r.name.toLowerCase().startsWith(o.name.toLowerCase()))) ? html`<span class="muted"> · Item</span>` : null}${everyHome.some((x) => refKey(x) === refKey(r.id)) ? html`<span class="muted"> · Every home</span>` : null}${kept.length && keptBy(kept, r.id) ? html`<span class="muted"> · Always kept here</span>` : null}</span></button><//>`)}
			${raw ? html`<button class="opt" onClick=${() => onPick(refText(typedRef))}><span class="name">Use “${typed}”</span></button>` : null}
			${added.filter((e) => !exactAdded.includes(e)).map(statusRow)}
			${!rows.length && !raw && !added.length ? html`<div class="picker-empty muted">${hidAdded || (typedRef && excluded.has(refKey(typed))) ? "Already added" : hidKept || (typedRef && taken.has(refKey(typed))) ? "Always kept here" : had ? "Already added" : "No match"}</div>` : null}</div></div>`;
}

function SelectorList({ label, scope, list, onChange, adding, setAdding, kept = [], wins = [], everyHome = [] }) {
	const trigger = useRef(null);
	const chips = useRef(null);
	const close = () => { setAdding(false); focusAfterRender(trigger); };
	const removeAt = (sel, i) => { onChange(list.filter((x) => x !== sel)); requestAnimationFrame(() => (chips.current?.querySelectorAll(".chip .x")[i] ?? trigger.current)?.focus()); };
	// Picking: one heading ("Always keep") with Done at its end.
	if (adding) return html`<div class="keep-list"><div class="line"><span class="grow fold-title">${label} keep${scope ? html`<span class="muted scope">· ${scope}</span>` : null}</span>
		<${Btn} buttonRef=${trigger} expanded=${true} onClick=${close}>Back<//></div>
		<${SelectorPicker} exclude=${list} kept=${kept} everyHome=${everyHome} onPick=${(id) => { if (!list.some((x) => refKey(x) === refKey(id))) onChange([...list, id]); close(); }} onClose=${close} /></div>`;
	if (!list.length) return html`<div class="keep-list"><div class="line"><span class="label">${label}</span><div class="grow chips">
		<${Btn} buttonRef=${trigger} kind="category-trigger" ariaLabel=${`Add ${label.toLowerCase()}-keep rule`} onClick=${() => setAdding(true)}>Add rule<//></div></div></div>`;
	return html`<div class="keep-list"><div class="line"><span class="label">${label}</span><div class="grow chips" ref=${chips}>
		${adding ? null : list.map((sel, i) => html`<span key=${sel} class=${"chip removable" + (keptBy(wins, sel) ? " inactive" : "")}>
			${!sel.includes("|") && !TOKENS.some((t) => t.id === sel) ? html`<span class="dot" style=${{ background: colourOf(sel) }}></span>` : null}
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
	useEffect(() => { onActive?.(active !== null || openQuota >= 0); }, [active, openQuota]);
	useEffect(() => () => onActive?.(false), []);
	const addQuota = useRef(null);
	const quotaButtons = useRef([]);
	const addingQuota = active === "quota";
	const changing = typeof active === "number" ? active : -1;
	const closeQuota = (i) => { setActive(null); requestAnimationFrame(() => (i === undefined ? addQuota.current : quotaButtons.current[i])?.focus()); };
	const shows = (id) => (active === null && openQuota < 0) || active === id;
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
		${shows("always") ? html`<${SelectorList} label="Always" scope=${scope} list=${keep.always ?? []} everyHome=${inherited?.always ?? []} onChange=${(always) => save({ always })}
			adding=${active === "always"} setAdding=${(on) => setActive(on ? "always" : null)} />` : null}
		${shows("never") ? html`<${SelectorList} label="Never" scope=${scope} list=${keep.never ?? []} kept=${keep.always ?? []} wins=${keep.always ?? []} onChange=${(never) => save({ never })}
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
		${active === null && !quotas.length ? html`<div class="keep-list"><div class="line"><span class="label">Quotas</span><div class="grow chips">
			<${Btn} buttonRef=${addQuota} kind="category-trigger" onClick=${() => setActive("quota")}>Add quota<//></div></div></div>` : null}
		${editing ? (() => { const i = openQuota; const q = quotas[i]; return q ? html`<div class="keep-list" ref=${quotaPane}><div class="line"><span class="grow fold-title">${quotaName(q)} quota${scope ? html`<span class="muted scope">· ${scope}</span>` : null}</span>
				<${Btn} onClick=${foldQuota}>Back<//></div>
				<div class="line quota-edit"><${Stepper} value=${q.quota ?? 0} min=${0} max=${999} field="Quota amount" onChange=${(quota) => setQuota(i, { quota })} />
					${(q.quota ?? 0) > 0 ? html`<button class="btn restock" role="switch" aria-checked=${!!q.restock} onClick=${() => setQuota(i, { restock: !q.restock })}>Restock<span aria-hidden="true" class=${"switch" + (q.restock ? " on" : "")}></span></button>` : null}
					<${Btn} buttonRef=${changeButton} onClick=${() => setActive(i)}>Change category<//>
					<${Btn} onClick=${() => { setOpenQuota(-1); saveQuotas(quotas.filter((_, j) => j !== i)); requestAnimationFrame(() => (quotaButtons.current[Math.min(i, quotas.length - 2)] ?? addQuota.current)?.focus()); }}>Remove<//></div></div>` : null; })() : null}
			${active === null && !editing && quotas.length ? html`<div class="line"><span class="label">Quotas</span><div class="grow quota-list">
			${quotas.map((q, i) => (changing >= 0 && changing !== i) || addingQuota ? null : html`<div key=${i} class="quota-fold">
				<button class="btn disclosure quota-row" ref=${(el) => { quotaButtons.current[i] = el; }} aria-expanded=${false} onClick=${() => { fromRow.current = true; setOpenQuota(i); }}>
					<span class="grow">${q.category ? html`<span class="dot" style=${{ background: colourOf(q.category) }}></span>` : null}${quotaName(q)}${part(q) ? html`<span class="muted"> · ${part(q)}</span>` : null}</span>
					<span class="muted num">${q.quota ?? 0}${q.restock && q.quota > 0 ? " · Restock" : ""}</span><span class="chevron" aria-hidden="true"></span></button>

				</div>`)}
			${changing < 0 && openQuota < 0 ? html`<${Btn} buttonRef=${addQuota} kind="category-trigger" expanded=${false} onClick=${() => setActive("quota")}>Add quota<//>` : null}</div></div>` : null}
			${inheritedShown ? html`<button ref=${inheritedButton} class="btn disclosure setting" aria-expanded=${showInherited} onClick=${() => setShowInherited(!showInherited)}>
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
	const [removing, setRemoving] = useState(false);
	const [name, setName] = useState(area.name);
	const field = useRef(null);
	const renameButton = useRef(null);
	const removeButton = useRef(null);
	// Only the busy row reports: a sibling hidden meanwhile unmounts without clearing it.
	const busy = useRef(false);
	useEffect(() => { const on = renaming || removing; if (on !== busy.current) { busy.current = on; onBusy?.(on); } }, [renaming, removing]);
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
			${removing ? html`<${ConfirmActions} label="Remove area" onYes=${() => { setRemoving(false); act("removeArea", { area: area.cell }); }}
				onCancel=${() => { setRemoving(false); focusAfterRender(removeButton); }} />`
			: !area.main ? html`<${Btn} buttonRef=${renameButton} onClick=${() => { setName(area.name); setRenaming(true); }}>Rename<//>
				<${Btn} buttonRef=${removeButton} onClick=${() => setRemoving(true)}>Remove<//>` : null}`}</div>`;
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
	const nameField = useRef(null);
	useLayoutEffect(() => { nameField.current?.focus(); nameField.current?.select(); nameField.current?.scrollIntoView?.({ block: "nearest" }); }, []);
	return html`<div class="save-template">
		<div class="line"><span class="label">Name</span><input ref=${nameField} class="field grow" value=${name} aria-label="Template name" aria-invalid=${!!name.trim() && !file}
				onInput=${(e) => setName(e.target.value)} onKeyDown=${(e) => { if (e.key === "Enter" && !e.repeat) save(); }} /></div>
			${name.trim() && !file ? html`<div class="reason note name-why">Use letters or numbers</div>` : null}
		<button ref=${detailsButton} class="btn disclosure" aria-expanded=${details} onClick=${() => setDetails(!details)}><span class="grow">Details</span>
			${details ? null : html`<span class="muted num">${[author.trim(), version.trim() && version.trim() !== "1.0.0" && "v" + version.trim()].filter(Boolean).join(" · ")}</span>`}<span class="chevron" aria-hidden="true"></span></button>
		${details ? html`<div class="line"><span class="label">Author</span><input class="field grow" value=${author} aria-label="Author" placeholder="You" onInput=${(e) => setAuthor(e.target.value)} />
			<span class="label short">Version</span><input class="field version" value=${version} aria-label="Version" onInput=${(e) => setVersion(e.target.value)} /></div>` : null}
		${home.containers.some((r) => r.learned) ? html`<${Toggle} label="Include learned items" on=${forms} onChange=${setForms} />` : null}
		<div class="line"><span class="grow"></span>
			<${Btn} kind="framed" disabled=${!file} onClick=${save}>Save as template<//>
			<${Btn} onClick=${onCancel}>Cancel<//></div></div>`;
}

function templateCredit(t, flags = []) {
	return [t.author, t.version && "v" + t.version, ...flags].filter(Boolean).join(" · ");
}

// One folded row per part of the home; one opens at a time (the setup file opens on its own when it is broken).
function Fold({ id, title, summary, open, setOpen, solo, bare, children }) {
	if (solo && open !== id) return null;
	if (solo) return html`<div class="fold">${bare ? null : html`<div key="head" class="fold-title">${title}</div>`}<div key="body" class="fold-body">${children}</div></div>`;
	return html`<div class="fold"><button key="head" class="btn disclosure setting" data-fold=${id} aria-expanded=${open === id} onClick=${() => setOpen(open === id ? null : id)}>
		<span class="grow">${title}</span>${summary && open == null ? html`<span class="muted num">${summary}</span>` : null}<span class="chevron" aria-hidden="true"></span></button>
		${open === id ? html`<div key="body" class="fold-body">${children}</div>` : null}</div>`;
}

function HomeTab() {
	const home = store.home;
	const [openSale, setOpenSale] = useState(-1);
	const [salesOpen, setSalesOpen] = useState(false);
	const salesButton = useRef(null);
	const saleButtons = useRef([]);
	const openSaleNow = useRef(openSale);
	openSaleNow.current = openSale;
	useLayer(salesOpen, () => { setSalesOpen(false); setOpenSale(-1); focusAfterRender(salesButton); });
	useLayer(openSale >= 0, () => { const i = openSaleNow.current; setOpenSale(-1); requestAnimationFrame(() => saleButtons.current[i]?.focus()); });
	const [saving, setSaving] = useState(false);
	const [part, setPart] = useState(home.broken ? "file" : null);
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

		${home.templates.length || home.enabled ? html`<${Fold} id="templates" title="Templates" summary=${inUse ? (inUse.name === home.name ? "In use" : inUse.name) : home.templates.length ? String(home.templates.length) : ""} ...${f}>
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
					: !t.hidden && !home.broken && (!t.applied || home.ownChanges) ? html`<${Btn} buttonRef=${(el) => { useButtons.current[t.source] = el; }}
						onClick=${() => (home.ownChanges ? setUseAsk(t.source) : act("useTemplate", { source: t.source }))}>${t.applied ? "Reapply" : "Use"}<//>` : null}
				${home.enabled && !useAsk ? html`<${Btn} onClick=${() => act("setTemplateHidden", { source: t.source, hidden: !t.hidden })}>${t.hidden ? "Add back" : "Hide"}<//>` : null}</div>`;
			})}
				</div>` : null}
			${home.enabled && !useAsk ? html`<div class="save-row"><${Btn} kind="framed" buttonRef=${saveButton} onClick=${() => setSaving(true)}>Save as template<//></div>` : null}`}
		<//>` : null}

		${home.enabled && (multi || home.areasExcluded?.length) ? html`<${Fold} id="areas" title="Areas" summary=${multi ? String(home.areas.length) : ""} ...${f}>
			${multi ? html`<div class="list">${home.areas.filter((ar) => areaBusy === null || ar.cell === areaBusy).map((ar) => html`<${AreaRow} key=${ar.cell} area=${ar}
				onBusy=${(on) => setAreaBusy(on ? ar.cell : null)} />`)}</div>` : null}
			${home.areasExcluded?.length && areaBusy === null ? html`<div class="muted note">Have a setup of their own: ${home.areasExcluded.join(", ")}</div>` : null}<//>` : null}

		${home.enabled ? html`<${Fold} id="keep" title="Keep rules" summary=${!everyOn ? "This home" : ownOf(keep) ? "This home + every home" : "Every home"} ...${f}>
			${keepPicking ? null : html`<${Toggle} label="Also apply every home's rules" on=${everyOn} onChange=${(on) => saveKeep({ ...(keep ?? {}), inherit: on })} />`}
			<${KeepEditor} keep=${keep ?? {}} scope="This home" onSave=${saveKeep} inherited=${everyOn ? home.globalKeep : null} onActive=${setKeepPicking} /><//>` : null}

		${home.sell || home.sales?.length ? html`<${Fold} id="selling" title="Selling" summary=${home.sell?.reachable && home.sell.items > 0 ? `${home.sell.items} to sell · ${home.sell.gold} g` : home.sales?.length ? plural(home.sales.length, "sale", "sales") : ""} ...${f}>
			${home.sell ? html`<${SellBlock} sell=${home.sell} />` : null}
			${home.sales?.length ? html`<button ref=${salesButton} class="btn disclosure" aria-expanded=${salesOpen} onClick=${() => { setSalesOpen(!salesOpen); setOpenSale(-1); }}><span class="grow">Sales history</span>
				${salesOpen ? null : html`<span class="muted num">${plural(home.sales.length, "sale", "sales")}</span>`}<span class="chevron" aria-hidden="true"></span></button>` : null}
			${home.sales?.length && salesOpen ? html`<div class="list sales">${home.sales.map((sale, i) => html`<div key=${i}>
			<button class="list-row btn sale" ref=${(el) => { saleButtons.current[i] = el; }} aria-expanded=${openSale === i} onClick=${() => setOpenSale(openSale === i ? -1 : i)}>
				<span class="grow num">${sale.time} <span class="muted">· ${sale.chests}${sale.timed ? " · Timed" : ""}${sale.boughtBack ? " · Bought back" : ""}</span></span>
				<span class="num">${sale.items} ${sale.items === 1 ? "item" : "items"} · ${sale.gold} g</span><span class="chevron" aria-hidden="true"></span></button>
			${openSale === i ? html`<div class="sale-lines">${sale.lines.map((l) => html`<div class="line"><span class="grow">${l.name}</span>
				<span class="muted num">${l.count} · ${l.gold} g</span></div>`)}</div>` : null}</div>`)}</div>` : null}<//>` : null}

		${home.backups.length || home.enabled || home.broken ? html`<${Fold} id="file" title="Setup file" summary=${home.backups.length ? plural(home.backups.length, "backup", "backups") : ""} ...${f}>
			${html`
			${home.backups.length && !resetAsk && !restoreAsk ? (datesOnly ? html`<div class="line dates-head"><span class="grow fold-title">Restore backup</span><${Btn} onClick=${closeDates}>Back<//></div>`
				: html`<${Btn} buttonRef=${restoreButton} kind="disclosure" expanded=${restoring} onClick=${() => { const on = !restoring; setRestoring(on); if (on) requestAnimationFrame(() => document.querySelector(".detail .list-row.btn.backup")?.focus()); }}>Restore backup<span class="chevron" aria-hidden="true"></span><//>`) : null}
			${home.backups.length && (restoring || restoreAsk) && !resetAsk ? html`<div class="list dates">${home.backups.filter((b) => !restoreAsk || b.path === restoreAsk).map((b) => restoreAsk === b.path
				? html`<div class="ask-row"><span class="muted grow num">${b.date}${home.enabled ? " · replaces your setup" : ""}</span><${ConfirmActions} label="Restore backup" danger=${home.enabled} onYes=${() => { setRestoreAsk(null); act("restoreBackup", { path: b.path }); }}
					onCancel=${() => { setRestoreAsk(null); requestAnimationFrame(() => backupButtons.current[b.path]?.focus()); }} /></div>`
				: html`<button class="list-row btn backup" ref=${(el) => { backupButtons.current[b.path] = el; }} aria-label=${`Restore ${b.date}`} onClick=${() => (home.enabled || home.broken ? setRestoreAsk(b.path) : act("restoreBackup", { path: b.path }))}>
					<span class="grow num">${b.date}</span></button>`)}</div>` : null}
			${(home.enabled || home.broken) && !restoreAsk && !(restoring && !home.broken) ? html`<div class="save-row">${resetAsk
				? html`<div class="ask-row"><span class="muted grow">${home.broken ? "Keeps the broken file as .bak" : "Removes this home's setup · backed up first"}</span><${ConfirmActions} label="Reset setup" onYes=${() => { setResetAsk(false); act("resetHome", {}); }} onCancel=${closeReset} /></div>`
				: html`<${Btn} buttonRef=${resetButton} onClick=${() => setResetAsk(true)}>Reset setup<//>`}</div>` : null}`}<//>` : null}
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

function KeyBind({ value, pad, onChange, allowOff }) {
	const [waiting, setWaiting] = useState(false);
	useLayoutEffect(() => {
		if (!waiting) return undefined;
		capture = { pad, done: (code) => { capture = null; setWaiting(false); if (code != null) onChange(code); } };
		return () => { if (capture?.pad === pad) capture = null; };
	}, [waiting]);
	return html`<span class="keybind">
		<button class=${"btn framed" + (waiting ? " waiting" : "")} onClick=${() => setWaiting(!waiting)}>${waiting ? (pad ? "Press a button" : "Press a key") : keyName(value)}</button>
		${allowOff && !waiting && value >= 0 ? html`<${Btn} onClick=${() => onChange(-1)}>Off<//>` : null}</span>`;
}

function setting(section, key, value) {
	act("applySettings", { settings: { [section]: { [key]: value } } });
}

function Toggle({ label, on, onChange, disabled }) {
	return html`<button class="btn disclosure setting" role="switch" aria-checked=${!!on} disabled=${disabled} onClick=${() => onChange(!on)}>
		<span class="grow">${label}</span><span aria-hidden="true" class=${"switch" + (on ? " on" : "")}></span></button>`;
}

function Row({ label, children, disabled }) {
	return html`<div class=${"line setting" + (disabled ? " off" : "")}><span class="grow">${label}</span>${children}</div>`;
}

const STEP_NAMES = { suggestCategoryAfter: "suggestion threshold", pricePercent: "price", autoSellHours: "auto-sell delay",
	radius: "range", maxIcons: "icon count", iconSize: "icon size", logLevel: "log level" };
const MODES = [{ value: 0, label: "Auto" }, { value: 4, label: "Prisma" }, { value: 1, label: "Message boxes" }, { value: 2, label: "Menu panel" }];
const FILLS = [{ value: 0, label: "Off" }, { value: 1, label: "Plaques & cases" }, { value: 2, label: "All" }];
const SUPPLY = [{ value: 0, label: "Auto" }, { value: 1, label: "Off" }, { value: 2, label: "Move" }, { value: 3, label: "From storage" }];
const LEVELS = ["Trace", "Debug", "Info", "Warnings", "Errors", "Critical", "Off"];
const SECTION_GROUPS = [["Hotkey", "Menus", "QuickLoot", "World"], ["Sorting", "Learning", "Crafting", "Selling"], ["Keep rules", "Templates", "Troubleshooting"]];
const SECTIONS = SECTION_GROUPS.flat();

// The section rail: picks the one section the pane shows.
function SectionRail({ body, active, onPick }) {
	return html`<div class="rail sections"><div class="rail-list">${SECTIONS.map((name) => html`<button key=${name} class=${"item" + (active === name ? " on" : "") + (SECTION_GROUPS.some((g, i) => i && g[0] === name) ? " group-start" : "")}
		aria-current=${active === name} onClick=${() => onPick(name)}><span class="name">${name}</span></button>`)}</div></div>`;
}

// Every template installed or not, as the old Templates page listed them: what it needs, what stops it.
function TemplateCatalogue({ templates, open, setOpen }) {
	const button = useRef(null);
	useLayer(open, () => { setOpen(false); focusAfterRender(button); });
	const [all, setAll] = useState(false);
	const shown = templates.filter((t) => all || t.installed);
	const status = (t) => t.homeMissing ? "home not loaded" : t.missing?.length ? `needs ${t.missing.join(", ")}` : t.conflicts?.length ? `off beside ${t.conflicts.join(", ")}` : "";
	const more = templates.some((t) => !t.installed);
	const installed = templates.filter((t) => t.installed).length;
	if (!templates.length) return html`<div class="muted note">No templates</div>`;
	const head = html`<button ref=${button} class="btn disclosure setting" aria-expanded=${open} onClick=${() => setOpen(!open)}><span class="grow">Catalogue</span>
		${open ? null : html`<span class="muted num">${installed} installed</span>`}<span class="chevron" aria-hidden="true"></span></button>`;
	if (!open) return head;
	return html`${head}${more ? html`<div class="line setting"><${Seg} label="Templates shown" value=${all} onChange=${setAll} options=${[
		{ value: false, label: html`Installed <span class="muted num">${installed}</span>` }, { value: true, label: html`All <span class="muted num">${templates.length}</span>` }]} /></div>` : null}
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
function About({ g, v, open, setOpen }) {
	const button = useRef(null);
	useLayer(open, () => { setOpen(false); focusAfterRender(button); });
	const yes = (b) => (b ? "installed" : "not installed");
	return html`<button ref=${button} class="btn disclosure setting" aria-expanded=${open} onClick=${() => setOpen(!open)}>
		<span class="grow">About</span><span class="chevron" aria-hidden="true"></span></button>
		${open ? html`<div class="about">
			<div class="num">Version ${g.version} · ${g.runtime}</div>
			<div>Hotkey ${keyName(v.input.hotkey)}${v.input.gamepadHotkey >= 0 ? ` · gamepad ${keyName(v.input.gamepadHotkey)}` : ""}</div>
			<div>SKSE Menu Framework ${g.framework ? g.framework.toFixed(1) : "not installed"} · QuickLoot IE ${yes(g.quickLoot)} · UIExtensions ${yes(g.uiExtensions)}</div>
			<div>${g.categoryCount} categories · ${(g.templates ?? []).length} templates</div>
			${store.home?.cellText ? html`<div>Cell ${store.home.cellText}</div>` : null}
			${g.editor ? html`<div class="muted">Editor: ${g.editor}</div>` : null}
			<div class="muted">Log: Documents/My Games/Skyrim Special Edition/SKSE/DovaStash.log · backups in SKSE/DovaStash/Backups</div></div>` : null}`;
}

// Problems the plugin found loading its data: categories, templates, settings, self-sorting mods, this home.
function Diagnostics({ g, open, setOpen }) {
	const button = useRef(null);
	useLayer(open, () => { setOpen(false); focusAfterRender(button); });
	const groups = [["Categories", g.diagnostics?.categories], ["Templates", g.diagnostics?.templates], ["Settings", g.diagnostics?.settings],
		["Self-sorting mods", g.diagnostics?.selfSorting]].filter(([, l]) => l?.length);
	const home = store.home?.inHome && store.home.enabled ? store.home.warnings ?? [] : [];
	const count = groups.reduce((n, [, l]) => n + l.length, 0) + home.length;
	if (!count) return html`<div class="muted note">No problems found</div>`;
	return html`<button ref=${button} class="btn disclosure setting" aria-expanded=${open} onClick=${() => setOpen(!open)}>
		<span class="grow">Problems</span>${open ? null : html`<span class="reason num">${count}</span>`}<span class="chevron" aria-hidden="true"></span></button>
		${open ? html`<div class="diagnostics">${groups.map(([name, list]) => html`${list.length === 1 && /^[^/\\]+[/\\]/.test(list[0].source ?? "")
			&& (list[0].source ?? "").toLowerCase().startsWith(name.toLowerCase()) ? null : html`<div class="muted">${name}</div>`}${list.map((d) => html`<div class="diag"><span class=${"dot " + (d.error ? "err" : "warn")}></span>
			<span>${d.source ? html`<span class="muted">${d.source}: </span>` : null}${d.message}</span></div>`)}`)}
			${home.length ? html`<div class="muted">${store.home.name}</div>${home.map((w) => html`<div class="diag"><span class="dot warn"></span><span>${w}</span></div>`)}` : null}</div>` : null}`;
}

function SettingsTab() {
	const g = store.global;
	const body = useRef(null);
	const [active, setActive] = useState(() => store.settingsSection ?? SECTIONS[0]);
	const [disclosed, setDisclosed] = useState(null);  // Problems or About: one open at a time
	const [catalogueOpen, setCatalogueOpen] = useState(false);
	const [keepPicking, setKeepPicking] = useState(false);
	const [resetAsk, setResetAsk] = useState(false);
	const resetButton = useRef(null);
	const [iconsOpen, setIconsOpen] = useState(false);
	const iconsButton = useRef(null);
	const iconsShown = active === "World" && !!g?.settings && !(g.vr || !g.settings.overlay.enabled);
	const closeIcons = () => { setIconsOpen(false); focusAfterRender(iconsButton); };
	useLayer(iconsOpen && iconsShown, closeIcons);
	useEffect(() => { if (iconsOpen && !iconsShown) setIconsOpen(false); });
	const iconsSolo = iconsOpen && iconsShown;
	useSolo(keepPicking || resetAsk || iconsSolo);
	if (!g?.settings) return html`<div class="manager-main"><div class="detail"></div></div>`;
	const pick = (name) => {
		store.settingsSection = name;
		setActive(name);
		setCatalogueOpen(false);
		setDisclosed(null);
		if (body.current) body.current.scrollTop = 0;
	};
	const v = g.settings;
	const set1 = setting;
	const seg = (section, key, options) => html`<${Seg} label=${key} value=${v[section][key]} options=${options} onChange=${(x) => set1(section, key, x)} />`;
	const tog = (label, section, key, disabled) => html`<${Toggle} label=${label} on=${v[section][key]} disabled=${disabled} onChange=${(x) => set1(section, key, x)} />`;
	const step = (section, key, min, max, stepBy, format, disabled) => html`<${Stepper} value=${v[section][key]} min=${min} max=${max} step=${stepBy} format=${format} name=${STEP_NAMES[key]}
		disabled=${disabled} onChange=${(x) => set1(section, key, x)} />`;
	const mode = v.ui.mode === 3 ? 0 : v.ui.mode;
	const qlOff = !g.quickLoot || !v.integrations.quickLoot;
	const overlayOff = g.vr || !v.overlay.enabled;
	const supplyNow = g.craftingMode === "off" ? 1 : g.craftingMode === "move" ? 2 : g.craftingMode ? 3 : -1;
	const hasLayout = Object.keys(store.layout ?? {}).length > 0;
	if (resetAsk) return html`<div class="manager-main"><div class="detail settings"><div class="ask-row"><span class="muted grow">Every setting but the hotkey</span>
		<${ConfirmActions} label="Reset settings" onYes=${() => { setResetAsk(false); act("resetSettings", {}); }} onCancel=${() => { setResetAsk(false); focusAfterRender(resetButton); }} /></div></div></div>`;
	return html`<div class="manager-main">${keepPicking || iconsSolo ? null : html`<${SectionRail} active=${active} onPick=${pick} />`}<div class=${"detail settings" + (keepPicking ? " solo" : "")} ref=${body}>
		${active === "Keep rules" && !keepPicking ? html`<div class="muted note">Every home</div>` : null}
		${active === "Hotkey" ? html`		<${Row} label="Keyboard"><${KeyBind} value=${v.input.hotkey} onChange=${(x) => set1("input", "hotkey", x)} /><//>
		${g.hotkeyClash ? html`<div class="reason note">${keyName(v.input.hotkey)} is also ${g.hotkeyClash}</div>` : null}
		<${Row} label="Gamepad"><${KeyBind} pad=${true} allowOff=${true} value=${v.input.gamepadHotkey} onChange=${(x) => set1("input", "gamepadHotkey", x)} /><//>
		${g.gamepadClash ? html`<div class="reason note">${keyName(v.input.gamepadHotkey)} is also ${g.gamepadClash}</div>` : null}
		` : null}
		${active === "Menus" ? html`		<div class="line setting"><${Seg} label="Menu mode" value=${mode} options=${MODES.map((o) => ({ ...o, inherited: mode === 0 && o.value === 4 }))} onChange=${(x) => set1("ui", "mode", x)} /></div>
		${mode === 1 ? (g.uiExtensions ? tog("Centre UIExtensions text entry", "ui", "centerMenus")
			: html`<div class="muted note">${g.vr ? "No UIExtensions lists on VR" : "UIExtensions not installed"}</div>`) : null}
		${hasLayout ? html`<${Row} label="Windows"><${Btn} kind="framed" onClick=${resetLayout}>Put back<//><//>` : null}
		` : null}
		${active === "Sorting" ? html`		${tog("Sort what reaches the master", "sorting", "sortOnArrival")}
		${tog("Sort when the master closes", "sorting", "distributeOnMasterClose")}
		${tog("Restock after Deposit", "sorting", "restockAfterDeposit")}
		<${Row} label="Default display fill">${seg("sorting", "fillDisplays", FILLS)}<//>
		` : null}
		${active === "Learning" ? html`		${tog("Learn where you put things", "sorting", "learn")}
		${v.sorting.learn ? html`<${Row} label="Suggest a category after">${step("sorting", "suggestCategoryAfter", 0, 20, 1, (x) => (x ? `${x} items` : "Never"))}<//>` : null}
		` : null}
		${active === "Crafting" ? html`		<${Row} label="Materials"><${Seg} label="Materials" value=${v.sorting.craftingSupply} onChange=${(x) => set1("sorting", "craftingSupply", x)}
			options=${SUPPLY.map((o) => ({ ...o, inherited: v.sorting.craftingSupply === 0 && o.value === supplyNow }))} /><//>
		${g.craftingWhy ? html`<div class="reason">${g.craftingWhy}</div>` : null}
		${v.sorting.craftingSupply !== 1 && g.craftingMode !== "off" ? tog("Include weapons, armor and ammo", "sorting", "craftingSupplyGear") : null}
		` : null}
		${active === "Selling" ? html`		<${Row} label="Price">${step("selling", "pricePercent", 10, 200, 5, (x) => `${x}%`)}<//>
		<${Row} label="Auto-sell delay">${step("selling", "autoSellHours", 0, 168, 6, (x) => (x ? `${x} h` : "Never"))}<//>
		` : null}
		${active === "QuickLoot" ? html`		${g.quickLoot ? html`${tog("Info bar and button", "integrations", "quickLoot")}
			${!qlOff ? html`${tog("Where items belong", "integrations", "quickLootItemTags")}${tog("Category icons", "integrations", "quickLootIcons")}` : null}`
			: html`<div class="muted note">QuickLoot IE not installed</div>`}
		` : null}
		${active === "World" && iconsOpen && iconsShown ? html`<div class="line setting"><span class="grow fold-title">Icon options</span><${Btn} onClick=${closeIcons}>Back<//></div>
			${tog("Only in line of sight", "overlay", "requireLineOfSight")}
			<${Row} label="Range">${step("overlay", "radius", 100, 5000, 100, (x) => `${Math.round(x / 70)} m`)}<//>
			<${Row} label="Icons at most">${step("overlay", "maxIcons", 1, 32, 1, null)}<//>
			<${Row} label="Icon size">${step("overlay", "iconSize", 8, 128, 4, null)}<//>`
		: active === "World" ? html`		${tog("Role in the activate prompt", "integrations", "activatePrompt")}
		${g.vr ? html`<div class="muted note">No floating icons on VR</div>` : tog("Icons over containers", "overlay", "enabled")}
		${!overlayOff ? html`<button ref=${iconsButton} class="btn disclosure setting" aria-expanded=${false} onClick=${() => { setIconsOpen(true); requestAnimationFrame(() => body.current?.querySelector(".btn.setting")?.focus()); }}>
			<span class="grow">Icon options</span><span class="muted num">${Math.round(v.overlay.radius / 70)} m</span><span class="chevron" aria-hidden="true"></span></button>` : null}
		` : null}
		${active === "Keep rules" ? html`		${g.globalKeep ? html`<${KeepEditor} keep=${g.globalKeep} scope="Every home" onSave=${(keep) => act("setGlobalKeep", { keep })} onActive=${setKeepPicking} />` : null}
		` : null}
		${active === "Templates" ? html`		${catalogueOpen ? null : tog("Set up homes from templates", "templates", "autoEnable")}
		<${TemplateCatalogue} templates=${g.templates ?? []} open=${catalogueOpen} setOpen=${setCatalogueOpen} />
		` : null}
		${active === "Troubleshooting" ? html`		${disclosed !== "about" ? html`<${Diagnostics} g=${g} open=${disclosed === "problems"} setOpen=${(on) => setDisclosed(on ? "problems" : null)} />` : null}
		${disclosed ? null : html`<${Row} label="Log">${step("general", "logLevel", 0, 6, 1, (x) => LEVELS[x] ?? x)}<//>
		<${Btn} buttonRef=${resetButton} onClick=${() => setResetAsk(true)}>Reset settings<//>`}
		${disclosed !== "problems" ? html`<${About} g=${g} v=${v} open=${disclosed === "about"} setOpen=${(on) => setDisclosed(on ? "about" : null)} />` : null}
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
		<div class="manager-head"><h2 class="title">${store.ctx?.kind === "settings" ? "Settings" : home?.inHome && tab.id !== "settings" ? home.name : "Dova Stash"}${!home?.inHome && home?.notHomeReason ? html`<span class="head-note">${home.notHomeReason}</span>` : null}</h2>
			${fromCard && !busy ? html`<${Btn} onClick=${returnToCard}>Back<//>` : null}
			${busy ? null : html`<${Btn} onClick=${closePage}>Close<//>`}</div>
		${tabs.length > 1 && !busy ? html`<nav class="tabs" aria-label="Sections">${tabs.map((t) => html`<button key=${t.id} class=${"tab" + (t.id === tab.id ? " on" : "")}
			aria-current=${t.id === tab.id} onClick=${() => set({ tab: t.id })}>${t.label}</button>`)}</nav>` : null}
		<${Body} key=${tab.id} /></div>`;
}

// ---- Question, toasts, app ------------------------------------------------------------------------------------

let askReturn = null;  // the button that led to the open questions

function Ask({ ask }) {
	const answer = (button) => {
		const rest = store.asks.filter((a) => a.id !== ask.id);
		const closing = ask.alone && !rest.length;
		send({ t: "answer", id: ask.id, button, close: closing });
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
const WIN_MIN = { card: [22, 12], manager: [44, 24], ask: [22, 10] };  // rem: width, height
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
	// Room above the frame for the logo (none over a question), so it never leaves the screen.
	const topRoom = () => {
		const brand = ref.current?.querySelector(".brand");
		return brand && brand.offsetHeight ? brand.offsetHeight + 0.75 * rootRem() + 8 : innerHeight * 0.02;
	};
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
				const frame = el.firstElementChild?.nextElementSibling ?? el.firstElementChild;  // the window, after the logo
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
		<img class="brand" src="img/logo.png" alt="" />
		${children}
		${leaving ? null : html`<div class="grip" aria-hidden="true" onMouseDown=${(e) => begin(e, "size")}></div>`}</div>`;
}

const FADE_MS = 180;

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

const MENU_CODES = new Set(["Enter", "NumpadEnter", "Space", "Tab", "ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight"]);

function isHotkey(e) {
	const code = DX[store.global?.settings?.input?.hotkey ?? store.init?.hotkey?.code];
	if (!code) return false;
	if (e.code) return e.code === code;
	const ch = code.startsWith("Key") ? code.slice(3) : code.startsWith("Digit") ? code.slice(5) : null;
	return ch !== null && e.keyCode === ch.charCodeAt(0);
}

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
	const primary = (store.promoted ? root.querySelector(".card-head .head-action") : null) ?? root.querySelector(".rail-list .item.on") ?? root.querySelector(".picker .search") ?? root.querySelector("[data-first]") ?? root.querySelector(".btn.primary")
		?? root.querySelector(".card-foot .btn:not([disabled])")
		?? focusables(root)[0];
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
	if (!capture || capture.pad || MOUSE_DX[e.button] == null) return;
	e.preventDefault();
	capture.done(MOUSE_DX[e.button]);
}, true);

window.addEventListener("keydown", (e) => {
	document.body.classList.remove("pad", "mouse");
	if (!store.open) return;
	if (capture) {
		e.preventDefault();
		if (e.repeat) return;
		if (e.key === "Escape") { capture.done(null); return; }
		if (!capture.pad && CODE_DX[e.code] != null) capture.done(CODE_DX[e.code]);
		return;
	}
	const typing = e.target instanceof HTMLInputElement;
	if (e.repeat && e.key === "Enter" && !typing) { e.preventDefault(); return; }
	if (e.key === "Escape") { e.preventDefault(); if (!e.repeat) back(); return; }
	if (!typing && isHotkey(e) && !MENU_CODES.has(e.code)) { e.preventDefault(); if (!e.repeat) closePage(); return; }
	if (e.key === "ArrowDown" || (e.key === "Tab" && !e.shiftKey)) { e.preventDefault(); move(1, false, e.key === "ArrowDown" && !typing); return; }
	if (e.key === "ArrowUp" || (e.key === "Tab" && e.shiftKey)) { e.preventDefault(); move(-1, false, e.key === "ArrowUp" && !typing); return; }
	if (!typing && (e.key === "ArrowRight" || e.key === "ArrowLeft") && twistFocused(e.key === "ArrowRight")) { e.preventDefault(); return; }
	if (!typing && !openConfirm && e.key === "ArrowRight" && e.target.closest?.(".rail-list .item") && !e.target.classList.contains("on")) {
		e.preventDefault();
		e.target.click();
		requestAnimationFrame(() => focusables(document.querySelector(".manager .detail"))[0]?.focus());
		return;
	}
	if (!typing && !openConfirm && e.key === "ArrowRight" && e.target.closest?.(".rail-list") && (!e.target.closest(".sections") || e.target.classList.contains("on"))) {
		e.preventDefault();
		const first = focusables(document.querySelector(".manager .detail"))[0];
		if (first) { first.focus(); return; }
	}
	if (!typing && !openConfirm && e.key === "ArrowLeft" && e.target.closest?.(".manager .detail")) {
		const group = e.target.closest(".seg, .chips, .verbs, .tabs, .card-foot, .confirm-row, .line");
		if (!group || focusables(group)[0] === e.target) {
			const back = document.querySelector(".manager .rail-list .item.on");
			if (back) { e.preventDefault(); back.focus(); return; }
		}
	}
	if (!typing && e.key === "ArrowRight") { e.preventDefault(); move(1, true); return; }
	if (!typing && e.key === "ArrowLeft") { e.preventDefault(); move(-1, true); return; }
	if (!typing && !e.repeat && /^[0-9]$/.test(e.key)) {
		const target = scope()?.querySelector(`[data-key="${e.key}"]:not([disabled])`);
		if (target) { e.preventDefault(); target.focus(); target.click(); }
	}
});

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

// Keyboard and gamepad keep a place on the page: when a change takes away the element that had the focus (a removed
// chip, a closed picker, an inline confirm, a rename), the focus goes to the card's first choice again.
new MutationObserver(() => {
	if (store.open && document.activeElement === document.body) {
		requestAnimationFrame(() => { if (store.open && document.activeElement === document.body) focusFirst(); });
	}
}).observe(mount, { childList: true, subtree: true });
