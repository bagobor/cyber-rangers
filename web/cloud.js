// Cloud saves: a player who signs in with Google keeps a copy of every save
// slot in Firestore (users/{uid}/saves/{slot}), so a campaign follows them to
// another browser. The saves in IndexedDB stay the ones the game plays from;
// this file copies them up after each save and down when the player signs in.
// With no project in firebase-config.js the page shows nothing of it.
import config from './firebase-config.js';

const SDK = 'https://www.gstatic.com/firebasejs/13.4.0/';
// Google Identity Services: Google's own sign-in button
const GIS = 'https://accounts.google.com/gsi/client';
// a copy within this many milliseconds of the other counts as the same save
const SAME = 2000;
// saves come in bursts (a turn's autosave, then the player's own): send once
const UPLOAD_DELAY = 3000;

const account = document.getElementById('account');
const signIn = document.getElementById('sign-in');
const who = document.getElementById('account-who');
const note = document.getElementById('account-note');
const signOut = document.getElementById('sign-out');

let api = null;		// the Firebase calls, once loaded
let user = null;
let uploaded = {};	// slot -> the local file time last sent or fetched
let timer = 0;
let busy = Promise.resolve();
let onTitle = false;
let renderButton = null;	// draws Google's button the first time the panel shows

// the game says when the title screen shows
Module.titleShown = (on) => {
	onTitle = !!on;
	show();
};

function show() {
	account.hidden = !(onTitle && api);
	signIn.hidden = !!user;
	who.hidden = signOut.hidden = !user;
	if (user) who.textContent = user.displayName || user.email || 'Signed in';
	if (renderButton && !account.hidden && !signIn.hidden) {
		renderButton();
		renderButton = null;
	}
}

function loadScript(src) {
	return new Promise((resolve, reject) => {
		const s = document.createElement('script');
		s.src = src;
		s.async = true;
		s.onload = resolve;
		s.onerror = reject;
		document.head.appendChild(s);
	});
}

function say(text, error) {
	note.textContent = text;
	note.classList.toggle('error', !!error);
}

function slotDoc(slot) {
	return api.doc(api.db, 'users', user.uid, 'saves', slot);
}

// one sync or upload at a time, in order
function queue(job) {
	busy = busy.then(job).catch((e) => {
		console.warn('cloud saves:', e);
		say('Cloud saves failed: ' + (e.code || e.message), true);
	});
	return busy;
}

// The campaign cycle a save reached, from its header (src/sim/save.cpp:
// "cyber-rangers-save VERSION LEN:HANDLE CYCLE ..."), or -1. The handle's
// length counts UTF-8 bytes, so read the header as bytes.
export function cycleOf(text) {
	const b = new TextEncoder().encode(text.slice(0, 600));
	let i = 0;
	const word = () => {
		const start = i;
		while (i < b.length && b[i] !== 32) ++i;
		return new TextDecoder().decode(b.subarray(start, i++));
	};
	if (word() !== 'cyber-rangers-save' || !/^\d+$/.test(word())) return -1;
	let n = 0;
	for (; i < b.length && b[i] >= 48 && b[i] <= 57; ++i) n = n * 10 + b[i] - 48;
	if (b[i] !== 58) return -1;	// ':'
	i += 1 + n + 1;			// the handle and the space after it
	const cycle = word();
	return /^\d+$/.test(cycle) ? Number(cycle) : -1;
}

// Which copy of a slot to keep when both differ: the longer game, so an old
// campaign is never lost to a fresh start elsewhere; at the same cycle, the
// newer save.
export function keepCloud(c, l) {
	const cc = cycleOf(c.data), lc = cycleOf(l.data);
	if (cc !== lc) return cc > lc;
	return c.savedAt > l.mtime;
}

// Signing in: each slot ends the same here and in the cloud.
async function sync() {
	await Module.started;
	const uid = user && user.uid;
	if (!uid) return;
	say('Syncing saves…');
	const cloud = new Map();
	const snap = await api.getDocs(api.collection(api.db, 'users', uid, 'saves'));
	snap.forEach((d) => {
		const v = d.data();
		if (/^(autosave|quicksave|slot[1-9])$/.test(d.id) && typeof v.data === 'string' && typeof v.savedAt === 'number') cloud.set(d.id, v);
	});
	if (!user || user.uid !== uid) return;
	const local = new Map(Module.saveFiles().map((f) => [f.slot, f]));
	let down = 0, up = 0;
	uploaded = {};
	for (const slot of new Set([...cloud.keys(), ...local.keys()])) {
		const c = cloud.get(slot), l = local.get(slot);
		const same = c && l && (c.data === l.data || Math.abs(c.savedAt - l.mtime) <= SAME);
		if (same) {
			uploaded[slot] = l.mtime;
		} else if (c && (!l || keepCloud(c, l))) {
			Module.putSave(slot, c.data, c.savedAt);
			uploaded[slot] = c.savedAt;
			++down;
		} else {
			await api.setDoc(slotDoc(slot), { data: l.data, savedAt: l.mtime });
			uploaded[slot] = l.mtime;
			++up;
		}
	}
	say(down || up ? `Saves synced: ${down} fetched, ${up} sent` : 'Saves synced');
}

