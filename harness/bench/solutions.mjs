// One script for each task, as a good agent would write it. They prove that every task can be done with the engine,
// and in how little. No model reads or writes them, so they say nothing about how well an agent does.
export const SCRIPTS = {
  cheapest: `await open("/shop"); const k = (await table()).filter(r => r["In stock"] !== "Sold out").sort((a, b) => number(a.Price) - number(b.Price))[0]
await press("Add to basket", {in: k.Product}); return k`,
  contact: `await open("/contact"); await fill("Full name", "Lena Hart"); await fill("Email", "lena@hart.example"); await choose("Topic", "Returns"); await fill("Order date", "2027-02-14")
await fill("Message", "The lid doesn't close."); await tick("Email me a copy"); await tick("Send me news", false); await press("Send message"); return await text()`,
  'highest-order': `await open("/orders"); let best = {v: 0}
for (let p = 1; ; p++) { for (const r of await table()) if (number(r.Total) > best.v) best = {v: number(r.Total), id: r.Order, at: await url()}; if (!(await list({kind: "link"})).some(l => l.name === "Next")) break; await press("Next") }
await open(best.at); await press("Star order " + best.id); return best`,
  booking: `await open("/booking")
for (const d of (await list({kind: "button"})).filter(b => /March/.test(b.name))) { await press(d.name); const t = (await list({kind: "button"})).find(b => /^\\d+:\\d+$/.test(b.name) && !b.off); if (t) { await press(t.name); break } }
await press("Confirm booking"); return await text()`,
  settings: `await open("/settings"); await choose("Language", "Arabic"); await press("Privacy", {kind: "tab"}); await tick("Share usage data", false); await press("Alerts"); await fill("Alert volume", 8); await press("Save changes"); return await text()`,
  reviews: `await open("/product?id=k3"); const n = [...(await text("Reviews")).matchAll(/(\\d) out of 5/g)].map(m => +m[1]); return \`average \${n.reduce((a, b) => a + b) / n.length} of \${n.length} reviews\``,
  address: `await open("/account"); await fill("Email", "test@larkfield.example"); await fill("Password", "blue-kettle-7"); await press("Sign in"); await press("Change address")
await fill("Street", "19 Harbour Road"); await fill("City", "Selby"); await fill("Postcode", "44821"); await press("Save address"); return await text()`,
  reminders: `await open("/reminders"); const r = (await table()).filter(r => r.State === "Unpaid" && number(r.Amount) > 500)
for (const x of r) await press("Mark as reminded", {in: x.Invoice}); return r.length`,
  chart: `await open("/sales"); await picture()`,
  inbox: `await open("/mail"); const all = (await list({kind: "link"})).filter(l => l.href.includes("read?id=")); const out = []
for (const m of all) { await open(m.href); if (/signed up|subscribed/i.test(await text())) out.push(m.name) }
await open("/mail"); for (const n of out) await press("Archive " + n); return out`,
  photos: `const n = {}; for (const r of (await files.csv("dates.csv")).sort((a, b) => a.file < b.file ? -1 : 1)) { n[r.taken] = (n[r.taken] ?? 0) + 1; await files.move("photos/" + r.file, \`photos/\${r.taken}_\${String(n[r.taken]).padStart(2, "0")}.jpg\`) }`,
  sort: `const to = {jpg: "Pictures", png: "Pictures", pdf: "Documents", docx: "Documents", mp3: "Music", zip: "Archives"}; for (const f of await files.list()) { const k = to[f.name.split(".").pop()]; if (k && !f.folder) await files.move(f, k + "/") }`,
  merge: `const out = []; for (const f of await files.list("months")) { const s = {North: 0, South: 0}; for (const r of await files.csv(f)) s[r.shop] += number(r.amount); out.push({month: f.name.slice(0, 7), north: s.North, south: s.South}) }
await files.writeCsv("totals.csv", out)`,
  doubles: `const seen = new Set(); for (const f of await files.list("scans")) { const h = await files.hash(f); if (seen.has(h)) await files.move(f, "doubles/"); seen.add(h) }`,
  'rename-firm': `let n = 0; for (const f of await files.list("docs", {deep: true})) if (!f.folder && !f.path.split("/").includes("archive")) { const t = await files.read(f); if (t.includes("Oakline")) { await files.write(f, t.replaceAll("Oakline", "Fernway")); n++ } } return n`,
  largest: `await files.write("largest.json", (await files.list("stuff", {deep: true})).filter(f => !f.folder).sort((a, b) => b.size - a.size).slice(0, 3).map(f => ({name: f.name, bytes: f.size})))`,
  invoices: `await open("/billing"); const b = (await table()).sort((a, b) => a.Date < b.Date ? 1 : -1).slice(0, 3); const got = []; for (const x of b) got.push(await download("Download", {in: x.Invoice, to: "Invoices/"})); return got`,
  contacts: `await open("/contacts"); for (const c of await files.csv("contacts.csv")) { await press("New contact"); await fill("Name", c.name); await fill("Phone", c.phone); await choose("Group", c.group); await press("Save contact") } return await text()`,
  staff: `await open("/staff"); const all = []; for (;;) { all.push(...(await table()).map(r => ({name: r.Name, team: r.Team, extension: r.Extension}))); if ((await list({kind: "button"})).find(b => b.name === "Next").off) break; await press("Next") }
await files.writeCsv("staff.csv", all); return all.length`,
  prices: `await open("/prices"); const now = new Map((await table()).map(r => [r.Code, number(r.Price)])); const out = (await files.csv("prices.csv")).map(r => ({code: r.code, old: r.price, new: now.get(r.code)})).filter(r => number(r.old) !== r.new).map(r => ({...r, new: r.new.toFixed(2)}))
await files.writeCsv("changed.csv", out); return out.length`,
}
/// What a person reads in the picture of the chart.
export const READ = { chart: 'April, 88 thousand' }
