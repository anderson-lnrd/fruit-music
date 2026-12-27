const fs = require('fs');
const vm = require('vm');
const assert = require('assert');
class Element {
  constructor(tag) { this.tag = tag; this.children = []; this.textContent = ''; this.events = {}; }
  append(...nodes) { this.children.push(...nodes); }
  replaceChildren(...nodes) { this.children = nodes; }
  addEventListener(name, cb) { this.events[name] = cb; }
  setAttribute() {}
  focus() {}
  querySelector(tag) { for (const child of this.children) { if (child.tag === tag) return child; const found = child.querySelector(tag); if (found) return found; } return null; }
  all() { return [this, ...this.children.flatMap(c => c.all())]; }
}
const view = new Element('section');
const values = {'leonida-playlists-v1': JSON.stringify({playlists:[{name:'Favoritas',tracks:['Faixa antiga']}]})};
const document = {getElementById: () => view, createElement: tag => new Element(tag)};
const radio = {tracks:[['Uma faixa','Um artista',123]],hashes:{'42':0}};
const calls = [];
const phone = {call: async (name, ...args) => { calls.push({name,args}); return name === 'fruit.radio.current' ? {track_id:42,station_id:12} : 'ok'; }};
const context = {document, localStorage:{getItem:k=>values[k],setItem:(k,v)=>values[k]=v}, fetch:async()=>({ok:true,json:async()=>radio}), window:{phone}, phone, TextEncoder, addEventListener:()=>{}, console};
vm.runInNewContext(fs.readFileSync(require('node:path').join(__dirname,'../runtime/scripts/phone_kit/apps/leonida/app.js'),'utf8'), context);
const click = label => { const el = view.all().find(n => n.tag === 'button' && n.all().some(child => child.textContent === label)); assert(el, `missing: ${label}`); return el.events.click(); };
(async () => {
  await new Promise(resolve=>setImmediate(resolve));
  click('Favoritas');
  assert(view.all().some(n => n.textContent === 'Faixa antiga'));
  await click('+  Adicionar música do rádio');
  const saved = JSON.parse(values['leonida-playlists-v1']);
  assert.strictEqual(saved.playlists[0].tracks[1].title,'Uma faixa');
  assert.strictEqual(saved.playlists[0].tracks[1].track_id,42);
  assert.strictEqual(saved.playlists[0].tracks[1].station_id,12);
  assert.strictEqual(saved.playlists[0].tracks[0],'Faixa antiga');
  click('Uma faixa');
  click('↑  Mover para cima');
  const reordered = JSON.parse(values['leonida-playlists-v1']);
  assert.strictEqual(reordered.playlists[0].tracks[0].title,'Uma faixa');
  assert.strictEqual(reordered.playlists[0].tracks[1],'Faixa antiga');
  await new Promise(resolve=>setImmediate(resolve));
  const sync = calls.filter(c=>c.name === 'fruit.playlists.sync').at(-1).args[0];
  assert.strictEqual(sync.version,1);
  assert.strictEqual(sync.playlists[0].id,reordered.playlists[0].id);
  assert.strictEqual(sync.playlists[0].tracks[0].track_id,42);
  assert.strictEqual(sync.playlists[0].tracks[1].kind,'example');
  console.log('Radio capture and existing playlist preservation: OK');
})().catch(err=>{console.error(err);process.exitCode=1});
