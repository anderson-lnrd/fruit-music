const fs=require('node:fs'),path=require('node:path'),{execFileSync}=require('node:child_process');
const script=fs.readFileSync(path.join(__dirname,'../runtime/scripts/phone_kit_runtime.luau'),'utf8');
const file=path.join(__dirname,'.splash-test-'+process.pid+'.luau');
const mocks=`
local now,draw,host=0,nil,nil
local sw,sh=1080*690/1206,1080
local splash="phone_kit/apps/leonida/fruit-splash.png"
local heard,failed,missing={},false,nil
local active,created,freed={},0,0
local names={Phone_SoundSet_Default=20, menu_navigate=21, menu_accept=22, menu_back=23,notification=24}
local D={
  width=function() return sw end,height=function() return sh end,
  rect=function(x,y,w,h,c) draw=c[1] end,
  image=function(p,x,y,w,h)
    if p.key=="tile" then assert(x*2+w==sw and y*2+h==sh and w==h) end
    if p.key==splash then assert(x==0 and y==0 and w==sw and h==sh) end
    draw=p.key
  end
}
local vise={
  joaat=function(name) return assert(names[name]) end,
  native={call=function(name,sig,id,cue,options)
    if name=="AUDIO::_AUDIO_SOUNDBANK_CREATE" then
      assert(sig=="u32,b->i32" and id==20 and cue==false)
      return 0
    elseif name=="AUDIO::_AUDIO_SOUNDBANK_CHECK_SOUND_EXISTS" then
      assert(sig=="i32,u32->b" and id==0)
      return cue~=missing
    elseif name=="AUDIO::_AUDIO_SOUNDBANK_SOUND_CREATE" then
      assert(sig=="i32,u32,sbuf->i32" and id==0 and cue~=missing and cue~=names.notification)
      assert(buffer.len(options)==88 and buffer.readu32(options,32)==0)
      created+=1
      active[created]={cue=cue,opts=options}
      return created
    elseif name=="AUDIO::_AUDIO_SOUNDBANK_SOUND_PREPARE" then
      assert(active[id] and sig=="i32->")
      active[id].prepared=true
    elseif name=="AUDIO::_AUDIO_SOUNDBANK_SOUND_PLAY" then
      assert(sig=="i32,sbuf->" and active[id].prepared and active[id].opts==cue)
      if failed then error("unavailable") end
      table.insert(heard,active[id].cue)
    elseif name=="AUDIO::_AUDIO_SOUNDBANK_SOUND_IS_PLAYING" then
      assert(active[id] and sig=="i32->b")
      return now==3.5
    elseif name=="AUDIO::_AUDIO_SOUNDBANK_SOUND_STOP" then
      assert(sig=="i32,i32->" and cue==0)
      active[id].stopped=true
    elseif name=="AUDIO::_AUDIO_SOUNDBANK_SOUND_CLEANUP" then
      assert(active[id].stopped and sig=="i32->")
      active[id]=nil
    elseif name=="AUDIO::_AUDIO_SOUNDBANK_CLEANUP" then
      assert(id==0 and next(active)==nil)
      freed+=1
    else error(name) end
  end},time={clock=function() return now end},
  gameui={phone={app_add=function() return 1 end},picture_load=function(p) return p end},
  events={emit=function() end,on=function(name,f) if name=="phone_kit.host" then host=f end end},
  on_tick=function() end,on_unload=function() end,log=function() end
}
`;
const checks=`
host({t="apps",list={{id="leonida",icon="tile"}}})
local function expect(value) draw_page() assert(draw==value,tostring(draw)) end
local function frame(n) host({t="frame",seq=n,path="frame"..n}) end
local function ready(app) host({t="emit",app=app,name="fruit.ui.ready"}) end
local function feedback(action,app)
    host({t="emit",app=app or "leonida",name="fruit.ui.feedback",v=action})
end
open("leonida") expect(splash)
frame(1) ready("other") now=1 expect(splash)
ready("leonida") frame(2) now=2 expect(splash)
rt.attached=true expect(splash)
feedback("open") play_feedback() assert(#heard==0)
now=3.49 expect(splash)
now=3.5 expect("frame2")
feedback("move","other") feedback("notification") play_feedback() assert(#heard==0)
feedback("move") feedback("move") play_feedback()
assert(#heard==1 and heard[1]==21)
update_feedback(now+0.02) assert(fruit_logged.menu_navigate=="playing")
now+=0.01 feedback("move") play_feedback() assert(#heard==1)
feedback("open") play_feedback() assert(heard[2]==22)
feedback("back") play_feedback() assert(heard[3]==23)
failed=true feedback("open") play_feedback() assert(#heard==3)
assert(created==4 and freed==1 and next(active)==nil)
failed=false feedback("back")
close("test") frames={} open("leonida") expect(splash)
play_feedback() assert(#heard==3)
frame(3) ready("leonida") now=4.99 expect(splash)
now=5.02 expect("frame3")
missing=23 feedback("back") play_feedback() assert(#heard==3 and created==4)
feedback("open") play_feedback() assert(#heard==4)
update_feedback(now+0.10) assert(next(active)~=nil)
update_feedback(now+0.26) assert(next(active)==nil)
assert(fruit_logged.menu_accept=="unobserved")
release_feedback() assert(freed==2 and next(active)==nil)
close("test") frames={} open("other") expect(11) frame(4) expect("frame4")
feedback("open","other") play_feedback() assert(#heard==4)
close("test") frames={} open("leonida") expect(splash)
now=7 expect(splash) frame(5) expect(splash) now=9.02 expect("frame5")
missing=24 feedback("open") play_feedback()
assert(freed==3 and #heard==4 and next(active)==nil)
close("test") frames={} fruit_splash=nil open("leonida") expect("tile")
print("Splash: cold start, early frame, reopen, other apps and fallback OK")
`;
try{
  fs.writeFileSync(file,mocks+script.replace('local D = require("ui_kit_draw")','')+checks);
  execFileSync(process.env.LUAU || 'luau',[file],{stdio:'inherit'});
}finally{fs.unlinkSync(file);}
