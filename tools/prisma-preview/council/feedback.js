// node tools/prisma-preview/council/feedback.js
// Player flows across menus. Use the page's outbound messages to detect actions on cancel or the wrong target.
const assert = require("node:assert/strict");
const kit = require("./kit.js");

async function check(s) {
	const p = s.page;
	p.setDefaultTimeout(4000);
	await p.addInitScript(() => { window.prismaUi = { controls: new EventTarget() }; });
	const pad = (w3cButtonIndex, action) => p.evaluate((detail) =>
		window.prismaUi.controls.dispatchEvent(new CustomEvent("gamepadbuttondown", { detail })), { w3cButtonIndex, action });
	const root = p.locator("#root");
	const tab = (name) => root.locator(".tabs .tab", { hasText: name }).click();
	const receive = (msg) => p.evaluate((m) => window.dovaReceive(m), msg);
	const esc = () => receive({ t: "escape" });
	const acts = () => s.acts().map(JSON.parse).filter((m) => m.t === "act");
	const answers = () => s.acts().map(JSON.parse).filter((m) => m.t === "answer");
	const dialog = root.getByRole("alertdialog");
	const click = (el, name) => el.getByRole("button", { name, exact: true }).click();
	const searchChord = async () => {
		await p.keyboard.down("k");
		await p.keyboard.press("f");
		await p.keyboard.up("k");
	};
	const checkConfirmation = async () => {
		await dialog.waitFor();
		assert.equal(await dialog.locator(":focus").innerText(), "Cancel");
		const n = answers().length;
		await searchChord();
		await p.keyboard.press("1");  // A detached Sell question would accept this as Yes.
		assert.equal(answers().length, n);
		assert.equal(await root.locator(".inline-ask :focus").innerText(), "Cancel");
		assert.equal(await root.locator(".gs-field input").count(), 0);
	};

	await s.open("home&ultralight=2");
	await p.keyboard.press("5");
	await checkConfirmation();
	await esc();
	await dialog.waitFor({ state: "detached" });
	await searchChord();
	await root.locator(".gs-field input:focus").waitFor();

	// Open Sell between a snapshot's render and its pending passive effects.
	await s.open("home");
	await p.evaluate(async () => {
		window.dovaReceive({ t: "home", data: store.home });
		await Promise.resolve();
		document.querySelector('.home-verbs button[data-key="5"]').click();
	});
	await checkConfirmation();
	// Another update removes the verb. Its question must stay usable without gaining a shortcut for Sell.
	await p.evaluate(() => window.dovaReceive({ t: "home", data: { ...store.home, sell: null } }));
	const fallback = root.locator(".ask");
	assert.equal(await fallback.locator(":focus").innerText(), "Cancel");
	assert.equal(await fallback.locator("[data-key]").count(), 0);
	const beforeDigit = answers().length;
	await p.keyboard.press("1");
	assert.equal(answers().length, beforeDigit);
	await click(fallback, "Cancel");
	assert.equal(answers().at(-1).button, 2);
	await s.open("ask");
	await p.keyboard.press("1");
	assert.equal(answers().at(-1).button, 0, "standalone questions keep their number keys");

	for (const [card, a, verb] of [["container", "setIgnored", "Turn off"], ["mannequinLearned", "setDisplayUsed", "Forget"],
		["shelfLearned", "setDisplayUsed", "Forget"], ["manager", "removeLearned", "Forget"]]) {
		await s.open(card);
		if (card === "manager") {
			await root.locator(".rail-list .item", { hasText: "End Table" }).click();
			await root.locator(".detail [data-learned]").click();
		}
		const trigger = root.locator(card === "manager" ? ".learned-items button" : "[role=switch]").first();
		const n = acts().length;
		await trigger.click();
		await checkConfirmation();
		assert.equal(await root.locator(".win").count(), 1);
		await esc();
		await p.waitForFunction(() => document.activeElement.matches("#root [role=switch], #root .learned-items button"));
		assert.equal(acts().length, n, card + " canceled");
		await trigger.click();
		await click(dialog, verb);
		await dialog.waitFor({ state: "detached" });
		assert.deepEqual(acts().slice(n).map((m) => m.a), [a]);
		if (card === "manager") assert.doesNotMatch(await root.locator(".learned-items").innerText(), /Deathbell/);
		else if (card === "container") assert.equal(await trigger.getAttribute("aria-checked"), "false");
		else assert.equal(await root.locator("[data-learned]").count(), 0);
	}

	const checkHeading = async () => {
		const list = root.locator(".gs-list");
		await list.waitFor();
		await list.evaluate((el) => Promise.all(el.getAnimations().map((animation) => animation.finished)));
		const box = await list.boundingBox();
		const head = await root.locator(".detail .card-head").first().boundingBox();
		const pane = await root.locator(".detail").boundingBox();
		assert.ok(head.y >= pane.y - 1 && head.y + head.height <= box.y + 1, "suggestions must leave the title visible");
		assert.ok(box.x >= pane.x - 1 && box.y + box.height <= pane.y + pane.height + 1, "suggestions must stay in the detail pane");
	};
	// A full mannequin can have an equipped hood and a missing hood. Either search must reveal the exact piece.
	for (const card of ["manager", "spotlight"]) {
		await s.open(card);
		if (card === "manager") {
			await tab("Displays");
			await root.locator(".tab-search").click();
			const field = root.locator(".gs-field input");
			// A fast first H used to switch to Home before focus reached the bar.
			await p.keyboard.type("hood");
			assert.equal(await field.inputValue(), "hood");
			assert.equal(await root.locator(".tab.on .tab-name").innerText(), "Displays");
			const rail = root.locator(".rail-list .item", { hasText: "Mannequin 3" });
			await rail.locator(".pill", { hasText: "Nightingale Hood" }).locator(".mark-empty").waitFor();
			await rail.locator(".pill", { hasText: "Psijic Hood" }).locator(".mark-full").waitFor();
			await checkHeading();
			await pad(13);
			await pad(13);
			assert.match(await root.locator(".gs-list .on").innerText(), /Nightingale Hood/);
			await pad(0, "accept");
		} else {
			await root.locator(".spot-input input").fill("nightingale hood");
			await p.keyboard.press("Enter");
		}
		const hit = root.locator(".detail .piece.landed[data-piece=missing]");
		await hit.waitFor();
		assert.match(await hit.innerText(), /Nightingale Hood/);
		assert.match(await root.locator(".rail-list .item.on").innerText(), /Mannequin 3/);
		if (card === "manager") {
			assert.equal(await root.locator(".gs-field input").inputValue(), "hood");
			assert.equal(await root.locator(".rail-list .item").count(), 2);
		}
		await esc();
		await root.locator(".detail .piece-list").waitFor({ state: "detached" });
		await root.locator(".manager").waitFor();
	}

	// Everywhere must keep the typed comparison and tab counts, even when the pick changes tabs.
	const input = root.locator(".gs-field input");
	for (const from of ["Displays", "Home"]) {
		await s.open("manager");
		await tab(from);
		await root.locator(".tab-search").click();
		if (from === "Displays") {
			await input.fill("golden claw");
			await checkHeading();
		}
		await input.fill("hood");
		await root.locator(".search-filter.scope").click();
		const counts = root.locator(".tabs .tab-count");
		await root.locator(".gs-list button", { hasText: "Nightingale Hood" }).click();
		await root.locator(".detail .piece.landed", { hasText: "Nightingale Hood" }).waitFor();
		assert.equal(await input.inputValue(), "hood");
		assert.deepEqual(await counts.allTextContents(), ["2", "2"]);
		assert.equal(await root.locator(".tab.on .tab-name").innerText(), "Displays");
	}
	// A narrowed browsing rail still shows the selected display. Each piece remains individually reachable.
	await s.open("manager");
	await tab("Displays");
	await root.locator(".rail .group", { hasText: "Mannequins" }).click();
	await root.locator(".rail .item", { hasText: "Mannequin 3" }).click();
	await s.narrow();
	const railBox = await root.locator(".rail-list").boundingBox();
	const selected = await root.locator(".rail .item.on").boundingBox();
	assert.ok(selected.y >= railBox.y - 1 && selected.y + selected.height <= railBox.y + railBox.height + 1);
	await root.locator(".tab-search").click();
	await input.fill("steel");
	// The completion and Tab must follow the choice, not the first hit. Typing keeps the player's case.
	const ghost = root.locator(".gs-ghost");
	assert.equal(await ghost.textContent(), "steel sword");
	for (let i = 0; i < 3; i++) await p.keyboard.press("ArrowDown");
	assert.match(await root.locator(".gs-list button.on").innerText(), /Steel War Axe/);
	assert.equal(await ghost.textContent(), "steel war axe");
	await p.keyboard.press("Tab");
	assert.equal(await input.inputValue(), "Steel War Axe");
	await input.fill("steel");
	const more = root.locator(".gs-list .gs-more");
	assert.match(await more.innerText(), /4 remaining/);
	await pad(12);
	assert.equal(await more.getAttribute("aria-selected"), "true");
	await pad(0, "accept");
	const next = root.locator(".gs-list button.on");
	await next.filter({ hasText: "Steel Plate Boots" }).waitFor();
	assert.equal(await root.locator(".gs-list button").count(), 10);
	const hover = root.locator(".gs-list button").last();
	await hover.hover();
	const background = (el) => getComputedStyle(el).backgroundColor;
	assert.equal(await hover.getAttribute("aria-selected"), "false");
	assert.notEqual(await next.evaluate(background), "rgba(0, 0, 0, 0)");
	assert.notEqual(await next.evaluate(background), await hover.evaluate(background));
	assert.equal(await ghost.textContent(), "steel plate boots");
	await pad(0, "accept");
	await root.locator(".detail .landed", { hasText: "Steel Plate Boots" }).waitFor();
	assert.match(await root.locator(".rail .item.on").innerText(), /Mannequin 5/);
	assert.equal(await input.inputValue(), "steel");

	await s.open("spotlight");
	const spot = root.locator(".spot-input input");
	await spot.fill("steel");
	await p.keyboard.press("ArrowDown");
	assert.match(await root.locator(".spot-row.on").innerText(), /Steel Plate Armor/);
	assert.equal(await ghost.textContent(), "steel plate armor");
	await p.keyboard.press("ArrowRight");
	assert.equal(await spot.inputValue(), "Steel Plate Armor");

	await s.open("manager");
	for (const name of ["Containers", "Displays"]) {
		await tab(name);
		await root.locator(".tab-search").click();
		await root.locator(".gs-field input").fill("zzzxq");
		await root.locator(".rail-empty").waitFor();
		assert.equal(await root.locator(".detail button").count(), 0, "actions left on a filtered-out " + name + " row");
		await esc();
		await root.locator(".rail-list .on").waitFor();
		await esc();
		await root.locator(".tab-search").waitFor();
	}
	// Kind and Status must constrain completions too, including when no rows survive the filter.
	await tab("Displays");
	await root.locator(".tab-search").click();
	for (const [kind, option] of [["Kind", "Weapon racks"], ["Status", "Missing"], ["Status", "Empty"], ["Status", "On it"]]) {
		if (option !== "Empty") await input.fill("hood");
		await click(root, kind);
		if (option === "Missing") assert.ok(await root.locator(".filter-list [role=option]", { hasText: "Available" }).isDisabled());
		await root.locator(".gs-field [role=option]", { hasText: option }).click();
		await esc();
		await input.click();
		if (option === "Empty") await input.fill("hood");
		const hits = root.locator(".gs-list [role=option]:not(.gs-wide)");
		if (kind === "Kind") {
			await root.locator(".rail-empty").waitFor();
			assert.equal(await root.locator(".fill-trigger, .detail button").count(), 0);
			assert.equal(await hits.count(), 0);
			assert.equal(await root.locator(".gs-ghost").textContent(), "hood");
			await click(root, "Clear");
			await root.locator(".gs-field input:focus").waitFor();
			assert.equal(await input.inputValue(), "");
		} else {
			await hits.first().waitFor();
			const on = option === "On it";
			const n = on ? 1 : 2;
			assert.deepEqual(await hits.locator(".where").allInnerTexts(), on ? ["On it"] : ["Missing", "Missing"]);
			assert.equal(await root.locator(".tab.on .tab-count").innerText(), String(n));
			assert.equal(await root.locator(".rail-list .pill").count(), n);
			assert.equal(await root.locator(".rail-list .pill .mark-" + (on ? "full" : "empty")).count(), n);
			await p.keyboard.press("Enter");
			await root.locator(".detail .landed", { hasText: on ? "Psijic Hood" : "Nightingale Hood" }).waitFor();
			assert.equal(await root.locator(".rail-list .item").count(), n);
			await esc();
			await root.locator(".detail .piece-list").waitFor({ state: "detached" });
			assert.equal(await input.inputValue(), "hood");
			await esc();
			await root.locator(".gs-field input:focus").waitFor();
			await esc();
			await root.locator('.search-filter[aria-label="Status"]').waitFor();
		}
	}
	await input.fill("silver circlet");
	await p.keyboard.press("Enter");
	const circlet = root.locator(".detail .landed", { hasText: "Silver Circlet" });
	await circlet.waitFor();
	await s.narrow();
	const row = await circlet.boundingBox();
	const head = await root.locator(".detail .card-head").boundingBox();
	const pane = await root.locator(".detail").boundingBox();
	assert.ok(head.y >= pane.y - 1 && head.y + head.height <= row.y && row.y + row.height <= pane.y + pane.height + 1);
	await input.click();
	await checkHeading();
	await click(root, "Close search");
	// The first category can be a new filter. If the plugin rejects Save, the switch must fall back to Off.
	for (const reject of [true, false]) {
		await s.open("manager");
		await root.locator(".rail-list .item", { hasText: "Sack" }).first().click();
		const pane = root.locator(".detail");
		const storage = pane.locator("[role=switch]").first();
		assert.equal(await storage.getAttribute("aria-checked"), "false");
		const start = acts().length;
		await storage.click();
		await click(pane, "Advanced");
		await pane.locator(".filter-builder .builder-head input").fill("Travel cups");
		await pane.locator(".filter-rows input").first().fill("Tankard");
		if (reject) await p.evaluate(() => {
			const send = window.dovaSend;
			window.dovaSend = (msg) => { if ((typeof msg === "string" ? JSON.parse(msg) : msg).a !== "saveFilter") return send(msg); };
		});
		await click(pane, "Save");
		await pane.locator(".filter-builder").waitFor({ state: "detached" });
		if (!reject) await pane.locator(".chip", { hasText: "Travel cups" }).waitFor();
		assert.equal(await storage.getAttribute("aria-checked"), String(!reject));
		const saved = acts().slice(start).filter((m) => m.a !== "previewFilter");
		assert.deepEqual(saved.map((m) => m.a), reject ? [] : ["saveFilter"]);
		if (!reject) assert.equal(saved[0].enableStorage, true);
	}
	await s.open("manager");
	await tab("Settings");
	await root.locator(".sections .item", { hasText: "Custom filters" }).click();
	for (const name of ["Journals Only", "Scrolls Only"]) {
		await root.locator(".custom-filter", { hasText: name }).click();
		await click(root, "Delete filter");
		const used = name === "Journals Only";
		assert.match(await dialog.innerText(), used ? /Used in 3 places/ : /Nothing uses it/);
		assert.equal(await dialog.getByRole("button", { name: "Delete", exact: true }).count(), used ? 0 : 1);
		await esc();
		await dialog.waitFor({ state: "detached" });
	}
	assert.equal(acts().some((m) => m.a === "deleteFilter"), false);
	await click(root, "Delete filter");
	await click(dialog, "Delete");
	await root.locator(".custom-filter", { hasText: "Scrolls Only" }).waitFor({ state: "detached" });
	assert.equal(acts().at(-1).id, "user.scrolls-only");

	// A picker draft stays local. Down, Down, Space selects Armor. The toolbar stays on Tab.
	for (const gamepad of [false, true]) {
		await s.open("container");
		await click(root, "Add category");
		await root.locator(".picker input.search").fill("arm");
		const before = acts().length;
		if (gamepad) { await pad(13); await pad(13); await pad(0, "accept"); }
		else for (const key of ["ArrowDown", "ArrowDown", "Space"]) await p.keyboard.press(key);
		await root.locator('.picker .opt[aria-checked=true]', { hasText: /^Armor$/ }).waitFor();
		// The draft returns focus to its toggled row after the tree has updated.
		await p.evaluate(() => new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(() => done()))));
		await p.keyboard.press("ArrowUp");
		await p.keyboard.press("ArrowUp");
		await root.locator(".picker input.search:focus").waitFor();
		await p.keyboard.press("Tab");
		await root.locator('[aria-label="Advanced"]:focus').waitFor();
		await esc();
		assert.equal(acts().length, before);
	}

	// On the smallest card both the preview count and pin must remain usable. Check the text, not just its box.
	await s.open("settings");
	await p.evaluate(() => window.previewTheme("nordic"));
	await root.locator(".sections .item", { hasText: "Menus" }).click();
	const dec = root.getByRole("button", { name: "Decrease menu size" });
	for (let i = 0; i < 12 && !(await dec.isDisabled()); i++) await dec.click();
	await p.evaluate(() => window.previewOpen("manager"));
	await tab("Displays");
	await s.narrow();
	await root.locator(".tab-search").click();
	await input.fill("hood");
	await checkHeading();
	const tabs = root.locator(".tabs .tab-name");
	assert.deepEqual(await tabs.evaluateAll((nodes) => nodes.filter((el) => el.scrollWidth > el.clientWidth).map((el) => el.textContent)), []);
	await input.fill("steel");
	await more.click();
	const gauntlets = root.locator(".gs-list button", { hasText: "Steel Plate Gauntlets" });
	assert.deepEqual(await gauntlets.locator(".via-at").allTextContents(), ["· Mannequin 5", "· Mannequin 3"]);
	assert.ok(await gauntlets.locator(".via-at").evaluateAll((nodes) => nodes.every((el) =>
		el.scrollWidth <= el.clientWidth + 1 && el.scrollHeight <= el.clientHeight + 1)), "display numbers hidden");
	await p.evaluate(() => window.previewOpen("container"));
	await root.locator('[aria-label="Add category"]').waitFor();
	await s.narrow();
	await click(root, "Add category");
	await click(root, "Advanced");
	// A new filter starts blank, with no count: choose a category for the preview.
	await root.locator(".category-value .dropdown-trigger").click();
	await root.locator('.category-value .opt[data-id="books"]').click();
	await p.evaluate(() => window.dovaReceive({ t: "escape" }));
	await root.locator("button.filter-count").waitFor();
	const tight = await root.locator(".filter-builder button, .filter-builder input").evaluateAll((nodes) =>
		nodes.filter((b) => {
			const r = b.getBoundingClientRect(), label = b.querySelector(".grow");
			return r.width < 24 || r.height < 24 || (label && label.scrollWidth > label.clientWidth + 1);
		}).map((b) => b.getAttribute("aria-label") || b.innerText));
	assert.deepEqual(tight, []);
	await p.evaluate(() => window.previewOpen("mannequinOutfit"));
	await root.locator(".piece-summary").waitFor();
	await s.narrow();
	assert.ok(await root.locator(".card-head .title").evaluate((el) =>
		el.getBoundingClientRect().height <= parseFloat(getComputedStyle(el).lineHeight) + 1), "mannequin number wrapped");
	for (const open of [false, true]) {
		const summary = root.locator(".piece-summary");
		if (open) await summary.click();
		assert.ok(await summary.evaluate((el) => {
			const [name, counts, arrow] = Array.from(el.children, (x) => x.getBoundingClientRect());
			return name.right <= counts.left + 1 && arrow.right <= el.getBoundingClientRect().right;
		}));
	}

	for (const [key, op] of [["1", "Deposit"], ["2", "SortAll"], ["3", "Restock"]]) {
		await s.open("home");
		assert.match(await root.locator(`[data-key="${key}"]`).innerText(), new RegExp(op.replace("All", " all")));
		await p.keyboard.press(key);
		await root.locator(".win").waitFor({ state: "detached" });
		assert.equal(acts().at(-1).op, op);
	}
	await s.open("homeNoRestock");
	await p.keyboard.press("3");
	await root.locator(".restock-targets").waitFor();
	await s.open("settings&ultralight=2");
	const bind = root.locator(".setting", { hasText: "Deposit" }).first().locator(".keybind button").first();
	const before = acts().length;
	await bind.click();
	await receive({ t: "captured", code: 3 });
	await root.getByText("2 is Sort all's key").waitFor();
	assert.equal(acts().length, before);
	await bind.click();
	await receive({ t: "captured", code: 8 });
	assert.equal(await bind.innerText(), "7");
	assert.deepEqual(acts().at(-1).settings.input, { quickDeposit: 8 });
	assert.deepEqual(s.errors(), []);
}

(async () => {
	const s = await kit.start({ width: 1280, height: 720 });
	try {
		await check(s);
		console.log("Passed confirmations, scoped search, picker navigation, minimum sizes, custom filters, quick keys and rebinding.");
	} finally {
		await s.close();
	}
})().catch((err) => { console.error(err); process.exitCode = 1; });
