const overlay = "/eighty-shields";
const canvas = document.querySelector("canvas");
const panel = document.querySelector("main");
const status = document.querySelector('[role="status"]');
const loading = document.createElement("output");
loading.textContent = "Loading game files…";
canvas.addEventListener("contextmenu", event => event.preventDefault());

async function download(path) {
	const response = await fetch(path);
	if (!response.ok) throw new Error(`Could not load ${path} (HTTP ${response.status})`);
	return response;
}

// The game's case-insensitive directory searches must work before the first
// read. MEMFS keeps the size separately from the contents of each file.
function install(FS, index) {
	const pending = new Map();
	for (const group of index.trimEnd().split("\n\n")) {
		const [name, ...lines] = group.split("\n");
		const pack = { name, files: [] };
		for (const line of lines) {
			const space = line.indexOf(" ");
			const size = Number(line.slice(0, space));
			const path = "/game/" + line.slice(space + 1);
			FS.mkdirTree(path.slice(0, path.lastIndexOf("/")));
			FS.create(path).usedBytes = size;
			pack.files.push({ path, size });
			pending.set(path, pack);
		}
	}

	async function unpack({ name, files }) {
		const response = await download("assets/" + name);
		const stream = response.body.pipeThrough(new DecompressionStream("gzip"));
		const data = new Uint8Array(await new Response(stream).arrayBuffer());
		let offset = 0;
		for (const { path, size } of files) {
			FS.writeFile(path, data.subarray(offset, offset + size), { canOwn: true });
			pending.delete(path);
			offset += size;
		}
	}

	return path => {
		const pack = pending.get(path);
		if (!pack) return;
		const timer = setTimeout(() => document.body.append(loading), 400);
		return unpack(pack).finally(() => {
			clearTimeout(timer);
			loading.remove();
		});
	};
}

async function run() {
	const { default: createGame } = await import("./EightyShields.js");
	const [game, index] = await Promise.all([
		createGame({
			canvas,
			noInitialRun: true,
			preRun: [module => { module.ENV.CIV3R_OVERLAY = overlay; }],
		}),
		download("assets.txt").then(response => response.text()),
	]);
	const { FS, IDBFS } = game;
	game.loadAsset = install(FS, index);
	FS.mkdir(overlay);
	FS.mount(IDBFS, { autoPersist: true }, overlay);
	await new Promise((resolve, reject) => {
		FS.syncfs(true, error => error ? reject(error) : resolve());
	});

	// SDL hides the loading panel when it fills the document and resumes
	// Web Audio on the first input if the browser blocks autoplay.
	canvas.focus();
	const code = await game.callMain();
	if (code) throw new Error(`The game exited with code ${code}. See the browser console for details.`);
	status.textContent = "Game closed. Reload to play again.";
}

try {
	if (!WebAssembly.Suspending) {
		throw new Error("This browser lacks WebAssembly Promise Integration (JSPI). Try a current version of Chrome or Firefox.");
	}
	// Two independent copies of the same writable tree can overwrite saves.
	if (navigator.locks) {
		// A tab that just closed can still hold the lock briefly.
		const controller = new AbortController();
		const timer = setTimeout(() => {
			controller.abort(new Error("The game is already open in another tab. Reload this page after closing the other tab."));
		}, 3000);
		await navigator.locks.request("eighty-shields", { signal: controller.signal }, () => {
			clearTimeout(timer);
			return run();
		});
	} else {
		await run();
	}
} catch (error) {
	console.error(error);
	status.textContent = error.message || String(error);
}
document.body.append(panel);
