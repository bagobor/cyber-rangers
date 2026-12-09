// Runs inside the module before main(): the save folder lives in IndexedDB,
// so a campaign outlives the tab. The game writes /saves and calls
// FS.syncfs(false) after each save (game_app.cpp); this reads it back first.
Module['preRun'] = Module['preRun'] || [];
Module['preRun'].push(function () {
	FS.mkdir('/saves');
	FS.mount(IDBFS, {}, '/saves');
	addRunDependency('saves');
	FS.syncfs(true, function (err) {
		if (err) console.warn('saves:', err);
		removeRunDependency('saves');
	});
});

// web/cloud.js copies the save files to and from the player's cloud copy
// through these two, since FS lives inside the module.
Module['saveFiles'] = function () {
	const files = [];
	for (const name of FS.readdir('/saves')) {
		const m = /^(autosave|quicksave|slot[1-9])\.crsave$/.exec(name);
		if (!m) continue;
		const path = '/saves/' + name;
		files.push({ slot: m[1], mtime: +FS.stat(path).mtime, data: FS.readFile(path, { encoding: 'utf8' }) });
	}
	return files;
};
Module['putSave'] = function (slot, data, mtime) {
	if (!/^(autosave|quicksave|slot[1-9])$/.test(slot)) return;
	const path = '/saves/' + slot + '.crsave';
	FS.writeFile(path, data);
	FS.utime(path, mtime, mtime);	// the cloud copy's time, so the next sync sees them equal
	FS.syncfs(false, function (err) { if (err) console.warn('saves:', err); });
	Module['_cr_web_saves_changed']();
};
