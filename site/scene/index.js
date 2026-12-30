/*
 * The page is complete without this file. It adds the character, and only downloads
 * the 3D part (three.js and everything in this folder) when the browser can draw it.
 */
import { OS } from './computer.js';

const root = document.documentElement;
const picker = document.getElementById('picker');

/* Blood's parts must be running before anything here changes the page they start from. */
const partsReady = () =>
  new Promise((resolve) => {
    const waiting = () => document.querySelector('[data-bw-boot="eager"]:not([data-bw-hydrated])');
    if (!waiting()) return resolve();
    const done = () => {
      watcher.disconnect();
      clearTimeout(timer);
      resolve();
    };
    const watcher = new MutationObserver(() => waiting() || done());
    const timer = setTimeout(done, 4000);
    watcher.observe(document.body, {
      subtree: true,
      attributes: true,
      attributeFilter: ['data-bw-hydrated'],
    });
  });

const press = (k) => picker.querySelector(`[data-k="${k}"]`)?.click();
const pressComputer = (k) => {
  press(k.replace('-intel', ''));
  if (k === 'mac-intel') press(k);
};

/* Offer the visitor's own system first. */
function suggestComputer() {
  if (!OS) return;
  pressComputer(OS);
  const icon = picker.querySelector(`[data-k="${OS}"] svg`).cloneNode(true);
  const name = picker.querySelector(`[data-k="${OS}"]`).textContent;
  document.getElementById('get').replaceChildren(icon, `Get it for ${name}`);
}

/* Before a release, the footer's download links choose the system on this page. */
document
  .querySelectorAll('#fdl a[href^="#"]')
  .forEach((a) => a.addEventListener('click', () => pressComputer(a.dataset.k)));

/* Browsers without `commandfor` still need a hand to open the dialog. */
if (!('commandForElement' in HTMLButtonElement.prototype))
  document.addEventListener('click', (e) => {
    const b = e.target.closest('[commandfor]');
    if (!b) return;
    const dialog = document.getElementById(b.getAttribute('commandfor'));
    if (b.getAttribute('command') === 'close') dialog.close();
    else dialog.showModal();
  });
document
  .getElementById('dlg')
  .addEventListener('click', (e) => e.target === e.currentTarget && e.target.close());

const canDraw = () => Boolean(document.createElement('canvas').getContext('webgl2'));

const flat = () => {
  document.body.classList.add('no3d');
  root.classList.remove('intro');
};

const fonts = () =>
  Promise.race([
    Promise.all(['500 16px Geist', '600 60px Geist'].map((f) => document.fonts.load(f))),
    new Promise((resolve) => setTimeout(resolve, 2500)),
  ]);

if (!canDraw()) {
  flat();
  partsReady().then(suggestComputer);
} else {
  const scene = Promise.all([partsReady().then(suggestComputer), fonts()]).then(() => import('./scene.js'));
  scene.catch((error) => {
    console.error(error);
    flat();
  });
}
