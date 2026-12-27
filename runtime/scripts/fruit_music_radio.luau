-- Fruit Music: capture and native playlist. The player chooses the station.
local pending = {}
local actor, actorClock, desired, availability = "", 1, nil, "empty"
local hudLanguage, pendingTime = nil, 0
local shutdownRadio, search, searchToken = false, nil, 0
local function current_language()
    if not vise.native.available() then return nil end
    local ok,id=pcall(vise.native.call,"LOCALIZATION::GET_CURRENT_LANGUAGE","->i32")
    if ok and type(id)=="number" and id>=0 then return id end
    return nil
end
local function protagonist()
    if not vise.native.available() then return "" end
    local ok,h=pcall(vise.native.call,"PLAYER::_GET_PLAYER_CHARACTER_HASH","i32->u32",0)
    if ok and h==0x072B3FF4 then return "Jason" end
    if ok and h==0xD058819F then return "Lucia" end
    return ""
end
local function permitted(list)
    return not list.owner or list.owner=="shared" or list.owner==actor
end
local function reply(id,ok,value)
    vise.events.emit("phone_kit.reply",{id=id,ok=ok,v=value})
end
vise.events.on("fruit_music.found",function(result)
    if search and type(result)=="table" and result.token==search.token then
        if result.segment==1 then search.segment=true end
        if not search.result and search.allowed[result.alias or result.track_id] and type(result.track_id)=="number" and result.track_id>0 then
            search.result=result
        end
    end
end)
local pending_records = {}
local probe_elapsed = 0
local probe_index = 0
local plan_dirty = true
local pilot, pilot_elapsed, label_set = nil, 0, false
local selected, clock_start, advanced, previous_sound = false, nil, false, nil
local last_ped = nil
local label_attempts = 0
local revision, submitted, last_index = 0, {}, nil

local function locate(program, sound, preferred)
    if preferred and program.tracks[preferred].track_id == sound then return preferred end
    for i, item in ipairs(program.tracks) do
        if item.track_id == sound then return i end
    end
    return nil
end

local function valid_hash(value)
    return type(value) == "number" and value > 0 and value <= 0xffffffff and value % 1 == 0
end

vise.events.on("fruit_music.radio.resolved", function(record)
    if type(record) == "table" and record.version == 1 and record.build == "1.0.2.1" and
        valid_hash(record.station_id) and valid_hash(record.track_id) and
        valid_hash(record.sound_ref) and valid_hash(record.sound_ref_2) then
        table.insert(pending_records, record)
    end
end)

vise.events.on("fruit_music.records.request", function()
    local records = vise.storage.get("fruit_records_v1")
    if type(records) == "table" then vise.events.emit("fruit_music.records.updated", records) end
end)

vise.events.on("phone_kit.call", function(request)
    if type(request) == "table" and request.app == "leonida" and type(request.id) == "number" and
        (request.fn == "fruit.catalog.find" or request.fn == "fruit.profile" or request.fn == "fruit.radio.now" or request.fn == "fruit.radio.current" or request.fn == "fruit.playlists.sync") then
        table.insert(pending, request)
    end
end)

-- Station metadata from GTA-VI-Rich-Presence (GPL-3.0), see ATRIBUICAO.md.
local stations = {
    [0xF3992334] = "AfroBank FM",
    [0xF2082835] = "Back Country Radio",
    [0x5869FB39] = "The Chamber 106.6",
    [0xE3D4F136] = "Circoloco Records Radio",
    [0xA9A65866] = "Cocoteo FM",
    [0xCBC02B72] = "Dirty South Classics",
    [0x6C585BEC] = "Emotion 98.3",
    [0x89290E4E] = "Flash FM",
    [0xBD3EE99F] = "Gloriana Blues Radio",
    [0xBD4F1E73] = "Honey FM",
    [0xEF31C3E4] = "Kaleidoscope FM",
    [0x1E46DD6F] = "Radio La Ola",
    [0x0D1D1DEF] = "Leonida Jazz Radio",
    [0xFD094486] = "Thrillbilly Mud Club Radio",
    [0x2D31AB60] = "Radio On-U",
    [0xCBECB4F9] = "Stockyard FM",
    [0x52D5C2C4] = "Symphony FM",
    [0x914C61B6] = "The Vault",
    [0xCBCA9AA8] = "The Wipe",
    [0xA7E557A1] = "VCRR",
    [0xF7AA5DA0] = "Vice City FM",
    [0xC93A6878] = "V-Rock",
    [0x8AA15692] = "WKTT",
    [0xACBC6409] = "Worldwide FM",
    [0x48548C26] = "Media Player",
    [0xF3C49B5F] = "Fruit Music",
}

