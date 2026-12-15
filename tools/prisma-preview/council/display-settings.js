// node tools/prisma-preview/council/display-settings.js
// Exercise both copies of the display rules against the mock Controller, including the actual messages sent.
const assert = require("node:assert/strict");
const kit = require("./kit.js");

async function check(width, height, theme) {
	const s = await kit.start({ width, height });
	try {
		const p = s.page;
		p.setDefaultTimeout(5000);
		await p.addInitScript(() => { window.prismaUi = { controls: new EventTarget() }; });
		const accept = () => p.evaluate(() => window.prismaUi.controls.dispatchEvent(
			new CustomEvent("gamepadbuttondown", { detail: { w3cButtonIndex: 0, action: "accept" } })));
		const tab = (name) => p.locator("#root nav.tabs > .tab", { hasText: name }).click();
		const row = (name) => p.locator("#root .fill-rule", { hasText: name });
		const timing = (name) => row(name).locator(".dropdown-trigger");
		const enable = (name) => row(name).locator("[role=switch]").click();
		const inherit = p.locator("#root .fill-list > [role=switch]");
		const reset = p.locator("#root .fill-list [role=alertdialog]");
		const preview = () => reset.locator(".fill-change").evaluateAll((rows) => rows.map((row) =>
			Array.from(row.children, (cell) => cell.innerText)));
		const escape = () => p.evaluate(() => window.dovaReceive({ t: "escape" }));
		const choose = async (name, label) => {
			await timing(name).click();
			await row(name).getByRole("option", { name: label, exact: true }).click();
			assert.equal(await timing(name).innerText(), label);
		};
		const last = () => s.acts().map(JSON.parse).filter((m) => m.t === "act").at(-1);
		const home = (fill, manualFill) => {
			const m = last();
			assert.deepEqual([m.a, m.fill, m.manualFill], ["setFillDisplays", fill, manualFill]);
		};

		await s.open("manager");
		if (theme) await p.evaluate((id) => window.previewTheme(id), theme);
		await tab("Settings");
		await p.click("#root .tab-search");
		await p.locator("#root .gs-field input").fill("fill now");
		await p.locator("#root .gs-list button", { hasText: "Weapon racks" }).click();
		await p.locator("#root .sections .item.on", { hasText: "Displays" }).waitFor();
		assert.equal(await p.locator("#root .fill-rule").count(), 6);
		await p.click('#root .search-filter[aria-label="Close search"]');
		await choose("Weapon racks", "Fill now only");
		assert.deepEqual(last().settings.sorting, { manualFill: 1 });
		await enable("Weapon racks");
		assert.deepEqual(last().settings.sorting, { fillDisplays: 62 });
		assert.equal(await timing("Weapon racks").count(), 0);
		await enable("Weapon racks");
		assert.equal(await timing("Weapon racks").innerText(), "Fill now only");
		await enable("Item plaques");

		await tab("Displays");
		await p.locator("#root .detail [role=switch]", { hasText: "Allow Fill now" }).waitFor();
		await p.click("#root .fill-trigger");
		assert.equal(await inherit.getAttribute("aria-checked"), "true");
		await choose("Mannequins", "Fill now only");
		home(59, 3);
		assert.equal(await inherit.getAttribute("aria-checked"), "false");
		// These show the same timing, but only Mannequins differs from Settings.
		assert.equal(await timing("Weapon racks").innerText(), await timing("Mannequins").innerText());
		assert.equal(await p.locator("#root .fill-local").count(), 1);
		const local = p.locator("#root .fill-local [role=switch]");
		assert.match(await local.getAttribute("aria-label"), /Mannequins.*Changed for this home.*Auto-fill during sorting/);
		assert.match(await local.getAttribute("data-tip"), /Changed for this home.*Auto-fill during sorting/);
		await inherit.click();
		await reset.waitFor();
		assert.deepEqual(await preview(), [["Mannequins", "Auto-fill during sorting"]]);
		await escape();
		await inherit.waitFor();
		home(59, 3);
		await enable("Mannequins");
		home(57, 3);
		await enable("Mannequins");
		home(59, 3);
		await choose("Weapon racks", "Auto-fill during sorting");
		home(59, 2);
		await escape();
		await p.locator("#root .detail [role=switch]", { hasText: "Auto-fill" }).waitFor();
		await p.locator("#root .rail .group", { hasText: "Mannequins" }).click();
		await p.locator("#root .rail .item", { hasText: "Mannequin 3" }).click();
		const redress = p.locator("#root .detail .card-foot button", { hasText: "Redress" });
		await p.locator("#root .detail [role=switch]", { hasText: "Allow Redress" }).waitFor();
		assert.equal(await redress.count(), 1);
		await p.click("#root .fill-trigger");
		await enable("Mannequins");
		assert.equal(await redress.count(), 0);
		await enable("Mannequins");
		assert.equal(await redress.count(), 1);
		await escape();

		await s.narrow();
		await p.click("#root .fill-trigger");
		await timing("Bookshelves").click();
		await escape();
		await p.locator("#root .fill-rule [role=listbox]").waitFor({ state: "detached" });
		await choose("Bookshelves", "Fill now only");
		home(59, 18);
		// Dropping this home's overrides must require an explicit choice on any input device.
		const sent = () => s.acts().map(JSON.parse).filter((m) => m.a === "setFillDisplays").length;
		const before = sent();
		await inherit.focus();
		await accept();
		await reset.waitFor();
		assert.deepEqual(await preview(), [["Weapon racks", "Fill now only"], ["Mannequins", "Auto-fill during sorting"],
			["Bookshelves", "Auto-fill during sorting"]]);
		assert.equal(await reset.locator(":focus").innerText(), "Cancel");
		assert.ok(await reset.evaluate((q) => {
			const list = q.closest(".fill-list").getBoundingClientRect();
			const box = q.getBoundingClientRect();
			return box.top >= list.top && box.bottom <= list.bottom;
		}), "question must stay visible above Cancel");
		await escape();
		await p.locator("#root .fill-list > [role=switch]:focus").waitFor();
		assert.equal(sent(), before);
		assert.equal(await timing("Bookshelves").innerText(), "Fill now only");
		await inherit.click();
		await reset.getByRole("button", { name: "Use default", exact: true }).click();
		await reset.waitFor({ state: "detached" });
		assert.equal(sent(), before + 1);
		home(null, null);
		assert.equal(await timing("Weapon racks").innerText(), "Fill now only");
		assert.equal(await timing("Mannequins").innerText(), "Auto-fill during sorting");
		assert.equal(await timing("Bookshelves").innerText(), "Auto-fill during sorting");
		assert.equal(await timing("Item plaques").count(), 0);
		await inherit.click();
		home(59, 1);
		await inherit.click();
		await reset.waitFor();
		assert.deepEqual(await preview(), []);
		assert.match(await reset.innerText(), /already match/);
		await escape();
		await inherit.waitFor();
		await enable("Item plaques");
		await inherit.click();
		await reset.waitFor();
		assert.deepEqual(await preview(), [["Item plaques", "By hand"]]);
		await escape();
		await inherit.waitFor();
		await escape();
		await p.locator("#root .fill-list").waitFor({ state: "detached" });
		assert.deepEqual(s.errors(), []);
		console.log(`Display settings passed at ${width}x${height} (${theme || "default"})`);
	} finally {
		await s.close();
	}
}

(async () => {
	await check(1920, 1080);
	await check(1280, 720, "nordic");
})().catch((err) => { console.error(err); process.exitCode = 1; });
