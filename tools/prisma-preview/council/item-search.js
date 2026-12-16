// Run with node tools/prisma-preview/council/item-search.js. The same item can be on one display,
// missing from another, or available somewhere in the home. The search result must describe that item.
const assert = require("node:assert/strict");
const kit = require("./kit.js");

async function check(s, card) {
	const p = s.page;
	await s.open(card);
	const manager = card === "manager";
	if (manager) {
		await p.locator("nav.tabs .tab", { hasText: "Displays" }).click();
		await p.click(".tab-search");
	}
	const input = p.locator(manager ? ".gs-field input" : ".spot-input input");
	const rows = p.locator(manager ? "#root .gs-list button" : "#root .spot-row");
	const expect = async (query, destination, mark, tip) => {
		if ((await input.inputValue()) !== query) await input.fill(query);
		const hit = rows.filter({ hasText: destination });
		await hit.locator(".row-status .mark-" + mark).waitFor({ timeout: 2500 });
		const status = hit.locator(".row-status");
		assert.equal(await status.getAttribute("aria-label"), tip, card + " / " + query);
		// The visible label already says Missing or Available. Hover adds the reason or the source.
		const help = tip === "On it" ? "Already on this display" : tip === "Missing" ? "Not on you or in storage" : tip.replace(/^Available · /, "");
		assert.equal(await status.getAttribute("data-tip"), help, card + " / " + query);
		return hit;
	};

	// The preview's third mannequin already has boots and a hood on it, so the display itself is full.
	await expect("mannequin 3", "Mannequin 3", "full", "Used · full · 2 pieces");
	const hood = await expect("nightingale hood", "Mannequin 3", "empty", "Missing");
	assert.equal(await hood.locator(".via-item").textContent(), "Nightingale Hood");
	assert.equal(await hood.locator(".icon-slot img").count(), 1);
	await expect("silver circlet", "Mannequin 3", "partial", "Available · In Armory Chest");
	await expect("fur bracers", "Mannequin 3", "partial", "Available · On you");
	await expect("psijic hood", "Mannequin 3", "full", "On it");
	await expect("psijic hood", "Mannequin 4", "empty", "Missing");
	await expect("wolf queen", "Book Shelf 3", "partial", "Available · On you");

	// Whitepeak Tower. A plaque named after its item and a mannequin wearing just the boots.
	// A case has two slots, with a target assigned only to the second one.
	const base = { used: true, listed: true, loaded: true, here: true, available: true, categories: [], empty: true, holds: "empty" };
	const slot = { ...base, kind: "rack", kindName: "Display case", name: "Glass Case", caseName: "Glass Case", caseRef: "case" };
	const helmet = { name: "Dawnguard Helmet", state: "missing", icon: 1 };
	const data = { serial: 2, cell: 91559, enabled: true, inHome: true, globalFill: 63, kinds: [], outfits: [], rows: [
		{ ...base, ref: "plaque", kind: "item", kindName: "Plaque", name: "Shellbug Helmet", unique: true,
			madeFor: ["Shellbug Helmet"], targets: [{ name: "Shellbug Helmet", state: "missing", icon: 1 }] },
		{ ...base, ref: "man", kind: "mannequin", mannequin: true, kindName: "Mannequin", name: "Mannequin 1", only: true,
			full: true, empty: false, holds: "Dawnguard Heavy Boots", holdsNames: ["Dawnguard Heavy Boots"],
			madeFor: [helmet.name, "Dawnguard Heavy Boots"], pieces: [helmet, { name: "Dawnguard Heavy Boots", state: "on", icon: 3 }] },
		{ ...slot, ref: "left", full: true, empty: false, holds: "Iron Sword", holdsNames: ["Iron Sword"] },
		{ ...slot, ref: "right", madeFor: ["Glass Dagger"], targets: [{ name: "Glass Dagger", state: "have", where: "on you" }] },
	] };
	const send = () => p.evaluate((data) => window.dovaReceive(JSON.stringify({ t: "displays", data })), data);
	await send();
	await expect("glass dagger", "Glass Case", "partial", "Available · On you");
	const plaque = await expect("helmet", "Shellbug Helmet", "empty", "Missing");
	assert.equal((await plaque.textContent()).match(/Shellbug Helmet/g).length, 1);
	assert.doesNotMatch(await plaque.textContent(), /\bempty\b/i);
	await expect("helmet", "Mannequin 1", "empty", "Missing");
	if (manager) {
		await p.click(".search-filter.scope");
		await expect("helmet", "Mannequin 1", "empty", "Missing");
	}
	// Same query and same display fullness after a new snapshot. The piece itself changed.
	Object.assign(helmet, { state: "have", where: "Armory Chest" });
	data.serial++;
	await send();
	await expect("helmet", "Mannequin 1", "partial", "Available · In Armory Chest");
	// Same item, different slots. The first slot's contents cannot hide the second slot's target.
	Object.assign(data.rows[2], { holds: "Glass Dagger", holdsNames: ["Glass Dagger"] });
	data.serial++;
	await send();
	if (manager) await p.click(".search-filter.scope");
	await expect("glass dagger", "slot 1", "full", "On it");
	const slotTwo = await expect("glass dagger", "slot 2", "partial", "Available · On you");
	if (manager) {
		const rail = p.locator("#root .rail-list .item");
		assert.equal(await rail.count(), 1);
		assert.deepEqual(await rail.locator(".slot-item").allTextContents(), ["Glass Dagger"]);
		assert.deepEqual(await rail.locator(".slot-list .pill").allTextContents(), ["Slot 1", "Slot 2"]);
		assert.equal(await p.locator("#root .tab.on .tab-count").textContent(), "1");
		await rows.filter({ hasText: "slot 1" }).click();
		await p.locator("#root .detail [data-display=left] .landed").waitFor({ timeout: 3000 });
		// The same case contributes once to each item status. Applying Available keeps slot 2 alone.
		await p.locator('#root .search-filter[aria-label="Status"]').click();
		const options = p.locator("#root .filter-list [role=option]");
		for (const name of ["All", "On it", "Available"]) assert.equal(await options.filter({ hasText: name }).locator(".num").textContent(), "1");
		await options.filter({ hasText: "Available" }).click();
		await p.evaluate(() => window.dovaReceive({ t: "escape" }));
		await p.locator("#root .search-filter:focus").waitFor({ timeout: 3000 });
		await input.focus();
		await slotTwo.waitFor({ timeout: 3000 });
		assert.equal(await rows.filter({ hasText: "slot 1" }).count(), 0);
		assert.match(await rail.innerText(), /slot 2/i);
		assert.doesNotMatch(await rail.innerText(), /slot 1/i);
	}
	await slotTwo.click({ timeout: 3000 });
	const marked = p.locator("#root .detail [data-display=right] .held.landed");
	await marked.waitFor({ timeout: 3000 });
	assert.equal(await marked.locator(".grow").textContent(), "Glass Dagger");
	assert.equal(await marked.locator(".piece-where").textContent(), "On you");
	assert.equal(await p.locator("#root .detail [data-display=left] .landed").count(), 0);

	// A plaque with only an item name from the game can be highlighted but has no known status.
	await s.open(card);
	if (manager) {
		await p.locator("#root nav.tabs .tab", { hasText: "Displays" }).click();
		await p.click("#root .tab-search");
	}
	await input.fill("golden claw");
	await rows.filter({ hasText: "Dragon Claw Plaque" }).click();
	const target = p.locator("#root .detail .held.landed");
	await target.waitFor({ timeout: 3000 });
	assert.equal(await target.innerText(), "Golden Claw");
	assert.equal(await target.locator(".piece-where").count(), 0);
	assert.deepEqual(s.errors(), []);
}

