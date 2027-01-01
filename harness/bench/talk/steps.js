await hurry()
const until = async (ask, ms) => { for (const end = Date.now() + ms; Date.now() < end; await wait(15)) { const v = await ask(); if (v) return v } }
const go = async to => { await open(to) }
const forward = async () => { throw Error("there is no way forward") }
// A list only counts when it belongs to this page. On YouTube a short film isn't what "video" means.
const listed = async ms => until(async () => { const all = (await results()).filter(x => !x.href.includes("/shorts/") && !/youtube\.com\/(?!watch)/.test(x.href)); return all.length > 1 && all }, ms)
const search = async (site, words, to) => {
  // "A demo of it": what was opened last.
  if (/ (it|this|that)$/i.test(words) && keep.last) { const all = words.replace(/ \w+$/, " " + keep.last); to = to.replace(/([?&/](?:q|search_query|search|k)=)[^&]*/, (_, a) => a + encodeURIComponent(all)); words = all }
  if (site === "youtube" && (await url()).includes("youtube.com")) {
    const was = await url()
    if (await until(async () => { try { await fill("Search", words); return true } catch { return false } }, 1200)) {
      await key("Enter"); if (await until(async () => (await url()) !== was, 800) && await until(async () => (await has("offline")) ? 'off' : false, 1) !== 'off') return
    }
  }
  await open(to)
}
const path = u => u.split(/[?#]/)[0]
const left = (from, to, aim) => to !== from && (path(to) !== path(from) || path(to) === path(aim))
const pick = async (which, instead) => {
  if (instead) { await back(); await wait(150) }
  for (let tries = 0; ; tries++) {
    const at = await url(), all = await listed(8000); if (!all) { if (tries < 1 && at.includes("search")) { await open(at); continue } throw Error("there is no list here") }
    const one = which === 'most' ? all.reduce((a, b) => b.much > a.much ? b : a) : all[+which - 1] ?? all.at(-1)
    try { await press(one.ref) } catch (e) { if (tries < 4) continue; throw e }
    if (await until(async () => left(at, await url(), one.href), 1500)) { keep.last = one.name.split("/").at(-1).trim().slice(0, 60); return one.name }
    if (tries > 2) return one.name
  }
}