// After a save: send the slots that changed since the last send.
async function upload() {
	clearTimeout(timer);
	timer = 0;
	if (!user) return;
	for (const f of Module.saveFiles()) {
		if (uploaded[f.slot] !== undefined && f.mtime <= uploaded[f.slot]) continue;
		await api.setDoc(slotDoc(f.slot), { data: f.data, savedAt: f.mtime });
		uploaded[f.slot] = f.mtime;
	}
	say('Saves synced');
}

Module.cloudSaved = () => {
	if (!user) return;
	clearTimeout(timer);
	timer = setTimeout(() => queue(upload), UPLOAD_DELAY);
};

// a closed tab or a phone that hides the page: send what is waiting now
document.addEventListener('visibilitychange', () => {
	if (document.visibilityState === 'hidden' && timer) queue(upload);
});

async function start() {
	if (!config || !config.apiKey) return;
	const [app, auth, store] = await Promise.all([
		import(SDK + 'firebase-app.js'),
		import(SDK + 'firebase-auth.js'),
		import(SDK + 'firebase-firestore.js'),
	]);
	const fb = app.initializeApp(config);
	const a = auth.getAuth(fb);
	api = {
		auth: a,
		db: store.getFirestore(fb),
		doc: store.doc,
		collection: store.collection,
		getDocs: store.getDocs,
		setDoc: store.setDoc,
	};
	const failed = (e) => say('Sign-in failed: ' + (e.code || e.message), true);
	// Sign-in goes through Google's own button (Google Identity Services): it hands
	// over an ID token, and Firebase signs in with that. Firebase's popup runs on the
	// project's firebaseapp.com domain, and phones keep that domain's storage apart
	// from this page's, so there it fails with "missing initial state".
	const gis = config.googleClientId
		? await loadScript(GIS).then(() => window.google.accounts.id).catch(() => null)
		: null;
	if (gis) {
		gis.initialize({
			client_id: config.googleClientId,
			callback: (response) => {
				Module.canvas.focus();	// so the keys go on to the game, not Google's button
				say('');
				auth.signInWithCredential(a, auth.GoogleAuthProvider.credential(response.credential)).catch(failed);
			},
			auto_select: false,
			use_fedcm_for_button: true,	// the browser's own account picker where it has one
			itp_support: true,
		});
		renderButton = () => {
			signIn.replaceChildren();
			gis.renderButton(signIn, { type: 'standard', theme: 'filled_black', size: 'medium', text: 'signin_with', shape: 'rectangular', logo_alignment: 'left' });
		};
	} else {
		// Google's script didn't load (blocked, offline): Firebase's popup, which works on computers.
		// The popup must open inside the click itself, or browsers block it.
		document.getElementById('sign-in-popup').addEventListener('click', () => {
			Module.canvas.focus();	// so Enter and Space go on to the game, not this button
			const provider = new auth.GoogleAuthProvider();
			provider.setCustomParameters({ prompt: 'select_account' });
			say('');
			auth.signInWithPopup(a, provider).catch((e) => {
				if (e.code === 'auth/popup-closed-by-user' || e.code === 'auth/cancelled-popup-request') return;
				if (e.code === 'auth/popup-blocked') say('The browser blocked the sign-in window. Allow pop-ups for this page and try again.', true);
				else failed(e);
			});
		});
	}
	signOut.addEventListener('click', () => {
		Module.canvas.focus();
		if (timer) queue(upload);
		if (gis) gis.disableAutoSelect();
		queue(() => auth.signOut(a));
	});
	auth.onAuthStateChanged(a, (u) => {
		user = u;
		uploaded = {};
		show();
		if (u) queue(sync);
		else say('Sign in to keep your saves in the cloud.');
	});
	show();
}

start().catch((e) => console.warn('cloud saves:', e));
