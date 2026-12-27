-- phone-kit runtime (VISE Luau). MIT OR Apache-2.0.
-- Modified for the Fruit Music launch screen and navigation feedback in 2026.
--
-- Puts a tile on the iFruit home screen for each phone-kit app, and while one is open draws
-- the web host's newest frame on the handset's own screen (a render target swapped in for the
-- phone's, then given back). The d-pad, A, B, X and Y go to the page instead of the game.
-- The way a render target is put on the handset was worked out by vise-trailer
-- (bagelshootingvertigo) and Palmshift (Piixell); this is our own code for it.
--
-- Game calls from pages (`phone.call(fn, ...)`): the runtime answers the built-in ones below;
-- any other is emitted as a `phone_kit.call` event {id, app, fn, args} for a mod's own script,
-- which answers with vise.events.emit("phone_kit.reply", {id = id, ok = true, v = value}).
-- `phone.emit(name, v)` in a page arrives as `phone_kit.app` {app, name, v}; a script sends
-- an event to the open page with vise.events.emit("phone_kit.to_page", {name = ..., v = ...}).

local D = require("ui_kit_draw")
local N = vise.native
local phone = vise.gameui.phone

local VERSION = "0.3.0"
local W, H = 690, 1206
local RT_FORMAT = 28 -- what Palmshift and vise-trailer allocate with
local MAX_TILES = 8 -- VISE's limit for added tiles
local KEEP_FRAMES = 2 -- frames kept loaded behind the newest
local WARM_DRAWS = 3 -- draws into a new render target before it goes on the handset
local CALL_TIMEOUT = 5
-- The game draws a frame or two behind scripts: after the phone has its own screen back, ours and
-- the last frames stay alive this long before they are freed, and controls stay blocked this long
-- after an app closes so the button that closed it does not also reach the phone.
local SETTLE = 0.5
local BLOCK_AFTER = 0.3
-- A character switch can remove the old handset while its render target is
-- still being restored. Never keep gameplay controls blocked indefinitely.
local MAX_CONTROL_BLOCK = 2.0

-- Controls the phone's own screens and the player react to, taken from the game while an app
-- is open (the list Palmshift found).
local BLOCK = {
	0x911CB09E, 0x0DC15ADD, 0x6319DB71, 0x4403F97F, 0xB1DA5574, 0x05CA7C52,
	0xAD7FCC5B, 0x1AF81D9E, 0xA65EBAB4, 0x65F9EC5B, 0x82A9B758, 0xDEB34313,
	0x43DBF61F, 0x37933367, 0xC7B5340A, 0x308588E6, 0x22A3B800, 0x156F7119,
	0xD596CFB0, 0x771D6E13, 0x7C0162C0, 0x4CF871D0,
}
local PAD = {
	{ "DPAD_UP", "up" }, { "DPAD_DOWN", "down" }, { "DPAD_LEFT", "left" }, { "DPAD_RIGHT", "right" },
	{ "A", "a" }, { "B", "b" }, { "X", "x" }, { "Y", "y" },
}

local REPEAT_DELAY, REPEAT_EVERY = 0.35, 0.07 -- a held d-pad button repeats, like a menu list
local held = {} -- d-pad button -> time of its next repeat

local function log(s: string) vise.log("[phone-kit] " .. s) end
local function to_host(msg) vise.events.emit("phone_kit.to_host", msg) end
local function call(name: string, sig: string, ...) return N.call(name, sig, ...) end
local function valid(e) return type(e) == "string" and N.handle_valid(e) end

-- ---- state ----------------------------------------------------------------------------
local apps = {} -- id -> {label, icon, tile, icon_key}
local tile_app = {} -- tile id -> app id
local host_ok = true
local hello_at = -1

local open_app: string? = nil -- the app on screen
local opened_at = 0
local closing = false
local closing_started = 0
local closing_warned = false
local block_until = 0
local frames = {} -- loaded frames, oldest first: {key, name, seq}
local unreleased = {} -- picture keys VISE refused to release yet
local newest_seq = 0
-- Count only time on the handset, excluding render target warm-up.
local FRUIT_MIN_SECONDS = 1.5
local fruit_visible_at: number? = nil
local fruit_splash = nil
local fruit_loading = false
local fruit_ready_at: number? = nil
local fruit_ready_seq = 0

local rt = { id = nil, entity = nil, original = nil, attached = false, confirmed = false, draws = 0, restoring = false }
local calls = {} -- id -> {app, at}: calls waiting for another script's answer
local queued = {} -- built-in calls to run on the next tick (natives only work inside vise.on_tick)

-- ---- pictures -------------------------------------------------------------------------
local function release(key: string)
	local ok, done = pcall(vise.gameui.picture_release, key)
	if not (ok and done == true) then table.insert(unreleased, key) end
end

local function retry_releases()
	if #unreleased == 0 then return end
	local still = unreleased
	unreleased = {}
	for _, key in still do release(key) end
end

local function drop_frames()
	for _, f in frames do release(f.key) end
	frames = {}
end

local function on_frame(path: string, seq: number)
	if not open_app or seq <= newest_seq then return end
	newest_seq = seq
	local name = "pk_frame_" .. seq
	local ok, key, why = pcall(vise.gameui.picture_load, path, name)
	if not ok or type(key) ~= "string" then
		log("frame " .. seq .. " not loaded: " .. tostring(if ok then why else key))
		return
	end
	for _, f in frames do
		if f.key == key then return end -- VISE gave back a cached picture: keep the one we have
	end
	table.insert(frames, { key = key, name = name, seq = seq })
	while #frames > KEEP_FRAMES + 1 do
		release(table.remove(frames, 1).key)
	end
end

-- ---- the handset's screen -------------------------------------------------------------
local function handset()
	local ped = call("PLAYER::PLAYER_PED_ID", "->h")
	if not valid(ped) then return nil end
	local model = call("MOBILE::_GET_MOBILE_PHONE_MODEL_FOR_PED", "h->u32", ped)
	if type(model) ~= "number" or model == 0 then return nil end
	for _, native in { "ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND", "ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND" } do
		local e = call(native, "h->h", ped)
		if valid(e) and call("ENTITY::GET_ENTITY_MODEL", "h->u32", e) == model then return e end
	end
	return nil
end

local function screen_of(e) return call("HUD::_GET_ENTITY_RENDER_TARGET_ID", "h,i32->i32", e, 0) end
local function set_screen(e, id) return call("GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY", "h,i32,i32->i32", e, 0, id) end

-- Gives the phone its own screen back and frees ours. True when done (the game can take a few
-- ticks to report the swap back; until then this is called again).
local function give_back(): boolean
	if not rt.id then return true end
	local entity_exists = false
	if rt.attached and valid(rt.entity) then
		local ok, exists = pcall(call, "ENTITY::DOES_ENTITY_EXIST", "h->b", rt.entity)
		-- On an uncertain read, retain the target and retry rather than freeing
		-- a render target that may still be attached to a live entity.
		if not ok or type(exists) ~= "boolean" then return false end
		entity_exists = exists
	end
	if entity_exists then
		local now = screen_of(rt.entity)
		if not rt.restoring and (now == rt.id or now == rt.original or type(now) ~= "number" or now <= 0) then
			set_screen(rt.entity, rt.original)
			rt.restoring = true
			now = screen_of(rt.entity)
		end
		if rt.restoring and now ~= rt.original then return false end
	end
	local now = vise.time.clock()
	if not rt.settle then
		rt.settle = now + SETTLE
		return false
	end
	if now < rt.settle then return false end
	call("GRAPHICS::_DEALLOCATE_RENDER_TARGET", "i32->", rt.id)
	rt = { id = nil, entity = nil, original = nil, attached = false, confirmed = false, draws = 0, restoring = false }
	return true
end

local function draw_page()
	local f = frames[#frames]
	if fruit_loading then
		local now = vise.time.clock()
		-- Captures can precede the ready message, and identical frames aren't resent.
		local ready = fruit_ready_at and (f and f.seq > fruit_ready_seq or now - fruit_ready_at >= 0.10)
		if rt.attached and not fruit_visible_at then fruit_visible_at = now end
		if fruit_visible_at and now - fruit_visible_at >= FRUIT_MIN_SECONDS and f and (ready or now - opened_at >= 4) then
			fruit_loading = false
		elseif fruit_splash then
			D.image(fruit_splash, 0, 0, D.width(), D.height())
			return
		else
			local w, h = D.width(), D.height()
			D.rect(0, 0, w, h, { 255, 255, 255, 1 })
			local icon = apps.leonida and apps.leonida.icon_key
			if icon then
				D.image({ key = icon, name = "pk_icon_leonida" }, (w - 180) / 2, (h - 180) / 2, 180, 180)
			else
				D.text("Fruit Music", w / 2, h / 2 - 26, { size = 44, bold = true, align = "center", color = { 202, 18, 55, 1 } })
			end
			return
		end
	end
	if f then
		D.image(f :: any, 0, 0, D.width(), D.height())
	else
		D.rect(0, 0, D.width(), D.height(), { 11, 11, 12, 1 })
	end
end

local function render(dt: number)
	local e = handset()
	if not e then
		-- The handset can take a moment to reach the hand after the tile is pressed.
		if not rt.id and vise.time.clock() - opened_at < 1.5 then return end
		error("the phone is not in the player's hand")
	end
	if rt.entity and rt.entity ~= e then error("the phone changed") end
	if not rt.id then
		local id = call("GRAPHICS::_ALLOCATE_RENDER_TARGET", "i32,i32,i32,b->i32", W, H, RT_FORMAT, false)
		if type(id) ~= "number" or id <= 0 then error("no render target") end
		rt.id, rt.entity = id, e
	end
	if rt.draws >= WARM_DRAWS then
		if not rt.attached then
			local orig = screen_of(e)
			if type(orig) ~= "number" or orig <= 0 or orig == rt.id then error("the phone has no screen to swap") end
			rt.original, rt.attached = orig, true
			set_screen(e, rt.id)
		else
			local now = screen_of(e)
			if now == rt.id then
				rt.confirmed = true
			elseif rt.confirmed then
				error("the game took the phone's screen back")
			end
		end
	end
	local default = call("HUD::GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID", "->i32")
	D.begin_frame(dt)
	if D.backend() ~= "game" then
		D.end_frame()
		error("VISE's game drawing is not available")
	end
	local ow, oh = D.width(), D.height()
	D.set_screen(W, H)
	call("HUD::SET_TEXT_RENDER_ID", "i32->", rt.id)
	local ok, err = pcall(draw_page)
	call("HUD::SET_TEXT_RENDER_ID", "i32->", default)
	D.set_screen(ow, oh)
	D.end_frame()
	if not ok then error(err) end
	rt.draws += 1
end

-- Fruit Music only. Named candidates in Phone_SoundSet_Default. The engine
-- supplies the sound. Never forward presses to the underlying phone screen.
local fruit_cues = {
	move = "menu_navigate", open = "menu_accept", back = "menu_back",
	edit = "menu_accept", type = "menu_navigate", erase = "menu_navigate",
}
local fruit_pending = nil
local fruit_logged = {}
local fruit_last_sound = -1
-- VISE core/src/game_ui.cpp, game_ui_phone_sound (build 1.0.2.1).
-- The phone bank is distinct from AUDIO_SOUND_SET. Verify each candidate
-- before allocating a voice. Never play the notification used as a control.
local fruit_bank, fruit_voice = nil, nil
local fruit_checked = {}
local fruit_audio_failed = false
local function audio(name, sig, ...)
	return N.call("AUDIO::_AUDIO_SOUNDBANK_" .. name, sig, ...)
end

local function release_voice()
	if not fruit_voice then return end
	local id = fruit_voice.id
	fruit_voice = nil
	pcall(audio, "SOUND_STOP", "i32,i32->", id, 0)
	pcall(audio, "SOUND_CLEANUP", "i32->", id)
end
local function release_feedback()
	release_voice()
	if fruit_bank ~= nil then
		pcall(audio, "CLEANUP", "i32->", fruit_bank)
		fruit_bank = nil
	end
	table.clear(fruit_checked)
end

local function check_feedback(name)
	local hash = vise.joaat(name)
	local found, detail = audio("CHECK_SOUND_EXISTS", "i32,u32->b", fruit_bank, hash)
	if type(found) ~= "boolean" then error("CHECK_SOUND_EXISTS: " .. tostring(detail or found)) end
	log(string.format("Fruit UI bank: %s hash=%08X exists=%s", name, hash, tostring(found)))
	if found then fruit_checked[name] = hash end
	return found
end

local function start_feedback()
	local hash = vise.joaat("Phone_SoundSet_Default")
	local id, detail = audio("CREATE", "u32,b->i32", hash, false)
	if type(id) ~= "number" or id < 0 then error("phone bank: " .. tostring(detail or id)) end
	fruit_bank = id
	log(string.format("Fruit UI bank: Phone_SoundSet_Default hash=%08X bank=%d", hash, id))
	if not check_feedback("notification") then error("reference cue missing") end
	for _, name in {"menu_navigate", "menu_accept", "menu_back"} do
		check_feedback(name)
	end
end

local function bank_feedback(name, now)
	if fruit_bank == nil then start_feedback() end
	local cue = fruit_checked[name]
	if not cue then return end
	release_voice()
	-- The VISE SDK's sbuf aligns the payload following the 8-byte script
	-- header. Both CREATE and PLAY receive the same zeroed options structure.
	local options = buffer.create(88)
	local sound, detail = audio("SOUND_CREATE", "i32,u32,sbuf->i32", fruit_bank, cue, options)
	if type(sound) ~= "number" or sound < 0 then error("create " .. name .. ": " .. tostring(detail or sound)) end
	fruit_voice = {id=sound, name=name, started=now, checked=false}
	audio("SOUND_PREPARE", "i32->", sound)
	audio("SOUND_PLAY", "i32,sbuf->", sound, options)
	if not fruit_logged[name] then
		fruit_logged[name] = true
		log("Fruit UI bank: requested " .. name .. " voice=" .. tostring(sound))
	end
end

local function update_feedback(now)
	if not fruit_voice then return end
	local elapsed = now - fruit_voice.started
	-- Catch short clicks early, but follow VISE's 250 ms grace period
	-- before acting on a negative result. Submission alone proves nothing.
	if elapsed<=0 or (fruit_voice.checked and elapsed<0.25) then return end
	local ok, playing = pcall(audio, "SOUND_IS_PLAYING", "i32->b", fruit_voice.id)
	fruit_voice.checked=true
	local name=fruit_voice.name
	if ok and playing==true then
		if fruit_logged[name]~="playing" then
			fruit_logged[name]="playing"
			log("Fruit UI bank: engine reports playing " .. name)
		end
	elseif elapsed>=0.25 then
		if fruit_logged[name]==true then
			fruit_logged[name]="unobserved"
			log("Fruit UI bank: playback not observed " .. name .. " result=" .. tostring(playing))
		end
		release_voice()
	end
end

local function queue_feedback(msg)
	if open_app ~= "leonida" or msg.app ~= open_app or fruit_loading or not rt.attached then return end
	if type(msg.v) ~= "string" or not fruit_cues[msg.v] then return end
	-- Coalesce repeats between ticks, giving page transitions priority.
	if not fruit_pending or fruit_pending == "move" or msg.v == "back" then
		fruit_pending = msg.v
	end
end

local function play_feedback()
	local action = fruit_pending
	fruit_pending = nil
	if not action or open_app ~= "leonida" or fruit_loading or not rt.attached then return end
	local now = vise.time.clock()
	if now - fruit_last_sound < 0.055 and (action == "move" or action == "type" or action == "erase") then return end
	fruit_last_sound = now
	if fruit_audio_failed then return end
	local ok, err = pcall(bank_feedback, fruit_cues[action], now)
	if not ok then
		fruit_audio_failed = true
		log("Fruit UI bank: " .. tostring(err))
		release_feedback()
	end
end

-- ---- opening and closing --------------------------------------------------------------
local function close(reason: string)
	if not open_app then return end
	log("closed " .. open_app .. " (" .. reason .. ")")
	to_host({ t = "close" })
	open_app = nil
	fruit_pending, fruit_last_sound = nil, -1
	fruit_audio_failed = false
	fruit_loading = false
	closing = true
	closing_started = vise.time.clock()
	closing_warned = false
	block_until = vise.time.clock() + BLOCK_AFTER
	for id, c in calls do calls[id] = nil end
	queued = {}
end

local function open(id: string)
	if open_app == id then return end
	if open_app then close("another app") end
	if not host_ok then
		pcall(vise.gameui.notice, "tip", "phone-kit", "The web host is not running. See phone_kit_host.log.", nil, 5)
		return
	end
	open_app, newest_seq, closing, opened_at = id, 0, false, vise.time.clock()
	fruit_loading, fruit_ready_at, fruit_ready_seq = id == "leonida", nil, 0
	fruit_visible_at = nil
	to_host({ t = "open", app = id })
	log("opened " .. id)
end

-- ---- game calls -----------------------------------------------------------------------
local BANK, WALLET = 0x545AA73A, 0x96F2DE61 -- PATHSET_PLAYER_CURRENCY_BANK / _CURRENCY (VISE cookbook)

local function money(bucket: number, delta: number): number?
	local ok, v = pcall(call, "VISE::_ADD_CASH", "u32,i64->i64", bucket, delta)
	if ok and type(v) == "number" and v >= 0 then return v end
	return nil
end

local builtin = {}
builtin["money.get"] = function()
	local wallet, bank = money(WALLET, 0), money(BANK, 0)
	if wallet == nil or bank == nil then error("money is not available") end
	return { wallet = wallet, bank = bank }
end
-- Moves money between wallet and bank (positive: wallet to bank). Never creates money.
builtin["money.move"] = function(amount)
	if type(amount) ~= "number" or amount ~= amount or amount % 1 ~= 0 or amount == 0 or math.abs(amount) > 1e9 then
		error("amount must be a whole number")
	end
	local from, to = WALLET, BANK
	if amount < 0 then from, to, amount = BANK, WALLET, -amount end
	local have = money(from, 0)
	if have == nil then error("money is not available") end
	if have < amount then error("not enough money") end
	local left = money(from, -amount)
	if left ~= have - amount then error("the game refused the change") end
	if money(to, amount) == nil then
		money(from, amount) -- put it back
		error("the game refused the change")
	end
	return builtin["money.get"]()
end
builtin["clock"] = function()
	return {
		hour = call("CLOCK::GET_CLOCK_HOURS", "->i32"),
		minute = call("CLOCK::GET_CLOCK_MINUTES", "->i32"),
	}
end
builtin["notify"] = function(text)
	local ok, err = vise.gameui.notice("tip", apps[open_app or ""] and apps[open_app or ""].label or "phone-kit", tostring(text), nil, 5)
	if type(ok) ~= "number" then error(tostring(err)) end
	return true
end
builtin["phone.version"] = function() return VERSION end

local function run_queued()
	if #queued == 0 then return end
	local list = queued
	queued = {}
	for _, c in list do
		local ok, v = pcall(builtin[c.fn], table.unpack(c.args))
		if not ok then
			v = (tostring(v):gsub("^.-:%d+: ", ""))
			log(c.fn .. " failed: " .. v)
		end
		to_host({ t = "reply", id = c.id, ok = ok, v = v })
	end
end

local function on_call(msg)
	local id, fn = msg.id, msg.fn
	if type(id) ~= "number" or type(fn) ~= "string" or msg.app ~= open_app then return end
	if builtin[fn] then
		-- Event handlers run outside the script tick, where game natives can't be called: run it there.
		table.insert(queued, { id = id, fn = fn, args = if type(msg.args) == "table" then msg.args else {} })
	else
		calls[id] = { app = open_app, at = vise.time.clock() }
		vise.events.emit("phone_kit.call", { id = id, app = msg.app, fn = fn, args = msg.args })
	end
end

-- ---- tiles ----------------------------------------------------------------------------
local function register(list)
	for _, a in list do
		if type(a.id) == "string" and not apps[a.id] then
			local count = 0
			for _ in apps do count += 1 end
			if count >= MAX_TILES then
				log("no room for " .. a.id .. " (VISE adds at most " .. MAX_TILES .. " tiles)")
				continue
			end
			local icon_key = nil
			if type(a.icon) == "string" then
				local ok, key = pcall(vise.gameui.picture_load, a.icon, "pk_icon_" .. a.id)
				if ok and type(key) == "string" then icon_key = key end
			end
			local tile, err = phone.app_add("pk_" .. a.id, tostring(a.label), icon_key)
			if type(tile) ~= "number" then
				log("tile for " .. a.id .. " refused: " .. tostring(err))
				if icon_key then release(icon_key) end
				continue
			end
			apps[a.id] = { label = tostring(a.label), tile = tile, icon_key = icon_key }
			if a.id == "leonida" then
				local name = "pk_fruit_splash"
				local ok, key = pcall(vise.gameui.picture_load, "phone_kit/apps/leonida/fruit-splash.png", name)
				if ok and type(key) == "string" then
					fruit_splash = { key = key, name = name }
				else
					log("Fruit Music splash unavailable, using tile")
				end
			end
			tile_app[tile] = a.id
			log("app " .. a.id .. " on the home screen")
		end
	end
end

-- ---- events from the host and other scripts --------------------------------------------
vise.events.on("phone_kit.host", function(msg)
	if type(msg) ~= "table" then return end
	local t = msg.t
	if t == "frame" and type(msg.path) == "string" and type(msg.seq) == "number" then
		on_frame(msg.path, msg.seq)
	elseif t == "apps" and type(msg.list) == "table" then
		host_ok = true
		register(msg.list)
	elseif t == "call" then
		on_call(msg)
	elseif t == "exit" then
		if msg.why then log("app " .. tostring(msg.app) .. " could not open: " .. tostring(msg.why)) end
		close("left the app")
	elseif t == "emit" then
		if msg.name == "fruit.ui.feedback" then
			queue_feedback(msg)
			return
		end
		if fruit_loading and open_app == "leonida" and msg.app == open_app and msg.name == "fruit.ui.ready" then
			fruit_ready_at, fruit_ready_seq = vise.time.clock(), newest_seq
		end
		vise.events.emit("phone_kit.app", { app = msg.app, name = msg.name, v = msg.v })
	elseif t == "gone" then
		host_ok = false
		close("the web host stopped")
		log("the web host stopped; see phone_kit_host.log")
	end
end)

vise.events.on("phone_kit.reply", function(msg)
	if type(msg) ~= "table" or type(msg.id) ~= "number" or not calls[msg.id] then return end
	calls[msg.id] = nil
	to_host({ t = "reply", id = msg.id, ok = msg.ok == true, v = msg.v })
end)

vise.events.on("phone_kit.to_page", function(msg)
	if open_app and type(msg) == "table" and type(msg.name) == "string" then
		to_host({ t = "event", name = msg.name, v = msg.v })
	end
end)

-- ---- the tick -------------------------------------------------------------------------
local function tick(dt: number)
	retry_releases()
	if hello_at < 0 or (next(apps) == nil and host_ok and vise.time.clock() - hello_at > 10) then
		hello_at = vise.time.clock()
		to_host({ t = "hello" })
	end
	if not N.available() then
		if open_app then close("game not available") end
		return
	end
	if fruit_bank ~= nil then
		if open_app ~= "leonida" then release_feedback()
		else update_feedback(vise.time.clock()) end
	end
	local polled = {}
	for tile, id in tile_app do
		local n = phone.app_poll(tile) -- always read, so a press while closing is not kept for later
		if type(n) == "number" and n > 0 then polled[id] = true end
	end
	local close_blocked = closing and vise.time.clock() - closing_started < MAX_CONTROL_BLOCK
	if close_blocked or vise.time.clock() < block_until then
		for _, c in BLOCK do call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, c, false) end
	end
	if closing then
		local ok, restored = pcall(give_back)
		if ok and restored then
			closing = false
			drop_frames() -- only now: the game may have been drawing the last one until the screen went back
		elseif not close_blocked and not closing_warned then
			closing_warned = true
			log("restore pending after phone change; gameplay controls released" .. (if ok then "" else ": " .. tostring(restored)))
		end
		return
	end
	if phone.is_open() then
		for id in polled do open(id) break end
	end
	if not open_app then return end
	if not phone.is_open() then
		close("phone put away")
		return
	end
	for _, c in BLOCK do call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, c, false) end
	local t = vise.time.clock()
	for i, p in PAD do
		if fruit_loading and p[2] ~= "b" then
			held[p[1]] = nil
			continue
		end
		local ok, down = pcall(vise.input.pad_just_pressed, p[1])
		if ok and down then
			to_host({ t = "pad", b = p[2] })
			if i <= 4 then held[p[1]] = t + REPEAT_DELAY end
		elseif i <= 4 and held[p[1]] then
			local ok2, still = pcall(vise.input.pad_is_down, p[1])
			if not (ok2 and still) then
				held[p[1]] = nil
			elseif t >= held[p[1]] then
				held[p[1]] = t + REPEAT_EVERY
				to_host({ t = "pad", b = p[2], r = true })
			end
		end
	end
	run_queued()
	play_feedback()
	local now = vise.time.clock()
	for id, c in calls do
		if now - c.at > CALL_TIMEOUT then
			calls[id] = nil
			to_host({ t = "reply", id = id, ok = false, v = "no script answered" })
		end
	end
	render(dt)
end

local last_error = nil
vise.on_tick(function(dt)
	local ok, err = pcall(tick, dt or 1 / 30)
	if not ok then
		if open_app then
			close("error: " .. tostring(err))
		elseif err ~= last_error then
			log(tostring(err))
		end
		last_error = err
	end
end)

vise.on_unload(function(reason)
	if reason ~= "shutdown" then release_feedback() end
	if open_app then close("unloading") end
	pcall(give_back)
	drop_frames()
	retry_releases()
	if reason ~= "shutdown" then
		if fruit_splash then pcall(vise.gameui.picture_release, fruit_splash.key) end
		for tile in tile_app do pcall(phone.app_remove, tile) end
		for _, a in apps do
			if a.icon_key then pcall(vise.gameui.picture_release, a.icon_key) end
		end
	end
end)

log(VERSION .. " loaded")
