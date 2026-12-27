(() => {
  // Keep the old key so existing Leonida Music playlists remain available.
  const key = 'leonida-playlists-v1';
  const translations=window.fruitLocales;
  let locale='pt-BR', column=-1, requestedLocale=locale;
  const tr=text=>column<0?text:translations.labels[text]?.[column]??text;
  function applyLocale(){
    if(!translations || locale===requestedLocale)return false;
    locale=requestedLocale;
    column=translations.codes.indexOf(locale);
    document.documentElement.lang=locale;
    if(radioCatalog)library=buildLibrary(radioCatalog);
    return true;
  }
  let radioCatalog = null;
  fetch('radio_tracks.json').then(r => { if (!r.ok) throw new Error('catalog'); return r.json(); }).then(c => { radioCatalog = c; library=buildLibrary(c); updateCard(); }).catch(() => {});
  let data;
  try { data = JSON.parse(localStorage.getItem(key)); } catch (_) { data = null; }
  if (!data || !Array.isArray(data.playlists) || !data.playlists.length) data = { playlists: [{ name: 'Fruit Mix', tracks: [] }] };
  // Stable ids survive rename/reorder and let a station backend identify a playlist.
  let idCounter = 0;
  const usedIds = new Set();
  const newId = () => { let id; do { id = `fruit-${Date.now().toString(36)}-${(++idCounter).toString(36)}`; } while (usedIds.has(id) || data.playlists.some(list => list.id === id)); return id; };
  let migrated = false;
  for (const list of data.playlists) {
    if (typeof list.id !== 'string' || !list.id || usedIds.has(list.id)) { list.id = newId(); migrated = true; }
    usedIds.add(list.id);
  }
  if (migrated) localStorage.setItem(key, JSON.stringify(data));
  let page = 'home', selected = 0, selectedTrack = 0, status = '';
  const view = document.getElementById('view');
  let syncPending = false, syncRunning = false;
  async function syncPlaylists() {
    syncPending = true;
    if (syncRunning || !window.phone || typeof phone.call !== 'function') return;
    syncRunning = true;
    try {
      while (syncPending) {
        syncPending = false;
        // Never send demo placeholders as real tracks; mark their position explicitly.
        const snapshot = {version: 1, active:data.active, playlists: data.playlists.map(list => ({id: list.id, name: list.name, owner:list.owner||'shared', tracks: list.tracks.filter(t=>!t?.pending).map(track => typeof track === 'string' ? {kind: 'example', title: track} : {kind: 'game', title: track.title, artist: track.artist, track_id: track.track_id, station_id: track.station_id})}))};
        if (new TextEncoder().encode(JSON.stringify(snapshot)).length > 24000) throw new Error(tr('A biblioteca excede o limite de sincronização.'));
        await phone.call('fruit.playlists.sync', snapshot);
        syncWarning='';
      }
    } catch (err) {
      syncWarning=tr('Salva só no telefone. ')+tr(String(err.message || err));
      if (window.phone && typeof phone.log === 'function') phone.log('Fruit Music sync: ' + String(err));
    } finally {
      syncRunning=false;
      void profile();
      if(page==='playlist')refreshRadio();
      const warning=document.getElementById('sync-warning');
      if(warning && warning!==view)warning.textContent=syncWarning;
    }
  }
  function save() { localStorage.setItem(key, JSON.stringify(data)); void syncPlaylists(); }
  function el(tag, cls, text) { const node = document.createElement(tag); if (cls) node.className = cls; if (text != null) node.textContent = text; return node; }
  function button(label, action, cls = 'action') { const node = el('button', cls, label); node.type = 'button'; node.addEventListener('click', action); return node; }
  function title(name, subtitle) { view.append(el('h1', '', name)); if (subtitle) view.append(el('p', 'subtitle', subtitle)); }
  function listRow(name, detail, callback, glyph = '♫', option=false) {
    const row = option ? el('div','row') : button('', callback, 'row');
    if(option)row.addEventListener('click',e=>{e.stopPropagation();callback();});
    const copy = el('span', 'row-copy');
    copy.append(el('span', 'row-title', name), el('span', 'row-detail', detail));
    row.append(el('span', 'cover', glyph), copy, el('span', 'chevron', '›')); return row;
  }
  function trackName(track) { return typeof track === 'string' ? track : track.title; }
  async function captureCurrent() {
    const playlist = data.playlists[selected], token=generation;
    status = tr('Consultando o rádio...'); render();
    try {
      if (!window.phone || typeof phone.call !== 'function') throw new Error(tr('Ponte do rádio indisponível.'));
      const result = await phone.call('fruit.radio.current');
      if(token!==generation)return;
      const current=remember({...result,source_station_id:result.station_id});
      if (!current) throw new Error(tr('Faixa não reconhecida no catálogo. Tente outra música.'));
      if (!data.playlists.includes(playlist)) throw new Error(tr('A playlist foi removida.'));
      addTrack(playlist,current,index=>{
        save();go('playlist',tr('Música adicionada à playlist.'),'track-'+index);
      });
      return;
    } catch (err) { if(token!==generation)return; status = err && err.message ? tr(err.message) : tr('Não foi possível identificar a música.'); }
    render();
  }
  // Artist and genre pages are built from the local title catalogue, not audio files.
  // The range guide is editorial for this exact edition. Never use it as proof of a station.
  const shelves=[
    [30,tr('Afrobeats e afro house')],[53,'Country'],[73,'Metal'],[99,tr('House e techno')],
    [127,tr('Urbano latino')],[162,tr('Hip-hop e trap')],[195,tr('Baladas e soft rock')],
    [275,tr('Pop e dance')],[295,'Blues'],[344,tr('R&B, soul e funk')],[359,tr('Sons do mundo')],
    [384,tr('Salsa e tropical')],[418,tr('Jazz e fusion')],[451,tr('Eletrônica e indie')],[525,tr('Hip-hop e trap')],
    [594,tr('Pop e new wave')],[660,'Rock'],[688,tr('Grooves ecléticos')],[705,tr('Kompa e rap haitiano')],
    [719,tr('Reggae e dub')],[721,tr('Sons do mundo')],[737,tr('Clássica')],[741,'Metal'],[751,tr('Hip-hop e trap')],
    [755,tr('Pop e new wave')],[768,tr('Grooves ecléticos')],[770,tr('House e techno')],[772,'Blues'],
    [774,tr('Reggae e dub')],[776,'Rock'],[779,tr('Kompa e rap haitiano')],[780,tr('Hip-hop e trap')],
    [782,tr('Pop e dance')],[783,'Country'],[805,tr('House e techno')],[806,tr('Pop e dance')],
    [810,tr('Hip-hop e trap')],[816,tr('Pop e dance')],[818,tr('Jazz e fusion')],[838,'Programas']
  ];
  let library, trail=[], destination=null, fromSong=false;
  const normalized=s=>s.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLocaleUpperCase(locale);
  const compare=(a,b)=>a.name.localeCompare(b.name,locale,{sensitivity:'base'});
  function buildLibrary(c){
    const hashes=c.tracks.map(()=>[]);
    for(const [h,i] of Object.entries(c.hashes)) hashes[i]?.push(Number(h));
    const known=c.tracks.length===839 && c.tracks[0][0]==='Accuse' && c.tracks[817][1]==='Miles Davis';
    const artists=new Map(),genres=new Map(),songs=[],programs=[];
    function group(map,name,song){
      const key=normalized(name);
      if(!map.has(key))map.set(key,{name,items:[]});
      const entry=map.get(key);
      if(!entry.items.includes(song))entry.items.push(song);
      return entry;
    }
    c.tracks.forEach(([name,credit,seconds],id)=>{
      const genre=known?tr(shelves.find(([end])=>id<=end)[1]):tr('Sem classificação');
      const song={name,credit:credit||tr('Sem crédito'),seconds,id,genre,hashes:hashes[id],artists:[]};
      if(genre===tr('Programas')){programs.push(song);return;}
      songs.push(song);
      song.category=group(genres,genre,song);
      // Preserve group names containing "&" and commas. Split explicit featured credits.
      const [lead,...guests]=song.credit.split(/\s+(?:ft\.?|feat\.?|featuring)\s+/i);
      const names=[lead,...guests.flatMap(x=>x.split(/, | & /))];
      for(const artist of new Set(names.filter(Boolean)))song.artists.push(group(artists,artist,song));
    });
    for(const a of [...artists.values(),...genres.values()])a.items.sort(compare);
    const byId=new Map([...songs,...programs].map(song=>[song.id,song]));
    return {byId,songs:songs.sort(compare),artists:[...artists.values()].sort(compare),
      genres:[...genres.values()].sort(compare),programs:programs.sort(compare)};
  }
  function pushShelf(name,items,type,detail='',letter=false){
    trail.push({name,items,type,detail,letter,index:0,focus:''});go('browse');
  }
  function openLibrary(dest=null){
    destination=dest;trail=[];fromSong=false;
    if(!library){go('home',tr('Catálogo indisponível.'));return;}
    const choices=[
      [tr('Músicas'),library.songs,'songs','♫'],[tr('Artistas'),library.artists,'artist','◉'],
      [tr('Gêneros'),library.genres,'genre','≋'],[tr('Programas'),library.programs,'songs','◍']
    ].filter(x=>x[1].length);
    pushShelf(tr('Acervo'),choices,'menu',dest?tr('Adicionar a ')+dest.name:tr('Descubra hoje o que pagaram pra você gostar amanhã.'));
  }
  function enterSong(song){
    trail.push({name:song.name,type:'detail',song});go('browse');
  }
  function popShelf(){
    const origin=trail.at(-1).trackOrigin;
    trail.pop();
    if(origin && !trail.length){
      destination=null;go('track','',origin);
    }else if(!trail.length)go(destination?'playlist':'home','','acervo');
    else go('browse','',trail.at(-1).focus);
  }
  let duplicate=null, removed=null;
  const catalogIndex=t=>radioCatalog?.hashes[String(t?.catalog_id||t?.track_id)];
  function sameTrack(a,b){
    const id=catalogIndex(a);
    return (Number.isInteger(id) && id===catalogIndex(b)) ||
      (!!a?.track_id && a.track_id===b?.track_id && a.station_id===b.station_id);
  }
  function addTrack(list,item,done){
    const pending=list.tracks.findIndex(t=>t?.pending && sameTrack(t,item));
    if(pending>=0){
      list.tracks[pending]=item;
      done(pending);
      return;
    }
    const append=()=>done(list.tracks.push(item)-1);
    const index=list.tracks.findIndex(t=>sameTrack(t,item));
    if(index<0){append();return;}
    duplicate={list,item,index,append,origin:page};
    go('duplicate','','cancel-repeat');
  }
  function duration(seconds){
    if(!(seconds>0))return '';
    const s=Math.floor(seconds),h=Math.floor(s/3600);
    const two=n=>String(n).padStart(2,'0');
    return (h?h+':'+two(Math.floor(s/60)%60):Math.floor(s/60))+':'+two(s%60);
  }
  const secondsFor=t=>radioCatalog?.tracks[catalogIndex(t)]?.[2]||0;
  function withTime(row,time){
    if(time){
      row.children[2].textContent=time;
      row.children[2].className='duration';
    }
    return row;
  }
  function pendingText(track){
    return track.segment?tr('Pendente · O rádio só encontrou a faixa dentro de um programa.'):tr('Pendente · O rádio ainda não encontrou o áudio da faixa.');
  }
  async function verify(song,btn,message,retry=null){
    const label=btn.textContent;
    if(btn.getAttribute('aria-busy')==='true')return;
    const token=generation;
    btn.setAttribute('aria-busy','true');btn.textContent=tr('Consultando as rádios…');
    try{
      const r=await phone.call('fruit.catalog.find',song.hashes);
      if(token!==generation)return;
      const alias=r?.alias||r?.track_id;
      const known=radioCatalog.hashes[String(r?.track_id)];
      const valid=id=>Number.isInteger(id)&&id>0&&id<=0xffffffff;
      const item={title:song.name,artist:song.credit,catalog_id:song.hashes[0]};
      if(r?.pending===true){
        Object.assign(item,{pending:true,segment:r.segment===true});
      }else{
        if(!song.hashes.includes(alias)||!valid(r?.track_id)||!valid(r.station_id)||(known!=null&&known!==song.id))
          throw new Error(tr('O áudio não corresponde à faixa do acervo.'));
        Object.assign(item,{track_id:r.track_id,station_id:r.station_id,catalog_id:alias});
      }
      if(retry||destination){
        const list=retry||destination;
        if(!allowed(list)||!data.playlists.includes(list))return;
        const finish=index=>{
          save();destination=null;
          go('playlist',item.pending?pendingText(item):retry?tr('Faixa confirmada.'):tr('Música adicionada.'),'track-'+index);
        };
        if(retry){list.tracks[selectedTrack]=item;finish(selectedTrack);}
        else addTrack(list,item,finish);
      }else{frozen=item;fromSong=true;go('choose');}
    }catch(e){message.textContent=tr(e.message)||tr('Não foi possível confirmar a faixa.');}
    finally{btn.removeAttribute('aria-busy');btn.textContent=label;}
  }
  function drawShelf(){
    const shelf=trail.at(-1);
    const {name,items,type,detail,song}=shelf;
    if(type==='detail'){
      const time=duration(song.seconds);
      view.append(el('div','album',song.name.slice(0,1).toUpperCase()));
      title(name,[song.credit,time].filter(Boolean).join(' · '));
      const message=el('p','empty',tr('Sem áudio confirmado, a faixa fica pendente e o rádio a pula.'));
      const btn=button(tr('Adicionar à playlist'),()=>verify(song,btn,message),'action primary');
      btn.id='add-detail';
      view.append(btn,message);
      for(const a of song.artists)view.append(listRow(a.name,tr('Ver artista'),()=>pushShelf(a.name,a.items,'songs',tr('Perfil do artista')),'◉'));
      if(song.category)view.append(listRow(song.genre,tr('Gênero · Curadoria Fruit'),()=>pushShelf(song.genre,song.category.items,'songs',tr('Curadoria Fruit')),'≋'));
      return;
    }
    if(detail===tr('Perfil do artista'))view.append(el('div','album artist-badge',name.slice(0,1).toUpperCase()));
    title(name,detail||items.length+tr(' itens'));
    if(type==='menu'){
      items.forEach(([label,entries,kind,icon],i)=>{
        const row=listRow(label,String(entries.length),()=>{
          shelf.focus='menu-'+i;
          pushShelf(label,entries,kind,kind==='genre'?tr('Curadoria Fruit · estilos aproximados'):entries.length+tr(' no catálogo'),kind==='artist'||label===tr('Músicas'));
        },icon);row.id='menu-'+i;view.append(row);
      });return;
    }
    if(items.length>8){ continuous(shelf);return; }
    items.forEach((item,i)=>view.append(entry(shelf,item,i)));
  }

  function entry(shelf,item,i){
    const sub=item.items?item.items.length+(item.items.length===1?tr(' música'):tr(' músicas')):item.credit;
    const row=listRow(item.name,sub,()=>{
      shelf.index=i;
      if(!shelf.continuous)shelf.focus='entry-'+i;
      if(shelf.type==='songs')enterSong(item);
      else pushShelf(item.name,item.items,'songs',shelf.type==='artist'?tr('Perfil do artista'):tr('Curadoria Fruit'));
    },shelf.type==='songs'?'♫':item.name[0].toUpperCase(),shelf.continuous);
    row.id='entry-'+i;
    row.className='row mix mix-'+(i%5)+(shelf.type==='artist'?' person':'');
    return withTime(row,duration(item.seconds));
  }
  let handleList=null;
  window.phone?.on?.('pad',(b,repeat)=>handleList?.(b,repeat));
  // The installed SDK freezes phone.raw. Leave A and Back to Phone Kit and
  // keep its single focus target on the listbox as rows are recycled.
  const directions={37:'left',38:'up',39:'right',40:'down'};
  window.chrome?.webview?.addEventListener('message',e=>{
    if(e.data?.t==='key' && directions[e.data.vk])handleList?.(directions[e.data.vk],false);
  });
  function continuous(shelf){
    const items=shelf.items, n=items.length, height=59;
    shelf.continuous=true;
    shelf.index??=0;
    const initial=x=>normalized(x.name).match(/^[A-Z]/)?.[0]||'#';
    const letters=new Map();
    items.forEach((x,i)=>{const k=initial(x);if(!letters.has(k))letters.set(k,i);});
    const alphabet=[...letters.keys()];
    const indexed=shelf.letter || n>30;
    const panel=el('div','stream'), list=el('div','viewport'), space=el('div','space');
    const tools=el('div','list-tools'), count=el('span','position'), current=el('strong','section-letter');
    const rail=el('div','index-rail'), markers=new Map();
    tools.append(current,el('span','',indexed?tr('‹  Saltar por letra  ›'):tr('‹  Saltar 6 itens  ›')),count);
    view.append(tools,panel);panel.append(list);list.append(space);
    list.setAttribute('role','listbox');list.setAttribute('aria-label',shelf.name);
    list.setAttribute('tabindex','0');list.setAttribute('autofocus','');
    space.style.height=(height*n)+'px';
    view.classList.add('continuous');
    const back=el('div','back',tr('‹  Voltar'));
    back.addEventListener('click',previous);
    view.querySelector('.back').replaceWith(back);
    if(indexed){
      panel.append(rail);
      for(const k of alphabet){
        const m=el('span','',k);
        m.id='letter-'+k;
        m.addEventListener('click',()=>select(letters.get(k),true));
        rail.append(m);markers.set(k,m);
      }
    }
    const rows=new Map();
    list.addEventListener('click',()=>rows.get(shelf.index)?.click());
    const clamp=i=>Math.max(0,Math.min(n-1,i));
    function paint(){
      const begin=clamp(Math.floor(list.scrollTop/height)-3);
      const end=clamp(Math.ceil((list.scrollTop+list.clientHeight)/height)+3);
      for(const [i,row] of rows)if(i<begin||i>end){row.remove();rows.delete(i);}
      for(let i=begin;i<=end;i++){
        if(!rows.has(i)){
          const row=entry(shelf,items[i],i);
          row.style.top=(height*i)+'px';
          row.setAttribute('role','option');row.setAttribute('tabindex','-1');
          row.setAttribute('aria-posinset',i+1);row.setAttribute('aria-setsize',n);
          rows.set(i,row);space.append(row);
        }
        rows.get(i).setAttribute('aria-selected',String(i===shelf.index));
      }
      const letter=initial(items[shelf.index]);
      for(const [k,m] of markers)m.classList.toggle('here',k===letter);
      current.textContent=indexed?letter:'♫';
      count.textContent=(shelf.index+1)+' / '+n;
      list.setAttribute('aria-activedescendant','entry-'+shelf.index);
      shelf.scroll=list.scrollTop;
    }
    function select(i,jump=false){
      shelf.index=clamp(i);
      const y=shelf.index*height;
      if(jump || y<list.scrollTop)list.scrollTop=y;
      else if(y+height>list.scrollTop+list.clientHeight)list.scrollTop=y+height-list.clientHeight;
      paint();
    }
    function step(dir){
      if(!indexed)return select(shelf.index+6*dir,true);
      const k=alphabet.indexOf(initial(items[shelf.index]));
      select(letters.get(alphabet[(k+dir+alphabet.length)%alphabet.length]),true);
    }
    list.addEventListener('scroll',()=>{
      if(!panel.isConnected)return;
      const y=shelf.index*height;
      if(y+height<=list.scrollTop || y>=list.scrollTop+list.clientHeight)
        shelf.index=clamp(Math.ceil(list.scrollTop/height));
      paint();
    });
    list.scrollTop=shelf.scroll||0;select(shelf.index);
    let last=0, held=0, direction='';
    // The SDK forwards the opening button again after its default action.
    let opening=true;
    queueMicrotask(()=>{opening=false;});
    handleList=(b,repeat)=>{
      if(opening)return;
      if(!['left','right','up','down'].includes(b))return;
      const now=Date.now();
      held=repeat && direction===b && now-last<350 ? held+1:0;last=now;direction=b;
      if(b==='left'||b==='right')step(b==='left'?-1:1);
      else if(!repeat && b==='up' && shelf.index===0)select(n-1,true);
      else if(!repeat && b==='down' && shelf.index===n-1)select(0,true);
      else select(shelf.index+(b==='up'?-1:1)*(held>12?4:held>5?2:1));
    };
  }
  if(!data.active || typeof data.active!=='object')data.active={};
  let actor='', onAir='', airState='', profileBusy=false, activation=0;
  const allowed=list=>!!list && (!list.owner || list.owner==='shared' || list.owner===actor);
  const pref=()=>actor||'shared';
  function stateText(list,detail=false){
    const scope=list.owner && list.owner!=='shared'?list.owner:tr('Compartilhada');
    if(detail && list.tracks.some(t=>t?.track_id&&!t.pending))return scope;
    const state={empty:tr('Vazia'),pending:tr('Ativando…'),blocked:tr('Indisponível'),delayed:tr('Sem confirmação'),ready:'✓ '+tr('Ativa na estação')};
    state.switching=tr('Trocando faixa…');
    state.mismatch=tr('Fora de sincronia');
    state.playing='✓ '+tr('Tocando na Fruit Music');
    return scope+(onAir===list.id && state[airState]?' · '+state[airState]:'');
  }
  function refreshRadio(){
    const btn=document.getElementById('station-choice');
    if(!btn || btn===view)return;
    const list=data.playlists[selected];
    const state=onAir===list?.id?airState:'';
    const waiting=(state==='pending'||state==='switching') && !syncWarning;
    const ready=state==='ready'||state==='playing';
    const retry=state==='blocked'||state==='delayed'||state==='mismatch'||(state==='pending' && syncWarning);
    let label=tr('Definir como playlist da estação');
    if(state==='playing')label='✓ '+tr('Tocando na Fruit Music');
    else if(state==='switching' && waiting)label=tr('Trocando faixa…');
    else if(ready)label='✓ '+tr('Ativa na estação');
    else if(waiting)label=tr('Ativando…');
    else if(retry)label=tr('Tentar ativar de novo');
    if(btn.textContent!==label)btn.textContent=label;
    btn.setAttribute('aria-disabled',String(ready||waiting));
    btn.setAttribute('data-state',ready?'ready':waiting?'pending':'');
    const hint=document.getElementById('station-hint');
    let message=tr('Escolhe o que toca na Fruit Music sem mudar sua sintonia.');
    if(state==='playing')message=tr('A faixa atual faz parte desta playlist.');
    else if(state==='switching')message=tr('Aguardando uma faixa desta playlist no rádio.');
    else if(state==='mismatch')message=tr('A faixa do rádio está fora desta playlist. Tente sincronizar de novo.');
    else if(ready)message=tr('Sintonize a Fruit Music para ouvir.');
    else if(state==='blocked')message=tr('A estação não conseguiu validar todas as faixas.');
    else if(retry)message=tr('A estação ainda não confirmou a troca.');
    if(hint.textContent!==message)hint.textContent=message;
  }
  async function profile(){
    if(profileBusy || !visible || document.hidden || !window.phone?.call)return;
    profileBusy=true;
    const request=activation;
    try{
      const r=await phone.call('fruit.profile');
      if(!r || typeof r.actor!=='string')return;
      const next=['Jason','Lucia'].includes(r.actor)?r.actor:'';
      if(Number.isInteger(r.language)&&r.language>=0)
        requestedLocale=({0:'en',1:'fr',2:'de',4:'es',5:'pt-BR',11:'es'})[r.language]||'en';
      // Defer a language switch while the player edits a name or browses.
      const changedLanguage=page==='home' && applyLocale();
      const change=next!==actor || changedLanguage;
      actor=next;
      if(change || (request===activation && !syncRunning)){
        onAir=r.active;airState=r.state;
      }
      if(change){
        frozen=null;now=null;lastList='';destination=null;fromSong=false;trail=[];
        selected=Math.max(0,data.playlists.findIndex(allowed));go('home');
      }else if(page==='home' || page==='playlist'){
        if(page==='playlist')refreshRadio();
        for(const list of data.playlists){
          const badge=document.getElementById('scope-'+list.id);
          if(badge && badge!==view)badge.textContent=stateText(list,page==='playlist');
        }
      }
    }catch(_){}finally{profileBusy=false;}
  }
  function scopeButton(owner,onChange){
    const text=()=>owner==='shared'?tr('Compartilhada · Jason e Lucia'):tr('Pessoal · ')+owner;
    const toggle=button(text(),()=>{
      if(!actor)return;
      owner=owner==='shared'?actor:'shared';toggle.textContent=text();onChange(owner);
    },'action scope');
    if(!actor){toggle.disabled=true;toggle.textContent=tr('Compartilhada · aguardando personagem');}
    return toggle;
  }
  const presets=[
    'Vice City à noite','Rota de fuga','Sem testemunhas','Som de porta-malas','Dinheiro fácil','Só mais uma volta',
    'Depois do golpe','Alta velocidade','Fim de expediente','Praia sem lei','Corações roubados','Modo avião',
    'Neon na chuva','Vida de luxo','Sexta sem freio','Pista livre','Rádio pirata','Sol no retrovisor',
    'Beijos e boletos','Na mira','Dose dupla','Fita cassete','Som das ruas','Madrugada adentro',
    'Piscina de motel','Chaves do paraíso','Sem destino','Beco sem saída','Dias de glória','Saída de emergência',
    'O último baile','Calor de Leonida','Cinco estrelas','Álibi perfeito','Culpa do DJ','Grave no talo',
    'Tanque na reserva','Coração em obras','Tudo no crédito','Passagem só de ida','Baile na garagem','Lado B',
    'Radar quebrado','Clássicos da estrada','Turno da noite','Sábado de ressaca','Café e gasolina','Segundo round',
    'Solteiros no trânsito','Fora de área','Plano B','Música pra sumir','Teto solar','Promessas de verão',
    'Fora do mapa','Vício de verão','Fim da linha','Maré alta','Vidas paralelas','Bagagem de mão',
    'Ouça e apague','Na contramão','Golpe baixo','Batida perfeita','A conta é sua','Corrida contra o sol',
    'Segunda identidade','Câmera desligada','Chuva de notas','Proibido estacionar','Sem sinal','Meu álibi'
  ];
  function editName(list){
    const rename=!!list;
    title(rename?tr('Renomear playlist'):tr('Nova playlist'));
    let owner=list?.owner||'shared';
    const choices=[...(translations?.names[column]||presets)];
    if(rename && !choices.includes(list.name))choices.unshift(list.name);
    const taken=new Set(data.playlists.filter(allowed).map(l=>l.name));
    const start=rename?choices.indexOf(list.name):Math.max(0,choices.findIndex(n=>!taken.has(n)));
    const pick=el('select','suggestions');
    pick.id='suggestions';pick.setAttribute('aria-label',tr('Nome sugerido'));
    // Extra entries let the Phone Kit select wrap without opening a system pop-up.
    for(const name of [choices.at(-1),...choices,choices[0]])pick.append(el('option','',name));
    pick.selectedIndex=start+1;
    const left=el('span','arrow','‹'),right=el('span','arrow','›');
    const line=el('div','name-wheel'), value=el('strong','suggested-name');
    const cover=el('div','album name-art'), hint=el('p','name-hint');
    const input=el('input','field');input.maxLength=48;input.setAttribute('aria-label',tr('Nome personalizado'));
    function update(){
      if(pick.selectedIndex===0)pick.selectedIndex=choices.length;
      if(pick.selectedIndex>choices.length)pick.selectedIndex=1;
      const name=choices[pick.selectedIndex-1];
      value.textContent=name;input.value=name;
      cover.textContent=name[0].toUpperCase();
      cover.style.setProperty('--hue',String((pick.selectedIndex*37+313)%360));
      hint.textContent=tr('←  Escolher nome  →   ·   ')+pick.selectedIndex+tr(' de ')+choices.length;
    }
    pick.addEventListener('change',update);
    left.addEventListener('click',()=>{pick.selectedIndex--;update();});
    right.addEventListener('click',()=>{pick.selectedIndex++;update();});
    line.append(left,pick,value,right);update();
    function toggleCustom(){
      editing=!editing;line.hidden=editing;input.hidden=!editing;
      pick.toggleAttribute('autofocus',!editing);
      input.toggleAttribute('autofocus',editing);
      const next=button(editing?tr('Usar sugestões'):tr('Digitar outro nome'),toggleCustom,'action custom-name');
      custom.replaceWith(next);custom=next;
      hint.hidden=editing;
      if(editing){input.value='';input.placeholder=tr('Digite um nome');input.focus();}
      else {update();pick.focus();}
    }
    let custom=button(tr('Digitar outro nome'),toggleCustom,'action custom-name');
    input.addEventListener('input',()=>{cover.textContent=input.value.trim()[0]?.toUpperCase()||'♫';});
    let editing=false;input.hidden=true;
    const saveName=button(rename?tr('Salvar nome'):tr('Criar playlist'),()=>{
      const name=(editing?input.value:value.textContent).trim();
      if(!name){input.focus();return;}
      if(rename){list.name=name;save();go('playlist',tr('Nome atualizado.'),'rename');return;}
      const created={id:newId(),name,owner,tracks:[]};
      data.playlists.push(created);selected=data.playlists.length-1;
      if(returnTo==='choose' && frozen)addFrozen(created);
      else {save();go('playlist');}
    },'action primary');
    view.append(cover,line,input,hint);
    if(!rename)view.append(scopeButton(owner,o=>owner=o));
    view.append(saveName,custom);
  }
  function acervoButton(dest){
    const b=button(dest?tr('＋  Adicionar do acervo'):tr('Explorar acervo  ›'),()=>openLibrary(dest),'action discover');
    b.id='acervo';return b;
  }
  let now = null, frozen = null, card, busy = false, visible = true, generation = 0;
  let syncWarning = '', lastList = '', returnTo = 'home';
  const infoFor = id => {
    const i = radioCatalog?.hashes[String(id)];
    return Number.isInteger(i) ? radioCatalog.tracks[i] : null;
  };
  function remember(track) {
    if(!track?.track_id)return null;
    const saved=data.playlists.filter(allowed).flatMap(p=>p.tracks).find(t=>t?.catalog_id && t.track_id===track.track_id && t.station_id===track.source_station_id);
    const info = infoFor(track.track_id)||infoFor(saved?.catalog_id);
    if (!info || !track.source_station_id) return null;
    return { catalog_id:saved?.catalog_id,title:info[0], artist:info[1], track_id:track.track_id, station_id:track.source_station_id };
  }
  function updateCard() {
    if (page !== 'home' || !card) return;
    const current = remember(now);
    const live = now?.state === 'playing' || now?.state === 'waiting';
    const list = data.playlists.find(p=>allowed(p) && p.id===now?.playlist_id);
    card.root.className = live ? 'snitch' : 'snitch idle';
    card.flag.textContent = live ? tr('●  AO VIVO') : tr('EM ESPERA');
    card.station.textContent = live ? [tr(now.name),list?.name].filter(Boolean).join('  ·  ') : 'FRUIT MUSIC';
    card.name.textContent = current?.title || (!now ? tr('Identificando…') : !live ? tr('A gente já estava ouvindo.') :
      now.state==='waiting' ? tr('Aguardando música') : !radioCatalog ? tr('Identificando…') : tr('Faixa não identificada'));
    card.artist.textContent = current?.artist || (live ? ' ' : tr('Ligue o rádio ou os fones para identificar uma música.'));
    card.add.hidden = !current;
    card.add.disabled = !current;
    card.add.setAttribute('aria-label',current ? tr('Adicionar ')+current.title+tr(' à playlist') : tr('Adicionar à playlist'));
  }
  async function identify() {
    if (busy || !visible || document.hidden || page!=='home' || !window.phone?.call) return;
    const token=generation;
    busy=true;
    try {
      const result=await phone.call('fruit.radio.now');
      if (token===generation) now=result;
    } catch (_) { if(token===generation) now={state:'off'}; }
    finally { busy=false; updateCard(); }
  }
  function snitch() {
    const root=el('section','snitch idle'), head=el('div','card-head');
    const wave=el('span','wave');
    wave.setAttribute('aria-hidden','true');
    for(let i=0;i<7;i++) wave.append(el('i'));
    card={root,flag:el('span','live'),station:el('div','station'),name:el('h2','song'),artist:el('p','artist'),
      add:button(tr('＋  Adicionar à playlist'),()=>{
        fromSong=false; frozen=remember(now);
        if(frozen) go('choose');
      },'add-song')};
    head.append(wave,el('strong','','Fruit Snitch'),card.flag);
    root.append(head,card.station,card.name,card.artist,card.add);
    view.append(root);
    updateCard();
    void identify();
  }
  function addFrozen(list) {
    if(!frozen || !allowed(list) || !data.playlists.includes(list)) return;
    addTrack(list,frozen,()=>{
      const notice=frozen.pending?pendingText(frozen):tr('Música adicionada a ')+list.name+'.';
      frozen=null; fromSong=false;lastList=list.id; selected=data.playlists.indexOf(list);
      save(); go('home',notice,'list-'+list.id);
    });
  }
  function trackRow(item,i,list) {
    const row=listRow(trackName(item),typeof item==='string'?tr('Exemplo'):(item.pending?tr('Pendente · '):'')+item.artist,()=>{
      selectedTrack=i; go('track');
    },String(i+1).padStart(2,'0'));
    row.className='row track-row';
    row.id='track-'+i;
    return withTime(row,duration(secondsFor(item)));
  }
  const mixClass=list=>'mix mix-'+(Array.from(list.id).reduce((a,x)=>a+x.charCodeAt(0),0)%5);
  function playlistRow(list,i,choose=false) {
    const n=list.tracks.length;
    const row=listRow(list.name,n+(n===1?tr(' faixa'):tr(' faixas')),()=>{
      if(choose) addFrozen(list);
      else {selected=i;go('playlist');}
    },list.name.trim().slice(0,1).toUpperCase());
    row.className='row '+mixClass(list);
    const exists=choose && list.tracks.some(t=>!t?.pending && sameTrack(t,frozen));
    const badge=el('span','owner',exists?'✓ '+tr('Já está na playlist'):stateText(list));badge.id='scope-'+list.id;
    row.children[1].append(badge);
    row.id='list-'+list.id;
    return row;
  }
  function go(next,message='',focusId='') {
    if(next!=='duplicate')duplicate=null;
    if(next!=='playlist')removed=null;
    if(next==='home')applyLocale();
    page=next;status=message;generation++;render(focusId);
  }
  function previous() {
    if(page==='duplicate'){
      const {origin,list,index}=duplicate;
      go(origin,'',origin==='choose'?'list-'+list.id:origin==='playlist'?'track-'+index:'add-detail');
    }
    else if(page==='browse')popShelf();
    else if(page==='choose' && fromSong){frozen=null;go('browse');}
    else if(page==='track') go('playlist','','track-'+selectedTrack);
    else if(page==='options' || page==='delete')go('playlist','','options');
    else if(page==='new')go(returnTo);
    else if(page==='rename')go('playlist','','rename');
    else if(page==='playlist') go('home','','list-'+data.playlists[selected].id);
    else {frozen=null;go('home');}
  }
  function render(focusId='') {
    handleList=null;
    view.classList?.remove('continuous');
    view.replaceChildren();
    const list=data.playlists[selected];
    if(page!=='home') view.append(button(tr('‹  Voltar'),previous,'back'));
    if(page==='browse')drawShelf();
    else if (page==='home') {
      snitch();
      view.append(acervoButton(null));
      if(status)view.append(el('p','notice',status));
      const head=el('div','section-head');
      head.append(el('h1','',tr('Biblioteca')),el('span','count',String(data.playlists.filter(allowed).length)));
      view.append(head);
      data.playlists.forEach((p,i)=>{if(allowed(p))view.append(playlistRow(p,i));});
      const create=button(tr('＋  Nova playlist'),()=>{returnTo='home';go('new');},'action create');
      view.append(create);
      // Keep the slogan outside the scroll area used by Phone Kit focus navigation.
      const scroll=el('div','home-scroll');
      scroll.append(...Array.from(view.children));
      scroll.addEventListener('focusin',e=>{
        if(e.target===card.add || (e.target.id==='acervo' && card.add.hidden))scroll.scrollTop=0;
      });
      view.replaceChildren(scroll,el('p','campaign',tr('Seu gosto é único. Igual ao de outros 8 milhões.')));
    } else if(page==='duplicate'){
      const {list,item,append,index}=duplicate;
      title(tr('Já está na playlist'),list.name+' · #'+(index+1));
      view.append(el('h2','',item.title),el('p','subtitle',item.artist));
      const cancel=button(tr('Cancelar'),previous,'action primary');
      cancel.id='cancel-repeat';
      view.append(cancel);
      if(!item.pending)view.append(button(tr('Adicionar novamente'),append));
    } else if(page==='choose') {
      title(tr('Adicionar à playlist'),frozen.title+' · '+frozen.artist);
      data.playlists.forEach((p,i)=>{if(allowed(p))view.append(playlistRow(p,i,true));});
      view.append(button(tr('＋  Nova playlist'),()=>{returnTo='choose';go('new');}));
      if(!focusId && lastList)focusId='list-'+lastList;
    } else if(page==='new'||page==='rename') {
      editName(page==='rename'?list:null);
      focusId='suggestions';
    } else if(page==='playlist') {
      if(!allowed(list)){go('home');return;}
      const pending=list.tracks.filter(t=>t?.pending).length;
      const times=list.tracks.map(secondsFor);
      const length=times.every(s=>s>0)?duration(times.reduce((a,b)=>a+b,0)):'';
      const hero=el('div','playlist-head '+mixClass(list)),copy=el('div','playlist-copy');
      const count=list.tracks.length+(list.tracks.length===1?tr(' faixa'):tr(' faixas'));
      const badge=el('p','owner',stateText(list,true));badge.id='scope-'+list.id;
      copy.append(el('h1','',list.name),el('p','subtitle',[count,length,pending?pending+(pending===1?tr(' pendente'):tr(' pendentes')):''].filter(Boolean).join(' · ')),badge);
      hero.append(el('span','cover',Array.from(list.name.trim())[0]?.toUpperCase()||'♫'),copy);
      view.append(hero);
      if(status)view.append(el('p','notice',status));
      const edit=button(tr('Renomear'),()=>go('rename'),'rename');edit.id='rename';
      const actions=el('div','playlist-actions');
      actions.append(edit);view.append(actions);
      if(list.tracks.some(t=>t?.track_id&&!t.pending)){
        const choose=button('',()=>{
          if(choose.getAttribute('aria-disabled')==='true')return;
          activation++;data.active[pref()]=list.id;onAir=list.id;airState='pending';
          save();go('playlist','','station-choice');
        },'action');
        choose.id='station-choice';choose.setAttribute('aria-describedby','station-hint');
        const hint=el('p','station-hint');hint.id='station-hint';hint.setAttribute('role','status');
        actions.append(choose);view.append(hint);refreshRadio();
      }
      view.append(acervoButton(list),button(tr('+  Adicionar música do rádio'),captureCurrent,'action create'));
      const rows=list.tracks.map((track,i)=>trackRow(track,i,list));
      if(removed?.list===list){
        const {index,track}=removed;
        const undo=button(tr('Desfazer remoção')+' · '+trackName(track),()=>{
          list.tracks.splice(index,0,track);removed=null;save();go('playlist','','track-'+index);
        },'action undo');
        undo.id='undo';rows.splice(index,0,undo);
      }
      for(const row of rows)view.append(row);
      if(!list.tracks.length)view.append(el('p','empty',tr('Identifique uma música no Fruit Snitch ou adicione a faixa atual do rádio.')));
      const options=button(tr('Opções da playlist'),()=>go('options'));
      options.id='options';view.append(options);
    } else if(page==='options'){
      title(tr('Opções da playlist'),list.name);
      view.append(scopeButton(list.owner||'shared',owner=>{list.owner=owner;save();}));
      view.append(button(tr('Renomear'),()=>go('rename')),button(tr('Duplicar playlist'),()=>{
        data.playlists.push({owner:list.owner||'shared',name:(list.name.slice(0,39)+tr(' · Cópia')),id:newId(),tracks:list.tracks.map(t=>typeof t==='string'?t:{...t})});
        selected=data.playlists.length-1;save();go('playlist',tr('Playlist duplicada.'));
      }));
      if(data.playlists.filter(allowed).length>1)view.append(button(tr('Excluir playlist'),()=>go('delete'),'action danger'));
    } else if(page==='delete'){
      title(tr('Excluir esta playlist?'),list.name);
      view.append(button(tr('Cancelar'),previous),button(tr('Confirmar exclusão'),()=>{
        for(const key in data.active)if(data.active[key]===list.id)delete data.active[key];
        data.playlists.splice(selected,1);selected=Math.max(0,data.playlists.findIndex(allowed));save();go('home',tr('Playlist excluída.'));
      },'action danger'));
    } else if(page==='track'){
      const track=list.tracks[selectedTrack];
      if(track==null){go('playlist');return;}
      title(trackName(track),typeof track==='string'?tr('Faixa de exemplo'):track.artist);
      const song=typeof track==='object' && library?.byId.get(radioCatalog.hashes[String(track.catalog_id||track.track_id)]);
      if(track.pending && song){
        const message=el('p','empty',pendingText(track));
        const btn=button(tr('Tentar confirmar'),()=>verify(song,btn,message,list),'action primary');
        view.append(btn,message);
      }
      if(song) song.artists.forEach((artist,i)=>{
        const id='artist-'+i;
        const link=listRow(artist.name,tr('Ver artista'),()=>{
          destination=list;fromSong=false;trail=[];
          pushShelf(artist.name,artist.items,'songs',tr('Perfil do artista'));
          trail[0].trackOrigin=id;
        },artist.name[0].toUpperCase());
        link.id=id;link.className='row mix mix-1 person';view.append(link);
      });
      function move(step,label){
        const dest=selectedTrack+step;
        if(!list.tracks[dest])return;
        const row=button(label,()=>{
          [list.tracks[selectedTrack],list.tracks[dest]]=[list.tracks[dest],track];
          selectedTrack=dest;save();go('playlist','','track-'+dest);
        });
        view.append(row);
      }
      move(-1,tr('↑  Mover para cima'));move(1,tr('↓  Mover para baixo'));
      view.append(button(tr('Remover da playlist'),()=>{
        if(onAir===list.id)data.active[pref()]=list.id;
        list.tracks.splice(selectedTrack,1);save();
        removed={list,index:selectedTrack,track};
        go('playlist','','undo');
      },'action danger'));
    }
    const warning=el('p','warning',syncWarning); warning.id='sync-warning';view.append(warning);
    const target=handleList ? view.querySelector('.viewport') : focusId && document.getElementById(focusId);
    if(target && target!==view){target.setAttribute('autofocus','');target.focus();}
    else view.querySelector('button')?.focus();
  }
  function visibility(active){
    visible=active; generation++;
    if(!active)now=null;
    else {void profile();void identify();}
  }
  addEventListener('phone-back',e=>{if(page!=='home'){e.preventDefault();previous();}else visibility(false);});
  addEventListener('pagehide',()=>visibility(false));
  addEventListener('pageshow',()=>visibility(true));
  document.addEventListener?.('visibilitychange',()=>visibility(!document.hidden));
  window.phone?.on?.('open',()=>visibility(true));
  window.phone?.on?.('close',()=>visibility(false));
  window.setInterval?.(identify,1100);
  window.setInterval?.(profile,900);
  void profile();
  render();
  if(window.phone?.emit && window.requestAnimationFrame){
    requestAnimationFrame(()=>requestAnimationFrame(()=>phone.emit('fruit.ui.ready')));
  }
  void syncPlaylists();
})();
