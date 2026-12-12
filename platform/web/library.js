// JSPI suspends the caller only when the pack still has to be fetched.
addToLibrary({
	web_load_asset__deps: ["$UTF8ToString"],
	web_load_asset__async: true,
	web_load_asset: (path, length) => Module["loadAsset"](UTF8ToString(path, length)),
});
