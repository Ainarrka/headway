// HeadWay cloud: account, saved data and messages between a person and their close ones.
// Bundled into app/cloud.js by `npm run build:cloud`. The app loads it only when an account is used.
import { initializeApp } from 'firebase/app';
import {
  initializeAuth, indexedDBLocalPersistence, browserLocalPersistence, connectAuthEmulator, onAuthStateChanged,
  createUserWithEmailAndPassword, signInWithEmailAndPassword, sendPasswordResetEmail, signOut as authSignOut,
  reauthenticateWithCredential, EmailAuthProvider, deleteUser,
} from 'firebase/auth';
import {
  initializeFirestore, persistentLocalCache, persistentMultipleTabManager, connectFirestoreEmulator, terminate,
  clearIndexedDbPersistence, waitForPendingWrites, doc, collection, getDoc, getDocs, setDoc, updateDoc, onSnapshot,
  query, where, orderBy, limit, writeBatch, serverTimestamp, Timestamp, arrayUnion, arrayRemove, deleteField,
} from 'firebase/firestore';

let auth, db;
const uid = () => auth.currentUser.uid;
const roomRef = id => doc(db, 'rooms', id);
const within = (p, ms) => Promise.race([p, new Promise((_, no) => setTimeout(() => no({ code: 'offline' }), ms))]);
const msgs = id => collection(db, 'rooms', id, 'messages');

export function init(cfg) {
  const { emulators, ...config } = cfg;
  const app = initializeApp(config);
  auth = initializeAuth(app, { persistence: [indexedDBLocalPersistence, browserLocalPersistence] });
  db = initializeFirestore(app, { localCache: persistentLocalCache({ tabManager: persistentMultipleTabManager() }) });
  if (emulators) {
    connectAuthEmulator(auth, 'http://' + emulators.auth, { disableWarnings: true });
    const [host, port] = emulators.firestore.split(':');
    connectFirestoreEmulator(db, host, +port);
  }
}

/* ---------- account ---------- */
export const onUser = cb => onAuthStateChanged(auth, u => cb(u && { uid: u.uid, email: u.email }));
export const setLang = l => { auth.languageCode = l === 'en' ? 'en' : 'ru'; }; // letters from Firebase
export const signUp = (email, pass) => createUserWithEmailAndPassword(auth, email, pass);
export const signIn = (email, pass) => signInWithEmailAndPassword(auth, email, pass);
export const drop = () => authSignOut(auth);
export const reset = email => sendPasswordResetEmail(auth, email);


/** Signs out and removes this account's cached data from the device. Fails if something is not saved yet. */
export async function signOut() {
  await within(waitForPendingWrites(db), 6000);
  await authSignOut(auth);
  await wipe();
}
async function wipe() {
  await terminate(db);
  await clearIndexedDbPersistence(db).catch(() => {}); // another open tab may still hold it
}

/** Deletes the account with its profile, room, messages and code. */
export async function deleteAccount(pass) {
  const u = auth.currentUser;
  await reauthenticateWithCredential(u, EmailAuthProvider.credential(u.email, pass));
  for (const r of (await getDocs(myRooms())).docs) {
    if (r.id === u.uid) {
      for (;;) {
        const part = await getDocs(query(msgs(r.id), limit(400)));
        if (part.empty) break;
        const b = writeBatch(db);
        part.forEach(m => b.delete(m.ref));
        await b.commit();
      }
      const b = writeBatch(db);
      b.delete(r.ref);
      await b.commit();
    } else await leave(r.id);
  }
  const b = writeBatch(db);
  b.delete(doc(db, 'users', u.uid));
  await b.commit();
  await deleteUser(u);
  await wipe();
}

/* ---------- saved data: every value is kept as a JSON string under its own key ---------- */
export const load = async () => (await within(getDoc(doc(db, 'users', uid())), 8000)).data() || null;
export const push = patch => setDoc(doc(db, 'users', uid()), { ...patch, updated: serverTimestamp() }, { merge: true });
/** cb(data, state): state.saved is false while a change waits for the internet. */
export const watch = cb => onSnapshot(doc(db, 'users', uid()), { includeMetadataChanges: true },
  s => cb(s.data() || null, { saved: !s.metadata.hasPendingWrites, local: s.metadata.hasPendingWrites || s.metadata.fromCache }), () => {});

/** Firestore ends a listener for good after an error, for example when it starts a moment before the server has the new room.
 *  Messages and SOS depend on listeners, so an ended one starts again while the same person is signed in. */
const keepListening = (what, onNext) => {
  const me = uid();
  let stop = () => {}, timer, tries = 0, closed = false;
  const start = () => {
    if (closed || !auth.currentUser || uid() !== me) return;
    stop = onSnapshot(what(), s => { tries = 0; onNext(s); }, () => { if (!closed) timer = setTimeout(start, Math.min(30000, 500 * 2 ** tries++)); });
  };
  start();
  return () => { closed = true; clearTimeout(timer); stop(); };
};

/* ---------- close people ---------- */
const myRooms = () => query(collection(db, 'rooms'), where('members', 'array-contains', uid()));
const shape = d => ({ id: d.id, members: d.data().members, names: d.data().names });
export const onRooms = cb => keepListening(myRooms, s => cb(s.docs.map(shape)));

const ABC = 'ABCDEFGHJKMNPQRSTUVWXYZ23456789'; // no 0/O, 1/I/L
/** Makes a one-time code, valid for a day, that lets one more person into my room. */
export async function makeCode(name) {
  const me = uid(), room = await getDoc(roomRef(me));
  if (!room.exists()) await setDoc(roomRef(me), { members: [me], names: { [me]: name } });
  const code = [...crypto.getRandomValues(new Uint32Array(8))].map(n => ABC[n % ABC.length]).join('');
  await setDoc(doc(db, 'invites', code), { room: me, until: Timestamp.fromMillis(Date.now() + 24 * 3600e3) });
  return code;
}
export async function join(raw, name) {
  const code = raw.toUpperCase().replace(/[^A-Z0-9]/g, '');
  if (code.length !== 8) throw { code: 'bad-code' };
  const inv = await getDoc(doc(db, 'invites', code));
  if (!inv.exists() || inv.data().until.toMillis() < Date.now()) throw { code: 'bad-code' };
  if (inv.data().room === uid()) throw { code: 'own-code' };
  const b = writeBatch(db);
  b.update(roomRef(inv.data().room), { members: arrayUnion(uid()), ['names.' + uid()]: name, join: code });
  b.delete(inv.ref);
  await b.commit();
}
export const rename = (room, name) => updateDoc(roomRef(room), { ['names.' + uid()]: name });
export const remove = (room, who) => updateDoc(roomRef(room), { members: arrayRemove(who), ['names.' + who]: deleteField() });
export const leave = room => remove(room, uid());

/* ---------- messages ---------- */
/** Sends now, or as soon as the phone is online again. Returns the id and a promise for "the server has it". */
export function send(room, text, kind = 'msg') {
  const ref = doc(msgs(room));
  return { id: ref.id, done: setDoc(ref, { from: uid(), text: text.slice(0, 1000), kind, at: serverTimestamp() }) };
}
export const onMessages = (room, cb) => keepListening(() => query(msgs(room), orderBy('at', 'desc'), limit(60)), s =>
  cb(s.docs.filter(d => !d.metadata.hasPendingWrites).map(d => ({ id: d.id, ...d.data(), at: d.data().at.toMillis() })).reverse()));