async function checkLearnedFilters(s) {
	const p = s.page;
	const opt = (name) => p.locator("#root .filter-list [role=option]").filter({ has: p.locator(".grow", { hasText: new RegExp(`^${name}$`) }) });
	// 1. Containers tab: Learned / Not learned filter narrows the rail and suggestions.
	await s.open("manager");
	assert.equal(await p.locator("#root nav.tabs .tab", { hasText: "Learned" }).count(), 0, "Learned tab must be retired");
	await p.click("#root .tab-search");
	await p.click('#root .gs-field .search-filter[aria-label="Learned"]');
	await opt("Learned").click();
	const rail = p.locator("#root .rail-list .item");
	assert.equal(await rail.count(), 1, "Only End Table has learned items");
	assert.match(await rail.first().innerText(), /End Table/);
	await opt("Not learned").click();
	await opt("Learned").click();
	assert.equal(await rail.filter({ hasText: "End Table" }).count(), 0, "Not learned hides End Table");
	assert.ok(await rail.count() > 1, "Not learned keeps containers without learned items");

	// 2. Displays tab: Status filter supports both Learned and Not learned (with and without a query).
	await p.locator("#root nav.tabs .tab", { hasText: "Displays" }).click();
	await p.locator("#root .gs-field input").fill("mannequin");
	await p.click('#root .gs-field .search-filter[aria-label="Status"]');
	await opt("Learned").click();
	assert.ok(await rail.filter({ hasText: "Mannequin 5" }).count() >= 1, "Learned includes Mannequin 5");
	assert.equal(await rail.filter({ hasText: "Mannequin 3" }).count(), 0, "Learned excludes non-learned Mannequin 3");
	await opt("Not learned").click();
	await opt("Learned").click();
	assert.equal(await rail.filter({ hasText: "Mannequin 5" }).count(), 0, "Not learned excludes Mannequin 5");
	assert.ok(await rail.filter({ hasText: "Mannequin 3" }).count() >= 1, "Not learned includes Mannequin 3");

	// 3. Everywhere mode in manager search: Learned / Not learned filters results across tabs.
	await p.evaluate(() => window.dovaReceive({ t: "escape" }));
	await p.click("#root .gs-field .search-filter.scope");
	const gsInput = p.locator("#root .gs-field input");
	await gsInput.fill("mannequin");
	await p.click('#root .gs-field .search-filter[aria-label="Learned"]');
	await opt("Learned").click();
	await p.evaluate(() => window.dovaReceive({ t: "escape" }));
	await gsInput.focus();
	const gsRows = p.locator("#root .gs-list [role=option]");
	assert.ok(await gsRows.filter({ hasText: "Mannequin 5" }).count() >= 1, "Everywhere Learned keeps Mannequin 5");
	assert.equal(await gsRows.filter({ hasText: "Mannequin 3" }).count(), 0, "Everywhere Learned hides Mannequin 3");
	await p.click('#root .gs-field .search-filter[aria-label^="Learned"]');
	await opt("Not learned").click();
	await opt("Learned").click();
	await p.evaluate(() => window.dovaReceive({ t: "escape" }));
	await gsInput.focus();
	assert.equal(await gsRows.filter({ hasText: "Mannequin 5" }).count(), 0, "Everywhere Not learned hides Mannequin 5");
	assert.ok(await gsRows.filter({ hasText: "Mannequin 3" }).count() >= 1, "Everywhere Not learned keeps Mannequin 3");

	// 4. Spotlight stays clean without a standalone filter button.
	await s.open("spotlight");
	assert.equal(await p.locator("#root .spot-filters").count(), 0, "Spotlight should not show a standalone filter button");
	assert.deepEqual(s.errors(), []);
}

(async () => {
	const s = await kit.start({ width: 1280, height: 720 });
	try {
		for (const card of ["spotlight", "manager"]) await check(s, card);
		await checkLearnedFilters(s);
		console.log("Item search and learned filters passed in Spotlight and manager search.");
	} finally {
		await s.close();
	}
})().catch((e) => { console.error(e); process.exitCode = 1; });
