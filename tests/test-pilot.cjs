// Run the exact Luau bridge in memory with a read-only storage double.
const fs = require('node:fs');
const {spawnSync} = require('node:child_process');
const path = require('node:path');
const assert = require('node:assert/strict');
const data = {fruit_records_v1:{version:1,build:'1.0.2.1',items:{}}};
for(let i=1;i<=5;i++){
  const entry={version:1,build:'1.0.2.1',station_id:10,track_id:i+10,sound_ref:100+i,sound_ref_2:200+i};
  data.fruit_records_v1.items['0000000A:0000000'+(10+i).toString(16).toUpperCase()]=entry;
}
const records = data.fruit_records_v1.items;
const fixture=Object.values(records).filter(r=>r.sound_ref && r.sound_ref_2).slice(0,5)
    .map((r,i)=>({kind:'game',track_id:r.track_id,station_id:r.station_id,title:'Song '+i,artist:'Test'}));
assert(fixture.length>=3);
data.fruit_playlists_v1={version:1,playlists:[{id:'fruit-test',name:'Test',tracks:fixture}]};
const hex = n => n.toString(16).toUpperCase().padStart(8,'0');
const key = t => [t.station_id,t.track_id].map(hex).join(':');
const chosen = data.fruit_playlists_v1.playlists.flatMap(p=>p.tracks).find(t=>t.kind==='game' && records[key(t)]);
assert(chosen);
const playlist=data.fruit_playlists_v1.playlists.find(p=>p.tracks.length);
const expected=playlist.tracks.map(t=>{
    const r=records[key(t)];
    assert(r && r.station_id===t.station_id && r.track_id===t.track_id);
    return [key(t),hex(r.sound_ref),hex(r.sound_ref_2)].join(':');
});
function lua(x) {
    if (Array.isArray(x)) return '{'+x.map(lua).join(',')+'}';
    if (x && typeof x==='object') return '{'+Object.entries(x).map(([k,v])=>'['+lua(k)+']='+lua(v)).join(',')+'}';
    return x==null?'nil':JSON.stringify(x);
}
const input = `do
local data = ${lua(data)}
local callbacks, logs, first, tick, unload, answer = {}, {}
local chosen = ${lua(chosen)}
local list, sent, expected = ${lua(playlist)}, {}, ${lua(expected)}
data["fruit_shuffle_"..list.id]=false
local station, sound, t, ped = 0xF3C49B5F, 0, 0, 5
local label, removed = false, false
local actor,off,revision=0x072B3FF4,0,0
local program,lang,hud,hold=list,5,nil,false
local queued, skips, mode, delayed = nil, 0, nil, false
local vise = {
    storage={get=function(k) return data[k] end, set=function(k,v)
        if k=="fruit_playlists_v1" or k=="fruit_records_v1" then data[k]=v return true end
        assert(k=="fruit_shuffle_"..list.id)
        mode=v
        return true
    end},
    log=function(msg) table.insert(logs,msg) end,
    on_tick=function(f) tick=f end,
    on_unload=function(f) unload=f end,
    events={on=function(k,f) callbacks[k]=f end, emit=function(k,v)
        if k=="fruit_music.pilot" and v:sub(1,9)=="language:" then hud=v end
        if k=="fruit_music.plan.track" then table.insert(sent,v) end
        if k=="fruit_music.plan.end" then first=v revision+=1 end
        if k=="fruit_music.pilot" and v:sub(1,5)=="find:" then
            local r=data.fruit_records_v1.items[next(data.fruit_records_v1.items)]
            local token=tonumber(v:match("^find:(%d+):"))
            if v:sub(-8)=="00000001" then callbacks["fruit_music.found"]({token=token,segment=1}) return end
            callbacks["fruit_music.found"]({token=token,alias=if v:sub(-8)=="13F5A293" then 0x13F5A293 else r.track_id,station_id=r.station_id,track_id=r.track_id,sound_ref=r.sound_ref,sound_ref_2=r.sound_ref_2})
        end
        if k=="fruit_music.pilot" and v:sub(1,6)=="queue:" then
            local rev,index,skip,seq=v:match("^queue:(%d+):(%d+):(%d+):(%d+)$")
            queued=tonumber(index)
            assert(program.tracks[queued])
            local event={request=tonumber(seq),revision=tonumber(rev),index=queued,skip=tonumber(skip)}
            if delayed then
                delayed=event
                callbacks["fruit_music.prepared"]({request=event.request-1,revision=event.revision,index=queued,skip=event.skip})
            else callbacks["fruit_music.prepared"](event) end
        elseif k=="fruit_music.pilot" and v=="tick" and not hold then
            callbacks["fruit_music.pilot.ready"]({station=0xF3C49B5F,id=program.id,revision=revision,count=#program.tracks})
        elseif k=="fruit_music.pilot" and v=="remove" then removed=true
        elseif k=="phone_kit.reply" then answer=v end
    end},
    native={available=function() return true end, handle_valid=function(v) return v and v>0 end,
        call=function(name,sig,a,b)
            if name=="PLAYER::PLAYER_PED_ID" then return ped end
            if name=="LOCALIZATION::GET_CURRENT_LANGUAGE" then return lang end
            if name=="PLAYER::_GET_PLAYER_CHARACTER_HASH" then return actor end
            if name=="AUDIO::_TURN_LOCAL_PLAYER_RADIO_OFF" then off+=1 station=0 return end
            if name=="VISE::_TEXT_SET" then label=buffer.readstring(b,0,11)=="Fruit Music" return 1 end
            if name=="AUDIO::_GET_PLAYER_RADIO_STATION_HASH" then return station end
            if name=="AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON" then return true end
            if name=="AUDIO::GET_CURRENT_TRACK_SOUND_NAME" then return sound end
            if name=="AUDIO::_GET_CURRENT_TRACK_TIME" then return t end
            if name=="AUDIO::_GET_CURRENT_TRACK_TIME_REMAINING" then return 200-t end
            if name=="AUDIO::_SKIP_RADIO_STATION_FORWARD" then
                assert(a==station-0x100000000 and b>200-t and b<201-t)
                skips+=1
                return true
            end
            return 0
        end}
}
do
${fs.readFileSync(path.join(__dirname,'../runtime/scripts/fruit_music_radio.luau'),'utf8')}
end
tick(1)
assert(label and first=="v1:1")
for i,entry in ipairs(expected) do assert(sent[i]==entry) end
sound=chosen.track_id
tick(1)
assert(not table.concat(logs):find("clock advanced"))
t=2
tick(1)
assert(table.concat(logs):find("clock advanced"))
callbacks["phone_kit.call"]({app="leonida",id=1,fn="fruit.radio.current"})
tick(0)
assert(answer.ok and answer.v.station_id==chosen.station_id)
callbacks["phone_kit.call"]({app="leonida",id=2,fn="fruit.radio.now"})
tick(0)
assert(answer.ok and answer.v.name=="Fruit Music" and answer.v.source_station_id==chosen.station_id and answer.v.tuned_station_id==station)
for i=2,#list.tracks+1 do
    local item=list.tracks[(i-1)%#list.tracks+1]
    sound=0
    tick(1)
    sound=item.track_id
    tick(1)
    callbacks["phone_kit.call"]({app="leonida",id=i,fn="fruit.radio.current"})
    tick(0)
    assert(answer.ok and answer.v.station_id==item.station_id and answer.v.track_id==item.track_id)
end
local _, transitions = string.gsub(table.concat(logs),"next index=", "")
assert(transitions==#list.tracks and not table.concat(logs):find("out%-of%-order"))
assert(queued==2 and skips==0)
t=199
tick(1)
t=0
tick(1)
tick(0.05)
tick(0.1)
assert(queued==2 and skips==1)
local function play()
    local i=queued
    sound=list.tracks[i].track_id
    t=0
    tick(1)
    return i
end
local function press(b)
    callbacks["fruit_music.control"]({revision=1,button=b})
    tick(0.05)
    tick(0.05)
end
assert(play()==2 and queued==3)
press(1)
assert(skips==2 and play()==1)
press(2)
assert(skips==3 and play()==2)
press(4)
assert(mode==true)
local seen={[2]=true}
local last=2
for i=2,#list.tracks do
    assert(not seen[queued])
    last=play()
    seen[last]=true
end
assert(queued~=last)
press(1)
assert(play()~=last)
press(2)
assert(play()==last)
press(4)
assert(mode==false and queued==last%#list.tracks+1)
-- An accepted jump can leave the same song playing. Retry exactly once.
press(2)
local goal=queued
local count=skips
tick(0.96)
assert(skips==count+1 and queued==goal)
play()
-- The engine may already have the next song cached when previous is requested.
if #list.tracks>2 then
    local cached=queued
    press(1)
    local wanted=queued
    sound=list.tracks[cached].track_id
    tick(0.1)
    count=skips
    tick(0.2)
    assert(queued==wanted and skips==count+1)
    assert(play()==wanted)
end
-- A stale response for the same index cannot release a jump.
count=skips
delayed=true
press(2)
assert(skips==count)
callbacks["fruit_music.prepared"](delayed)
callbacks["fruit_music.prepared"](delayed)
delayed=false
tick(0.05)
assert(skips==count+1)
press(2)
assert(skips==count+1)
play()
assert(skips==count+2)
play()
local beforeExit=skips
ped=6
tick(1)
assert(table.concat(logs):find("player changed"))
unload("reload")
assert(not removed)
station=0
tick(1)
press(2)
assert(skips==beforeExit)
unload("reload")
assert(removed)
local function request(fn,arg)
    callbacks["phone_kit.call"]({app="leonida",fn=fn,id=567,args={arg}})
    tick(0.05)
end
station=0xF3C49B5F
request("fruit.playlists.sync",{version=1,playlists={{id=list.id,name=list.name,tracks={}}}})
assert(off==1 and station==0)
request("fruit.profile")
assert(answer.v.state=="empty" and answer.v.language==5)
list.owner="Jason"
request("fruit.playlists.sync",{version=1,playlists={list}})
request("fruit.profile")
assert(answer.v.actor=="Jason" and answer.v.state=="ready")
assert(hud=="language:5")
lang=0
station=0xF3C49B5F
sound=list.tracks[1].track_id
tick(1)
assert(hud=="language:0")
local second={id="fruit-second",name="Second",owner="Jason",tracks={list.tracks[2],list.tracks[3]}}

local beforeSwitch=#sent
sound=list.tracks[1].track_id
local firstSkips=skips
local function choose(p)
    program=p
    request("fruit.playlists.sync",{version=1,active={Jason=p.id},playlists={list,second}})
    request("fruit.profile")
    assert(answer.v.active==p.id and station==0xF3C49B5F and off==1)
end
hold=true
choose(second)
assert(#sent==beforeSwitch+2)
for i,track in ipairs(second.tracks) do
    assert(sent[beforeSwitch+i]:sub(1,17)==string.format("%08X:%08X",track.station_id,track.track_id))
end
assert(answer.v.state=="pending")
for i=1,9 do tick(1) end
request("fruit.profile")
assert(answer.v.state=="delayed")
hold=false
tick(1)
request("fruit.profile")
assert(answer.v.state=="switching" and queued==1 and skips==firstSkips+1)
sound=second.tracks[1].track_id
tick(1)
request("fruit.profile")
assert(queued==2 and answer.v.state=="playing")
sound=second.tracks[1].track_id
sound=0x12345
choose(list)
assert(answer.v.state=="switching" and queued==1 and skips==firstSkips+2)
tick(1)
for i=1,6 do tick(1) end
request("fruit.profile")
assert(answer.v.state=="mismatch" and skips==firstSkips+3)
sound=list.tracks[1].track_id
tick(1)
request("fruit.profile")
assert(answer.v.state=="playing" and queued>1 and list.tracks[queued] and off==1)
if not data["fruit_shuffle_"..list.id] then assert(queued==2) end
local single={id="fruit-one",name="One",owner="Jason",tracks={second.tracks[1]}}
program=single
delayed=true
request("fruit.playlists.sync",{version=1,playlists={single}})
tick(0.1)
assert(queued==1 and skips==firstSkips+3 and delayed.revision==revision)
callbacks["fruit_music.prepared"](delayed)
delayed=false
tick(0.1)
assert(queued==1 and skips==firstSkips+4)
station=0xF7AA5DA0
tick(1)
assert(skips==firstSkips+4)
program=list
request("fruit.playlists.sync",{version=1,playlists={list}})
actor=0xD058819F
station=0xF3C49B5F
tick(1)
request("fruit.profile")
assert(answer.v.actor=="Lucia" and answer.v.active=="" and off==2)
actor=0x072B3FF4
tick(1)
request("fruit.profile")
assert(answer.v.active==list.id)
station=0xF7AA5DA0
request("fruit.playlists.sync",{version=1,playlists={}})
assert(off==2)
local r=data.fruit_records_v1.items[next(data.fruit_records_v1.items)]
request("fruit.catalog.find",{r.track_id})
tick(0.05)
tick(0.05)
assert(answer.ok and answer.v.track_id==r.track_id)
request("fruit.catalog.find",{0x13F5A293})
tick(0.05)
tick(0.05)
assert(answer.ok and answer.v.alias==0x13F5A293 and answer.v.track_id==r.track_id)
request("fruit.catalog.find",{1})
for i=1,36 do tick(0.05) end
assert(answer.ok and answer.v.pending and answer.v.segment and not answer.v.track_id)
print("bridge checks passed")
end
`;
const script = 'parts={}\n'+input.match(/[\s\S]{1,400}/gu)
    .map(chunk=>'table.insert(parts,'+JSON.stringify(chunk)+')\n').join('')+
    'assert(loadstring(table.concat(parts)))()\n';
const r=spawnSync(process.env.LUAU || 'luau',[],{input:script,encoding:'utf8'});
assert.equal(r.status,0,r.stderr);
const errorLine=Number(r.stdout.match(/\]:(\d+):/)?.[1]);
if(errorLine) console.error(input.split('\n').slice(errorLine-3,errorLine+1));
assert.match(r.stdout,/bridge checks passed/,r.stderr);
console.log('Bridge OK, simulated wrap, repeat recovery, skip, previous, shuffle and history:',expected.length);
