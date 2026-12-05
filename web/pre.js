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
