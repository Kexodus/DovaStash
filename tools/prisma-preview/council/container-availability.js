// node tools/prisma-preview/council/container-availability.js
// Recovery from a disabled container, unbuilt furniture and live updates on the same selection.
const assert = require("node:assert/strict");
const kit = require("./kit.js");

async function check(width, height, theme) {
	const s = await kit.start({ width, height });
	try {
		const p = s.page;
		p.setDefaultTimeout(5000);
		await p.addInitScript(() => { window.prismaUi = { controls: new EventTarget() }; });
		const back = () => p.evaluate(() => window.prismaUi.controls.dispatchEvent(
			new CustomEvent("gamepadbuttondown", { detail: { action: "cancel", w3cButtonIndex: 1 } })));
		await s.open("home");
		await p.evaluate((id) => window.previewTheme(id), theme);
		const root = p.locator("#root");
		const rail = (name) => root.locator(".rail-list .item", { hasText: name });
		const detail = root.locator(".detail");
		const recover = detail.getByRole("button", { name: "Recover contents", exact: true });
		const question = root.getByRole("alertdialog");
		const escape = () => p.evaluate(() => window.dovaReceive({ t: "escape" }));
		const update = (label, patch) => p.evaluate(({ label, patch }) => {
			const home = structuredClone(store.home);
			Object.assign(home.containers.find((c) => c.label === label), patch);
			window.dovaReceive({ t: "home", data: home });
		}, { label, patch });
		await p.evaluate(() => {
			const send = window.dovaSend;
			window.recoveries = [];
			window.dovaSend = (text) => {
				const m = JSON.parse(text);
				if (m.a === "recoverContents") window.recoveries.push(m);
				send(text);
			};
		});
		const safe = rail("Bedrooms safe");
		const status = safe.locator(".sub.warn");
		const notices = root.locator(".card .recovery-notice");
		const safeNotice = notices.filter({ hasText: "Bedrooms safe" });
		await safeNotice.waitFor();
		assert.equal(await notices.count(), 1);
		assert.match(await safeNotice.innerText(), /3\sitems to recover/);
		await update("Bedrooms safe", { recoverable: 1 });
		await safeNotice.filter({ hasText: /1\sitem to recover/ }).waitFor();
		await update("Bedrooms safe", { recoverable: 0 });
		await notices.waitFor({ state: "detached" });
		await update("Bedrooms safe", { recoverable: 3 });
		await update("Chest", { available: false, reason: "disabled", wasAvailable: true, recoverable: 10005 });
		const masterNotice = notices.filter({ hasText: "Chest" });
		await masterNotice.waitFor();
		assert.equal(await notices.count(), 2);
		assert.match(await masterNotice.innerText(), /10,005\sitems to recover/);
		// No Open on a disabled master. Sell must keep its quick key, and notices get none.
		assert.deepEqual(await root.locator(".home-verbs kbd.key").allTextContents(), ["1", "2", "3", "5"]);
		assert.equal(await notices.locator("kbd.key").count(), 0);
		await masterNotice.click();
		await detail.locator(".recover-contents:focus").waitFor();
		assert.equal(await rail(/^Chest/).first().getAttribute("aria-current"), "true");
		assert.equal(await question.count(), 0);
		await back();
		await safeNotice.waitFor();
		await update("Chest", { available: true, wasAvailable: false });
		await masterNotice.waitFor({ state: "detached" });
		await safeNotice.press("Enter");
		await detail.locator(".recover-contents:focus").waitFor();
		assert.equal(await safe.getAttribute("aria-current"), "true");
		assert.equal(await question.count(), 0);
		assert.deepEqual(await p.evaluate(() => window.recoveries), []);
		assert.equal(await rail("Knapsack").locator(".sub.warn").innerText(), "Not built yet");
		assert.match(await status.innerText(), /^3\sitems to recover$/);
		await rail("Knapsack").click();
		await detail.locator(".reason", { hasText: "Not built yet" }).waitFor();
		assert.equal(await recover.count(), 0);
		await safe.click();
		await detail.locator(".reason", { hasText: "disabled" }).waitFor();
		assert.match(await detail.innerText(), /Sorting skips this container until it returns/);
		assert.doesNotMatch(await detail.innerText(), /not built yet|\bOpen\b/i);
		assert.ok(await status.evaluate((el) => el.scrollWidth <= el.clientWidth + 1 && el.scrollHeight <= el.clientHeight + 1));
		await detail.locator("button", { hasText: "Remove from setup" }).click();
		await question.waitFor();
		assert.doesNotMatch(await question.innerText(), /Empty to master/);
		await escape();
		await question.waitFor({ state: "detached" });
		await recover.click();
		await question.waitFor();
		assert.match(await question.innerText(), /Move 3\sitems to your inventory\?/);
		assert.match(await question.innerText(), /Bedrooms safe keeps its assignments/);
		assert.equal(await question.locator("button:focus").innerText(), "Cancel");
		await escape();
		await question.waitFor({ state: "detached" });
		await recover.click();
		await question.waitFor();
		await update("Bedrooms safe", { recoverable: 1 });
		await question.waitFor({ state: "detached" });  // never confirm a count that has changed
		assert.match(await status.innerText(), /^1\sitem to recover$/);
		await recover.click();
		await question.waitFor();
		assert.match(await question.innerText(), /Move 1\sitem to your inventory\?/);
		await question.getByRole("button", { name: "Cancel" }).click();
		await update("Bedrooms safe", { recoverable: 0 });
		await recover.waitFor({ state: "detached" });
		assert.deepEqual(await p.evaluate(() => window.recoveries), []);
		await update("Bedrooms safe", { recoverable: 3 });
		await recover.click();
		await question.getByRole("button", { name: "Recover", exact: true }).click();
		await root.locator(".toast", { hasText: "Recovered 3 items to your inventory" }).waitFor();
		await question.waitFor({ state: "detached" });
		await recover.waitFor({ state: "detached" });
		assert.deepEqual(await p.evaluate(() => window.recoveries), [
			{ t: "act", a: "recoverContents", cell: 0x165a7, ref: "Skyrim.esm|0x000A000A", count: 3, close: false },
		]);
		assert.deepEqual(await p.evaluate(() => store.home.containers.find((c) => c.label === "Bedrooms safe").patterns), ["misc.gems"]);
		assert.equal(await safe.getAttribute("aria-current"), "true");
		assert.equal(await status.innerText(), "Previously available");
		await p.evaluate(() => {
			const home = structuredClone(store.home);
			const row = home.containers.find((c) => c.label === "Bedrooms safe");
			row.available = true;
			delete row.wasAvailable;
			delete row.reason;
			window.dovaReceive({ t: "home", data: home });
		});
		await detail.locator("button", { hasText: "Open" }).waitFor();
		assert.equal(await safe.getAttribute("aria-current"), "true");
		assert.equal(await status.count(), 0);
		assert.equal(await detail.locator(".reason").count(), 0);
		assert.equal(await recover.count(), 0);
		await update("Chest", { available: false, reason: "disabled", wasAvailable: true, recoverable: 10005 });
		await root.locator(".rail-list .item", { hasText: /^Chest/ }).first().click();
		await recover.click();
		await question.waitFor();
		assert.match(await question.innerText(), /Move 10,005\sitems to your inventory\?/);
		await update("Chest", { available: true, wasAvailable: false });
		await question.waitFor({ state: "detached" });
		await recover.waitFor({ state: "detached" });
		assert.equal(await p.evaluate(() => window.recoveries.length), 1);
		await back();
		await root.locator(".card .home-verbs").waitFor();
		assert.equal(await notices.count(), 0);
		// Identical recovery counts from identically named containers. Same-area names need
		// numbers, other areas get their names. The long shared label wraps on the card.
		const longName = "Storage cabinet by the alchemy supplies in the back bedroom";
		const saved = await p.evaluate(() => structuredClone(store.home));
		await p.evaluate((label) => {
			const home = structuredClone(store.home);
			const safe = home.containers.find((c) => c.label === "Bedrooms safe");
			Object.assign(safe, { label, area: "Bedrooms", available: false, wasAvailable: true, reason: "disabled", recoverable: 3 });
			home.containers.push({ ...safe, ref: "Skyrim.esm|0x000A000B" },
				{ ...safe, area: "Cellar", ref: "Skyrim.esm|0x000A000C" });
			window.dovaReceive({ t: "home", data: home });
		}, longName);
		await notices.nth(2).waitFor();
		assert.deepEqual(await notices.locator("span:not(.num)").allTextContents(),
			[`1 · Bedrooms · ${longName}`, `2 · Bedrooms · ${longName}`, `Cellar · ${longName}`]);
		assert.ok(await notices.evaluateAll((els) => els.every((el) => el.scrollWidth <= el.clientWidth + 1 && el.scrollHeight <= el.clientHeight + 1)));
		await notices.nth(1).click();
		await detail.locator(".recover-contents:focus").waitFor();
		assert.equal(await p.evaluate(() => store.sel), "Skyrim.esm|0x000A000B");
		assert.match(await root.locator(".rail-list .item.on .name").innerText(), /^2 · Bedrooms · /);
		await recover.click();
		await question.waitFor();
		assert.match(await question.innerText(), /2 · Bedrooms · Storage cabinet/);
		await escape();
		await question.waitFor({ state: "detached" });
		await back();
		await notices.nth(2).waitFor();
		await update(longName, { recoverable: 0 });
		await notices.nth(2).waitFor({ state: "detached" });
		assert.match(await notices.first().locator("span:not(.num)").textContent(), /^2 · Bedrooms · /);
		await p.evaluate((home) => window.dovaReceive({ t: "home", data: home }), saved);
		await notices.first().waitFor({ state: "detached" });
		// The case of the plugin reported by the game can differ from the template's.
		// Open must use the cellar inbox, while the main chest stays the home's master.
		const cellarRef = "ccEEJSSE001-Hstead.esm|0x00000F85";
		await p.evaluate((ref) => {
			const home = structuredClone(store.home);
			const inbox = { ...home.containers[home.masterRow], ref, label: "Cellar chest", extraArea: "ccEEJSSE001-Hstead.esm|0x00000B06",
				extraAreaName: "Cellar", available: true, recoverable: 0 };
			home.containers.push(inbox, { ...inbox, ref: "ccEEJSSE001-Hstead.esm|0x00000F87", master: false, label: "Cellar safe" });
			window.dovaReceive({ t: "home", data: home });
			window.dovaReceive({ t: "open", ctx: { kind: "home", cell: home.cell, ref: ref.toLowerCase() } });
			const send = window.dovaSend;
			window.dovaSend = (text) => {
				const m = JSON.parse(text);
				if (m.a === "browse") window.browsed = m.ref;
				else send(text);
			};
		}, cellarRef);
		const openCellar = root.locator(".home-verbs button", { hasText: "Open Cellar chest" });
		await openCellar.waitFor();
		await update("Cellar chest", { available: false, reason: "disabled", wasAvailable: true, recoverable: 3 });
		await notices.filter({ hasText: "Cellar chest" }).click();
		await detail.locator(".recover-contents:focus").waitFor();
		assert.equal(await rail("Cellar chest").getAttribute("aria-current"), "true");
		assert.equal(await detail.locator("button", { hasText: "Remove from setup" }).count(), 0);
		await detail.locator(".change-master").click();
		await root.locator(".change-list button", { hasText: "Cellar safe" }).waitFor();
		assert.equal(await root.locator(".change-list button").count(), 1);
		await back();
		await recover.waitFor();
		await back();
		await update("Cellar chest", { available: true, wasAvailable: false, recoverable: 0 });
		await openCellar.click();
		assert.equal(await p.evaluate(() => window.browsed), cellarRef);
		assert.deepEqual(s.errors(), []);
		console.log(`Container availability passed at ${width}x${height} (${theme})`);
	} finally {
		await s.close();
	}
}

(async () => {
	await check(1920, 1080, "default");
	await check(1280, 720, "nordic");
})().catch((err) => { console.error(err); process.exitCode = 1; });