local function read_current(preview)
    if not vise.native.available() then return nil, "Rádio indisponível." end
    local call = vise.native.call
    local ok_ped, ped = pcall(call, "PLAYER::PLAYER_PED_ID", "->h")
    if not ok_ped or not vise.native.handle_valid(ped) then return nil, "Personagem indisponível." end
    local ok_veh, veh = pcall(call, "PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, false)
    local radio_on, station = false, 0
    local device = "Rádio do veículo"
    if ok_veh and vise.native.handle_valid(veh) then
        local ok_has, has_radio = pcall(call, "AUDIO::DOES_PLAYER_VEH_HAVE_RADIO", "->b")
        if ok_has and has_radio then
            local ok_on, on = pcall(call, "AUDIO::_GET_ENTITY_RADIO_IS_ON", "h,b->b", veh, false)
            if ok_on then radio_on = on == true end
            local ok_station, hash = pcall(call, "AUDIO::_GET_ENTITY_RADIO_STATION", "h->u32", veh)
            if ok_station and type(hash) == "number" then station = hash end
        end
    end
    if not radio_on then
        local ok_on, on = pcall(call, "AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON", "->b")
        radio_on = ok_on and on == true
        if radio_on then station = 0 device = "Fones" end
    end
    if not radio_on then return nil, "Ligue o rádio do carro ou os fones." end
    if station == 0 then
        local ok_station, hash = pcall(call, "AUDIO::_GET_PLAYER_RADIO_STATION_HASH", "->u32")
        if ok_station and type(hash) == "number" then station = hash end
    end
    if station == 0 then return nil, "Não foi possível identificar a estação." end
    local now = {tuned_station_id=station, name=stations[station] or device, state="waiting"}
    local signed = if station >= 0x80000000 then station - 0x100000000 else station
    local ok_track, track = pcall(call, "AUDIO::GET_CURRENT_TRACK_SOUND_NAME", "i32->u32", signed)
    if not ok_track or not valid_hash(track) then
        if preview then return now end
        return nil, "Nenhuma música identificada nesta estação."
    end
    if station == 0xF3C49B5F then
        local index = pilot and locate(pilot, track, last_index)
        if not index then
            if preview then return now end
            return nil, "Aguarde a faixa do Fruit Music."
        end
        now.playlist_id=pilot.id
        station = pilot.tracks[index].station_id
    end
    if preview then
        now.source_station_id,now.track_id,now.state=station,track,"playing"
        return now
    end
    return {station_id = station, track_id = track}, nil
end

local shuffle, bag, history, cursor = false, {}, {}, 0
local target, direction, button, ack, last_time, retry = nil, 1, nil, nil, nil, 0
local age, manual, prepared, frame = 0, false, false, 0
local serial, deferred, tries, sentAt, lastRemaining, detour = 0,nil,0,nil,nil,nil
local recovery = nil
local function reset_queue()
    recovery=nil
    deferred,tries,sentAt,lastRemaining,detour=nil,0,nil,nil,nil
    bag, history, cursor = {}, {}, 0
    target, direction, button, ack, last_time, retry = nil, 1, nil, nil, nil, 0
    age, manual, prepared = 0, false, false
end

vise.events.on("fruit_music.detached",function()
    shutdownRadio=false
end)
local function invalidate(switching)
    if switching then shutdownRadio=false
    elseif pilot or desired then shutdownRadio=true end
    pilot,selected,last_index,previous_sound,clock_start,advanced=nil,false,nil,nil,nil,false
    reset_queue()
    vise.events.emit("fruit_music.pilot","hide")
end
vise.events.on("fruit_music.unavailable",function(v)
    if type(v)=="table" and v.revision==revision then availability="blocked" invalidate() end
end)

-- Never shut down a different station or remove the selected engine object.
local function silenceFruit()
    if not vise.native.available() then return end
    local call=vise.native.call
    local ok,ped=pcall(call,"PLAYER::PLAYER_PED_ID","->h")
    if not ok or not vise.native.handle_valid(ped) then return end
    local car,veh=pcall(call,"PED::GET_VEHICLE_PED_IS_USING","h,b->h",ped,false)
    if car and vise.native.handle_valid(veh) then
        local known,h=pcall(call,"AUDIO::_GET_ENTITY_RADIO_STATION","h->u32",veh)
        local read,on=pcall(call,"AUDIO::_GET_ENTITY_RADIO_IS_ON","h,b->b",veh,false)
        if known and h==0xF3C49B5F and read and on==true then
            local applied,off=pcall(call,"AUDIO::_TURN_ENTITY_RADIO_OFF","h,b->b",veh,false)
            if not applied or not off then pcall(call,"AUDIO::_TURN_PLAYER_RADIO_OFF","b->",false) end
            return
        end
        if known and h~=0xF3C49B5F and read and on==true then return end
    end
    local known,h=pcall(call,"AUDIO::_GET_PLAYER_RADIO_STATION_HASH","->u32")
    if known and h==0xF3C49B5F then
        local read,on=pcall(call,"AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON","->b")
        if read and on==true then pcall(call,"AUDIO::_TURN_LOCAL_PLAYER_RADIO_OFF","b->",false)
        else pcall(call,"AUDIO::_TURN_PLAYER_RADIO_OFF","b->",false) end
    end
end

local function upcoming(step)
    local n = #pilot.tracks
    if not shuffle then return (last_index - 1 + step) % n + 1 end
    if history[cursor + step] then return history[cursor + step] end
    if step < 0 then return nil end
    if #bag == 0 then
        for i = 1, n do
            if cursor > 1 or i ~= last_index then table.insert(bag, i) end
        end
        for i = #bag, 2, -1 do
            local j = math.random(i)
            bag[i], bag[j] = bag[j], bag[i]
        end
        if bag[#bag] == last_index then bag[1], bag[#bag] = bag[#bag], bag[1] end
    end
    return bag[#bag]
end

local function prepare_index(index, step, skip)
    target, direction, manual, age, prepared, ack = index, step, skip, 0, false, nil
    serial=serial%2147483646+1
    tries,sentAt,detour=0,nil,nil
    vise.events.emit("fruit_music.pilot",string.format("queue:%d:%d:%d:%d",pilot.revision,index,if skip then 1 else 0,serial))
end

local function queue(step, skip)
    if not last_index or #pilot.tracks < 2 then return end
    local index = upcoming(step)
    if index then prepare_index(index,step,skip) end
end

-- A show can be registered while the old station sound is still buffered.
-- Never invent a current index. Prepare the first track, wait for the matching
-- acknowledgement, then advance only the tuned Fruit station.
local function recover_sound(call, signed, sound)
    if not recovery then
        reset_queue()
        last_index,previous_sound,clock_start,advanced=nil,nil,nil,false
        recovery={elapsed=0}
        vise.log(string.format("Fruit sync: mismatch id=%s revision=%d sound=%08X",pilot.id,pilot.revision,sound))
        prepare_index(1,1,true)
        return
    end
    if recovery.elapsed>=4 then
        if not recovery.failed then
            recovery.failed=true
            vise.log(string.format("Fruit sync: unconfirmed revision=%d attempts=%d sound=%08X",pilot.revision,tries,sound))
        end
        return
    end
    if sound==0 or not prepared or tries>=2 or (sentAt and age-sentAt<0.9) then return end
    local read,remaining=pcall(call,"AUDIO::_GET_CURRENT_TRACK_TIME_REMAINING","i32->f32",signed)
    if not read or type(remaining)~="number" or not (remaining>0.18 and remaining<7200) then return end
    local still,current=pcall(call,"AUDIO::GET_CURRENT_TRACK_SOUND_NAME","i32->u32",signed)
    if not still or current~=sound or not pilot or pilot.revision~=revision then return end
    tries+=1
    sentAt,ack=age,nil
    local ok,skipped=pcall(call,"AUDIO::_SKIP_RADIO_STATION_FORWARD","i32,f32->b",signed,remaining+0.08)
    vise.log(string.format("Fruit sync: request=%d attempt=%d accepted=%s sound=%08X",serial,tries,tostring(ok and skipped),sound))
end

vise.events.on("fruit_music.control",function(v)
    if selected and pilot and type(v)=="table" and v.revision==pilot.revision then
        if manual or button then deferred=v.button else button=v.button end
    end
end)
vise.events.on("fruit_music.prepared",function(v)
    if selected and pilot and type(v)=="table" and v.revision==pilot.revision and v.index==target and v.request==serial and not prepared and (v.skip==1)==manual then
        prepared=true
        if manual then ack=v end
    end
end)

local function accept(index)
    if shuffle and cursor>0 and index==target then
        if history[cursor+direction] == index then cursor+=direction
        else
            if bag[#bag]==index then table.remove(bag) end
            table.insert(history,index)
            if #history>2000 then table.remove(history,1) end
            cursor=#history
        end
    else
        history, cursor, bag = {index}, 1, {}
    end
    if manual then vise.log(string.format("Fruit queue: observed request=%d index=%d elapsed=%.3f",serial,index,age)) end
    last_index, last_time, retry, button, lastRemaining = index, nil, 0, nil, nil
    queue(1,false)
end

vise.events.on("fruit_music.pilot.ready", function(value)
    if type(value) ~= "table" or value.station ~= 0xF3C49B5F or value.revision ~= revision then return end
    if pilot and pilot.revision == revision then return end
    local list = submitted[value.id]
    if list and #list == value.count and #list > 0 then
        value.tracks = list
        local same = pilot and pilot.id==value.id and #pilot.tracks==#list
        if same then
            for i,t in ipairs(list) do
                local old=pilot.tracks[i]
                if old.track_id~=t.track_id or old.station_id~=t.station_id then same=false break end
            end
        end
        pilot = value
        availability="ready"
        shutdownRadio=false
        if same and not recovery then
            if last_index then queue(1,false) end
            return
        end
        reset_queue()
        shuffle=vise.storage.get("fruit_shuffle_"..value.id)==true
        previous_sound, last_index, clock_start, advanced = nil, nil, nil, false
        vise.log(string.format("Fruit playlist: synchronized revision=%d tracks=%d", revision, #list))
    end
end)

local function pilot_tick()
    if not vise.native.available() then return end
    local call = vise.native.call
    local ok, ped = pcall(call, "PLAYER::PLAYER_PED_ID", "->h")
    if not ok or not vise.native.handle_valid(ped) then
        if selected then vise.events.emit("fruit_music.pilot","hide") end
        selected,last_ped,last_index,previous_sound=false,nil,nil,nil
        reset_queue()
        return
    end
    if last_ped ~= ped then
        if last_ped then vise.log("Fruit pilot: player changed, checking wheel") end
        reset_queue()
        last_ped, selected, previous_sound, clock_start, advanced, last_index = ped, false, nil, nil, false, nil
    end
    if shutdownRadio then silenceFruit() end
    vise.events.emit("fruit_music.pilot", "tick")
    if not pilot then return end
    if not label_set and label_attempts < 3 then
        label_attempts += 1
        local name = "Fruit Music"
        local words = buffer.create(#name + 1)
        buffer.writestring(words, 0, name)
        local called, status = pcall(call, "VISE::_TEXT_SET", "u64,buf->i32", pilot.station, words)
        label_set = called and status == 1
        vise.log("Fruit pilot: label=" .. tostring(label_set))
    end
    local station = nil
    local in_car, veh = pcall(call, "PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, false)
    if in_car and vise.native.handle_valid(veh) then
        local known,on=pcall(call,"AUDIO::_GET_ENTITY_RADIO_IS_ON","h,b->b",veh,false)
        if known and on==true then
            local read,h=pcall(call,"AUDIO::_GET_ENTITY_RADIO_STATION","h->u32",veh)
            if read then station=h end
        end
    end
    if not station or station==0 then
        local known,on=pcall(call,"AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON","->b")
        if known and on==true then
            local read,h=pcall(call,"AUDIO::_GET_PLAYER_RADIO_STATION_HASH","->u32")
            if read then station=h end
        end
    end
    if station ~= pilot.station then
        if selected then
            vise.log("Fruit pilot: tuned away")
            vise.events.emit("fruit_music.pilot","hide")
            reset_queue()
        end
        selected, previous_sound, clock_start, advanced, last_index = false, nil, nil, false, nil
        return
    end
    if not selected then vise.log("Fruit pilot: selected") end
    selected = true
    local signed = station - 0x100000000
    local got, sound = pcall(call, "AUDIO::GET_CURRENT_TRACK_SOUND_NAME", "i32->u32", signed)
    if not got or not valid_hash(sound) then sound = 0 end
    if recovery then
        local observed=if sound~=0 then locate(pilot,sound,target) else nil
        if observed then
            vise.log(string.format("Fruit sync: confirmed id=%s revision=%d index=%d sound=%08X",pilot.id,pilot.revision,observed,sound))
            reset_queue()
            previous_sound=sound
            accept(observed)
        else
            recover_sound(call,signed,sound)
        end
        return
    end
    if sound~=0 and sound~=previous_sound and (not manual or age>=2.5) and not locate(pilot,sound,last_index) then
        recover_sound(call,signed,sound)
        return
    end
    -- Keep the requested position while a previously buffered entry plays.
    -- Retry only after observing the current sound and its own remaining time.
    if not manual and last_index and target and lastRemaining and lastRemaining<=2 and sound~=0 and
        sound~=pilot.tracks[last_index].track_id and sound~=pilot.tracks[target].track_id and locate(pilot,sound) then
        queue(1,true)
    end
    if manual and target and sound~=0 and sound~=pilot.tracks[target].track_id and
        last_index and sound~=pilot.tracks[last_index].track_id and age<2.5 then
        if detour~=sound then
            detour=sound
            vise.log(string.format("Fruit queue: buffered sound=%08X request=%d",sound,serial))
            if sentAt then sentAt=age-0.78 end
        end
    elseif sound ~= previous_sound or (manual and age>=2.5 and detour) then
        detour=nil
        local expected = target
        local index = locate(pilot, sound, expected)
        if index then
            local status = if not expected then "tuned" elseif expected == index then "next" elseif index == last_index then "resumed" else "out-of-order"
            vise.log(string.format("Fruit playlist: %s index=%d/%d sound=%08X expected_index=%d", status, index, #pilot.tracks, sound, expected or 0))
            if index~=last_index then accept(index) end
        elseif sound ~= 0 then
            vise.log(string.format("Fruit playlist: sound outside active list=%08X", sound))
        end
        previous_sound, clock_start, advanced = sound, nil, false
    end
    if not last_index or sound==0 or (not detour and sound~=pilot.tracks[last_index].track_id) then return end
    if not manual and deferred and not button then button,deferred=deferred,nil end
    if button==4 then
        shuffle=not shuffle
        pcall(vise.storage.set,"fruit_shuffle_"..pilot.id,shuffle)
        reset_queue()
        accept(last_index)
        vise.log("Fruit controls: shuffle="..tostring(shuffle))
    elseif button==1 or button==2 then
        queue(if button==1 then -1 else 1,true)
    end
    button=nil
    local read,remaining=pcall(call,"AUDIO::_GET_CURRENT_TRACK_TIME_REMAINING","i32->f32",signed)
    if not read or type(remaining)~="number" or not (remaining>=0 and remaining<7200) then remaining=nil end
    if manual and age>=2.5 then
        vise.log("Fruit queue: timeout request="..serial)
        deferred=nil
        queue(1,false)
    elseif manual and prepared and tries<2 and (ack or (sentAt and age-sentAt>=0.90)) then
        if remaining and remaining>0.18 then
            tries+=1
            sentAt,ack=age,nil
            local okSkip,skipped=pcall(call,"AUDIO::_SKIP_RADIO_STATION_FORWARD","i32,f32->b",signed,remaining+0.08)
            vise.log(string.format("Fruit queue: skip request=%d index=%d attempt=%d accepted=%s",serial,target,tries,tostring(okSkip and skipped)))
        else
            ack=nil
            sentAt=sentAt or age
        end
    elseif age>3 and target and not prepared then
        queue(1,false)
    end
    if detour then return end
    local timed, t = pcall(call, "AUDIO::_GET_CURRENT_TRACK_TIME", "i32->f32", signed)
    if timed and type(t) == "number" and t >= 0 then
        if not clock_start or t < clock_start then clock_start = t end
        if last_time and t<4 and target and ((last_time>8 and lastRemaining and lastRemaining<=2)
            or (manual and tries>0 and last_time>t+0.2)) then
            if pilot.tracks[target].track_id==sound then
                accept(target)
            elseif not manual and retry<2 then
                retry+=1
                vise.log("Fruit queue: repeat detected, retry "..tostring(retry))
                queue(1,true)
            end
        end
        last_time,lastRemaining=t,remaining
        if not advanced and t - clock_start >= 1 then
            vise.log(string.format("Fruit playlist: index=%d clock advanced %.2f -> %.2f", last_index, clock_start, t))
            advanced = true
        end
    end
end

vise.on_unload(function(reason)
    if reason ~= "shutdown" and pilot and not selected then
        vise.events.emit("fruit_music.pilot", "remove")
    end
end)

local function valid_snapshot(snapshot)
    if type(snapshot) ~= "table" or snapshot.version ~= 1 or type(snapshot.playlists) ~= "table" or #snapshot.playlists > 128 then return false end
    local seen = {}
    for _, playlist in ipairs(snapshot.playlists) do
        if type(playlist) ~= "table" or type(playlist.id) ~= "string" or #playlist.id < 1 or #playlist.id > 64 or seen[playlist.id] or
            type(playlist.name) ~= "string" or #playlist.name > 192 or type(playlist.tracks) ~= "table" or #playlist.tracks > 1000 then return false end
        if playlist.owner~=nil and playlist.owner~="shared" and playlist.owner~="Jason" and playlist.owner~="Lucia" then return false end
        seen[playlist.id] = true
        for _, track in ipairs(playlist.tracks) do
            if type(track) ~= "table" or type(track.title) ~= "string" or #track.title > 512 then return false end
            if track.kind == "game" then
                if type(track.artist) ~= "string" or #track.artist > 512 then return false end
                for _, hash in ipairs({track.track_id, track.station_id}) do
                    if type(hash) ~= "number" or hash <= 0 or hash > 0xffffffff or hash % 1 ~= 0 then return false end
                end
                if track.track_id == nil or track.station_id == nil then return false end
            elseif track.kind ~= "example" then return false end
        end
    end
    return true
end

-- A future station backend can request the most recently saved snapshot.
vise.events.on("fruit_music.playlists.request", function()
    local snapshot = vise.storage.get("fruit_playlists_v1")
    if type(snapshot) == "table" then vise.events.emit("fruit_music.playlists.updated", snapshot) end
end)

vise.on_tick(function(dt)
    actorClock+=math.clamp(tonumber(dt) or 0,0,1)
    if actorClock>=0.4 then
        actorClock=0
        local lang=current_language()
        if lang~=nil and lang~=hudLanguage then
            hudLanguage=lang
            vise.events.emit("fruit_music.pilot","language:"..tostring(lang))
        end
        local current=protagonist()
        if current~=actor then actor=current plan_dirty=true end
    end
    if search then
        local hit=search.result
        if hit and valid_hash(hit.station_id) and valid_hash(hit.sound_ref) and valid_hash(hit.sound_ref_2) then
            table.insert(pending_records,hit)
            vise.log(string.format("Fruit catalog: request=%s source=%08X sound=%08X",search.hex,hit.station_id,hit.track_id))
            reply(search.id,true,{station_id=hit.station_id,track_id=hit.track_id,alias=hit.alias or hit.track_id})
            search=nil
        elseif search.slot<30 then
            vise.events.emit("fruit_music.pilot",string.format("find:%d:%d:%s",search.token,search.slot,search.hex))
            search.slot+=1
        elseif search.slot<34 then search.slot+=1
        else
            vise.log(string.format("Fruit catalog: pending request=%s segment=%s",search.hex,tostring(search.segment==true)))
            reply(search.id,true,{pending=true,segment=search.segment==true})
            search=nil
        end
    end
    if #pending_records > 0 then
        local records = vise.storage.get("fruit_records_v1")
        if type(records) ~= "table" or records.version ~= 1 or records.build ~= "1.0.2.1" or type(records.items) ~= "table" then
            records = {version = 1, build = "1.0.2.1", items = {}}
        end
        local batch = pending_records
        pending_records = {}
        for _, record in ipairs(batch) do
            local key = string.format("%08X:%08X", record.station_id, record.track_id)
            records.items[key] = {station_id = record.station_id, track_id = record.track_id, sound_ref = record.sound_ref, sound_ref_2 = record.sound_ref_2}
        end
        local ok, saved = pcall(vise.storage.set, "fruit_records_v1", records)
        if ok and saved == true then
            plan_dirty = true
            vise.events.emit("fruit_music.records.updated", records)
            vise.log("Fruit Music: registros de faixa observados salvos")
        else
            vise.log("Fruit Music: não foi possível salvar registros de faixa")
        end
    end
    -- Inspect saved tracks in a bounded round robin. The native probe only
    -- reads loaded records; no station change or audio manipulation is needed.
    probe_elapsed += math.clamp(if type(dt) == "number" then dt else 0, 0, 1)
    if probe_elapsed >= 5 then
        probe_elapsed = 0
        local snapshot = vise.storage.get("fruit_playlists_v1")
        local records = vise.storage.get("fruit_records_v1")
        local items = if type(records) == "table" and type(records.items) == "table" then records.items else {}
        if type(snapshot) == "table" and type(snapshot.playlists) == "table" then
            local unresolved, seen = {}, {}
            for _, playlist in ipairs(snapshot.playlists) do
                if permitted(playlist) and type(playlist.tracks) == "table" then
                    for _, track in ipairs(playlist.tracks) do
                        if track.kind == "game" and valid_hash(track.station_id) and valid_hash(track.track_id) then
                            local key = string.format("%08X:%08X", track.station_id, track.track_id)
                            if items[key] == nil and not seen[key] then
                                table.insert(unresolved, key)
                                seen[key] = true
                            end
                        end
                    end
                end
            end
            if #unresolved > 0 then
                probe_index = probe_index % #unresolved + 1
                vise.events.emit("fruit_music.radio.probe", unresolved[probe_index])
            end
        end
    end
    local batch = pending
    pending = {}
    for _, request in ipairs(batch) do
        if request.fn=="fruit.profile" then
            local state=availability
            if state=="ready" and pilot and selected then
                if recovery and recovery.failed then state="mismatch"
                elseif recovery or not last_index then state="switching"
                elseif previous_sound==pilot.tracks[last_index].track_id then state="playing"
                else state="switching" end
            end
            reply(request.id,true,{actor=actor,language=current_language(),active=desired or "",state=state})
        elseif request.fn=="fruit.catalog.find" then
            local ids=type(request.args)=="table" and request.args[1]
            local allowed,hex={},""
            if type(ids)=="table" and #ids<=5 then
                for _,id in ipairs(ids) do
                    if valid_hash(id) then allowed[id]=true hex..=string.format("%08X",id) end
                end
            end
            if search or #hex==0 then reply(request.id,false,"Consulta indisponível. Tente novamente.")
            else
                searchToken+=1
                search={id=request.id,slot=0,token=searchToken,allowed=allowed,hex=hex}
            end
        elseif request.fn == "fruit.radio.now" then
            local ok,value=pcall(read_current,true)
            vise.events.emit("phone_kit.reply",{id=request.id,ok=true,v=if ok and value then value else {state="off"}})
        elseif request.fn == "fruit.radio.current" then
            local ok, value, why = pcall(read_current)
            if ok and value ~= nil then
                -- Optional read-only native probe; no station or audio is changed.
                vise.events.emit("fruit_music.radio.probe", string.format("%08X:%08X", value.station_id, value.track_id))
            end
            vise.events.emit("phone_kit.reply", {id = request.id, ok = ok and value ~= nil, v = if ok then (value or why) else "Não foi possível consultar o rádio."})
        else
            local snapshot = if type(request.args) == "table" then request.args[1] else nil
            local saved = false
            if valid_snapshot(snapshot) then
                local ok, result = pcall(vise.storage.set, "fruit_playlists_v1", snapshot)
                saved = ok and result == true
            end
            if saved then
                plan_dirty = true
                vise.events.emit("fruit_music.playlists.updated", snapshot)
            end
            vise.events.emit("phone_kit.reply", {id = request.id, ok = saved, v = if saved then "ok" else "Não foi possível sincronizar a biblioteca."})
        end
    end
    if plan_dirty then
        plan_dirty = false
        local snapshot = vise.storage.get("fruit_playlists_v1")
        local saved_records = vise.storage.get("fruit_records_v1")
        local records = if type(saved_records) == "table" and saved_records.version == 1 and saved_records.build == "1.0.2.1" and type(saved_records.items) == "table" then saved_records.items else {}
        if valid_snapshot(snapshot) then
            revision += 1
            submitted = {}
            local prefs=if type(snapshot.active)=="table" then snapshot.active else {}
            local wanted=prefs[if actor=="" then "shared" else actor] or prefs.shared
            local chosen=nil
            for _,item in ipairs(snapshot.playlists) do
                if permitted(item) then
                    if item.id==wanted then chosen=item break end
                    if not chosen and #item.tracks>0 then chosen=item end
                end
            end
            local previous=desired
            desired=if chosen then chosen.id else nil
            local usable=chosen and #chosen.tracks>0
            if previous~=desired or availability~="pending" then pendingTime=0 end
            availability=if usable then "pending" else "empty"
            if usable then
                for _,t in ipairs(chosen.tracks) do
                    local r=t.kind=="game" and records[string.format("%08X:%08X",t.station_id,t.track_id)]
                    if type(r)~="table" or not valid_hash(r.sound_ref) or not valid_hash(r.sound_ref_2)
                        or r.station_id~=t.station_id or r.track_id~=t.track_id then usable=false break end
                end
            end
            if not usable then
                if availability=="pending" then availability="blocked" end
                invalidate(false)
            elseif (pilot and pilot.id~=desired) or shutdownRadio then
                -- A valid replacement reuses the station. Drop old controls only.
                invalidate(true)
            end
            vise.events.emit("fruit_music.plan.begin", "v1")
            for _, playlist in ipairs(snapshot.playlists) do
                if not usable or playlist~=chosen then continue end
                submitted[playlist.id] = playlist.tracks
                -- Hex keeps arbitrary UTF-8 names intact inside the event's
                -- JSON string without relying on native JSON unescaping.
                local name_hex = string.gsub(playlist.name, ".", function(byte)
                    return string.format("%02X", string.byte(byte))
                end)
                vise.events.emit("fruit_music.plan.playlist", playlist.id .. ":" .. name_hex)
                for _, track in ipairs(playlist.tracks) do
                    local station = if track.kind == "game" then track.station_id else 0
                    local sound = if track.kind == "game" then track.track_id else 0
                    local key = string.format("%08X:%08X", station, sound)
                    local record = records[key]
                    if type(record) ~= "table" or record.station_id ~= station or record.track_id ~= sound then record = nil end
                    local first = if type(record) == "table" and valid_hash(record.sound_ref) then record.sound_ref else 0
                    local second = if type(record) == "table" and valid_hash(record.sound_ref_2) then record.sound_ref_2 else 0
                    vise.events.emit("fruit_music.plan.track", string.format("%s:%08X:%08X", key, first, second))
                end
            end
            vise.events.emit("fruit_music.plan.end", "v1:" .. tostring(revision))
            pilot_elapsed=1
        end
    end
    pilot_elapsed += math.clamp(if type(dt) == "number" then dt else 0, 0, 1)
    local delta=math.clamp(if type(dt)=="number" then dt else 0,0,1)
    if availability=="pending" then
        pendingTime+=delta
        if pendingTime>=8 then
            availability="delayed"
            vise.log("Fruit playlist: awaiting station confirmation revision="..tostring(revision))
        end
    end
    frame+=delta
    age+=delta
    if recovery then recovery.elapsed+=delta end
    if selected and pilot and last_index and #pilot.tracks>1 and frame>=0.012 then
        frame=0
        vise.events.emit("fruit_music.pilot",string.format("frame:%d:%d",pilot.revision,if shuffle then (if cursor<=1 then 3 else 1) else 0))
    end
    if pilot_elapsed >= (if manual and not (recovery and recovery.failed) then 0.055 elseif selected then 0.20 else 1) or button or ack then
        pilot_elapsed = 0
        pilot_tick()
    end
end)

vise.log("Fruit Music: identificação de rádio carregada")
