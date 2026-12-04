// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The renderer sub-process half of NeonNet: the script that watches a page (MEDIA_HOOK_JS), the
// password manager's list and fill (PW_HOOK_JS), smooth scrolling (SMOOTH_JS), and the handlers that
// send their messages to the browser process.
//
// A renderer sub-process loads the same DLL, but the global `App g` of main.cpp is never filled in
// there, so this module is kept in its own file: it never sees `App`, and a stray `g.` is a compile
// error instead of a message nobody reads.

#include <windows.h>
#include <map>
#include <set>
#include <string>

#include "include/cef_render_process_handler.h"
#include "renderer.h"

namespace renderer {
namespace {

// The renderer scripts below run in the page's own JavaScript world, where the page can replace any built-in
// and call anything it can reach. MEDIA_HOOK_JS and PW_HOOK_JS make the browser process do things, so they
// are strict (the page cannot reach their functions through .caller or a stack trace), take the built-ins that
// matter before the page's scripts run, and open a player or fill a password only after a trusted event.

// Renderer side: tells the browser process when a page asks for DRM (the key system is missing from
// this build) or a video element fails with "format not supported". The page cannot call the
// reporter: it is removed from the global object by the same script that picks it up.
class MediaReporter : public CefV8Handler {
public:
    bool Execute(const CefString&, CefRefPtr<CefV8Value>, const CefV8ValueList& args, CefRefPtr<CefV8Value>&, CefString&) override {
        if (args.empty() || args.size() > 2 || !args[0]->IsString()) return true;
        CefRefPtr<CefV8Context> ctx = CefV8Context::GetCurrentContext();
        if (!ctx || !ctx->GetFrame()) return true;
        CefRefPtr<CefProcessMessage> msg = CefProcessMessage::Create("nn.media");
        msg->GetArgumentList()->SetString(0, args[0]->GetStringValue());
        if (args.size() == 2 && args[1]->IsString()) msg->GetArgumentList()->SetString(1, args[1]->GetStringValue());
        ctx->GetFrame()->SendProcessMessage(PID_BROWSER, msg);
        return true;
    }
    IMPLEMENT_REFCOUNTING(MediaReporter);
};

static const char* MEDIA_HOOK_JS =
    "(function(){'use strict';var r=window.__nn;try{delete window.__nn;}catch(e){}"
    "if(typeof r!=='function')return;var sent={};"
    // the time, and whether the user has just done something
    "var apply=Reflect.apply,now=Date.now,ua=navigator.userActivation,"
    "act=ua&&Object.getOwnPropertyDescriptor(Object.getPrototypeOf(ua),'isActive').get;"
    "function tell(k,x){if(sent[k])return;sent[k]=1;try{if(x)r(k,x);else r(k);}catch(e){}}"
    // ck: when the user last clicked a media element. A video with preload=none only fails after it is played.
    "var ck=0;function openv(v){var s=v.querySelector('source'),u=v.currentSrc||v.src||(s&&s.src)||'';"
    "if(/^https?:\\/\\//i.test(u))try{r('openplayer',u);}catch(x){}}"
    "try{var P=Navigator.prototype,o=P.requestMediaKeySystemAccess;"
    "if(typeof o==='function'){P.requestMediaKeySystemAccess=function(ks){var p=o.apply(this,arguments);"
    "try{if(/widevine|playready|fairplay/i.test(String(ks)))p.then(null,function(){tell('drm');});}catch(e){}return p;};}}catch(e){}"
    "try{document.addEventListener('error',function(e){var t=e.target;if(!e.isTrusted||!t)return;var v=null;"
    // a media element failed itself, or its last <source> failed (then the element has no error object, only networkState 3)
    "if((t.tagName==='VIDEO'||t.tagName==='AUDIO')&&t.error&&t.error.code===4)v=t;"
    "else if(t.tagName==='SOURCE'&&!t.nextElementSibling&&t.parentNode&&t.parentNode.networkState===3)v=t.parentNode;"
    "if(!v)return;if(ck&&now()-ck<8000){ck=0;openv(v);return;}var ct=String(document.contentType||'');"
    // a page that is nothing but the video (a direct link to a file)
    "if(window===window.top&&/^(video|audio)\\//i.test(ct)&&v.parentNode===document.body&&document.body.childElementCount===1)tell('mediadoc',ct);"
    "else tell('media');},true);}catch(e){}"
    // Clicking (play) on a video that cannot be played opens it in the system player, no menu needed.
    // The browser process checks the address again and ignores a second click while a copy is being made.
    // The built-in play button sends no click event to the page, only 'play'. Count it when the user just interacted.
    "try{document.addEventListener('play',function(e){var t=e.target;"
    "if(e.isTrusted&&t&&(t.tagName==='VIDEO'||t.tagName==='AUDIO')&&(!act||apply(act,ua,[])))ck=now();},true);}catch(e){}"
    "try{document.addEventListener('click',function(e){var t=e.target;"
    "if(!e.isTrusted||!t||(t.tagName!=='VIDEO'&&t.tagName!=='AUDIO'))return;"
    "var failed=(t.error&&t.error.code===4)||(t.networkState===3&&t.readyState===0);"
    "if(failed)openv(t);else ck=now();},true);}catch(e){}"
    // Sound: once a media element has played, check each second whether one really makes sound (playing, not
    // muted, volume above zero, and the decoder is still producing audio: webkitAudioDecodedByteCount grows)
    // and say so every second while it does. Sound made through the Web Audio API alone is not detected.
    "try{var tmr=0,nb=new WeakMap();function tick(){var a=false;try{var m=document.querySelectorAll('video,audio');"
    "for(var i=0;i<m.length&&i<50;i++){var e=m[i];if(e.paused||e.ended||e.muted||e.volume===0||e.readyState<3)continue;"
    "var b=e.webkitAudioDecodedByteCount,p=nb.get(e);nb.set(e,b);if(p!==undefined&&(b===undefined||b>p))a=true;}}catch(x){}"
    "if(a){try{r('audio','1');}catch(x){}}}"
    "['play','playing'].forEach(function(n){document.addEventListener(n,function(){if(!tmr)tmr=setInterval(tick,1000);},true);});}catch(e){}"
    // Typed text: report whether a text field, text area or editable area on the page holds text, so the
    // performance panel does not put the tab to sleep and lose it. Checked shortly after typing stops.
    "try{var dirty=false,dt=0;function scan(){var d=false;try{"
    "var q=document.querySelectorAll('textarea,input,[contenteditable]');"
    "for(var i=0;i<q.length&&i<300&&!d;i++){var e=q[i],tg=e.tagName,ty=String(e.type||'').toLowerCase();"
    "if(tg==='INPUT'){if(/^(hidden|checkbox|radio|button|submit|reset|image|file|range|color|search)$/.test(ty))continue;}"
    "else if(tg!=='TEXTAREA'&&!e.isContentEditable)continue;"
    "var v=tg==='INPUT'||tg==='TEXTAREA'?e.value:e.textContent;if(v&&/\\S/.test(v))d=true;}}catch(x){}"
    "if(d!==dirty){dirty=d;try{r('dirty',d?'1':'0');}catch(x){}}}"
    "['input','change'].forEach(function(n){document.addEventListener(n,function(){clearTimeout(dt);dt=setTimeout(scan,500);},true);});}catch(e){}"
    "})();";

static const char* PW_HOOK_JS = R"NNJS(
(function(){
'use strict';
var send=window.__nnp,reg=window.__nnpr;
try{delete window.__nnp;delete window.__nnpr;}catch(e){}
if(typeof send!=='function'||typeof reg!=='function'||window!==window.top)return;
var users=null,asked=false,focusEl=null,host=null,lastSub=0;
// what builds the list and listens for the click on it, so the page gets neither the list nor the click handler
var apply=Reflect.apply,parse=JSON.parse,
create=Document.prototype.createElement,append=Node.prototype.appendChild,listen=EventTarget.prototype.addEventListener,
shadow=Element.prototype.attachShadow,setText=Object.getOwnPropertyDescriptor(Node.prototype,'textContent').set;
function make(tag){return apply(create,document,[tag]);}
function put(parent,child){apply(append,parent,[child]);}
function say(el,text){apply(setText,el,[text]);}
function on(el,type,fn){apply(listen,el,[type,fn]);}
function vis(e){var s=e.getBoundingClientRect();return s.width>0&&s.height>0;}
function isPw(e){return !!e&&e.tagName==='INPUT'&&String(e.type).toLowerCase()==='password';}
function pwIn(scope){var q=scope.querySelectorAll('input[type=password]');for(var i=0;i<q.length;i++)if(vis(q[i]))return q[i];return null;}
function userOf(pw){var sc=pw.form||document,q=sc.querySelectorAll('input'),p=null;
for(var i=0;i<q.length;i++){var e=q[i];if(e===pw)break;var t=String(e.type||'text').toLowerCase();
if((t==='text'||t==='email'||t==='tel')&&vis(e)&&!e.disabled)p=e;}return p;}
function setv(e,v){try{var d=Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value');d.set.call(e,v);
e.dispatchEvent(new Event('input',{bubbles:true}));e.dispatchEvent(new Event('change',{bubbles:true}));}catch(x){}}
function hide(){if(host){host.remove();host=null;}}
// the list of saved user names, shown under the field the user clicked into (closed shadow DOM: the page cannot read it)
function show(list,el){hide();if(!list.length||document.activeElement!==el)return;
// no prototype: a getter the page puts on Object.prototype could otherwise turn "closed" into "open"
host=make('div');var sh=apply(shadow,host,[{__proto__:null,mode:'closed'}]);
var st=make('style');
say(st,'div{font:13px Consolas,monospace;background:#0a0420;border:1px solid #00e5ff;color:#e8d8ff;box-shadow:0 4px 18px #000a}'
+'b{display:block;padding:3px 10px;color:#ffd600;font-weight:normal;font-size:11px;letter-spacing:1px}'
+'a{display:block;padding:7px 10px;cursor:pointer}a:hover{background:#00e5ff;color:#12062c}');
var box=make('div'),h=make('b');say(h,'> SAVED PASSWORDS');put(box,h);
for(var i=0;i<list.length;i++)offer(box,list[i]);
put(sh,st);put(sh,box);
var r=el.getBoundingClientRect();
host.style.cssText='all:initial;position:fixed;z-index:2147483647;left:'+Math.max(0,r.left)+'px;top:'+(r.bottom+2)+'px;min-width:'+Math.max(180,r.width)+'px';
put(document.body||document.documentElement,host);}
function offer(box,u){var a=make('a');say(a,u||'(no user name)');
on(a,'mousedown',function(e){e.preventDefault();});
on(a,'click',function(e){if(!e.isTrusted)return;hide();try{send('get',u);}catch(x){}});put(box,a);}
reg(function(kind,a,b){
if(kind==='list'){try{users=parse(a);}catch(x){users=[];}show(users,focusEl);}
else if(kind==='fill'){var pw=pwIn(document);if(!pw)return;var u=userOf(pw);if(u&&a)setv(u,a);setv(pw,b);}
});
document.addEventListener('focusin',function(e){var el=e.target;if(!el||el.tagName!=='INPUT')return;
var pw=isPw(el)?el:(el.form?pwIn(el.form):null);if(!pw){hide();return;}
if(!isPw(el)&&userOf(pw)!==el){hide();return;}
focusEl=el;if(users===null&&!asked){asked=true;try{send('list');}catch(x){}}else if(users)show(users,el);},true);
document.addEventListener('mousedown',function(e){if(host&&e.target!==host)hide();},true);
document.addEventListener('keydown',function(e){if(e.key==='Escape')hide();},true);
// a login being sent: remember what was typed, the browser process asks to save it once the login worked
function watch(pw){var n=0,iv=setInterval(function(){n++;if(!pw.isConnected||!vis(pw)){clearInterval(iv);try{send('ok');}catch(x){}}else if(n>10)clearInterval(iv);},1000);}
function snap(sc){var pw=sc&&pwIn(sc);if(!pw||!pw.value)return;var now=Date.now();if(now-lastSub<1500)return;lastSub=now;
var u=userOf(pw);try{send('submit',JSON.stringify({u:u?u.value:'',p:pw.value}));}catch(x){}watch(pw);}
document.addEventListener('submit',function(e){if(e.isTrusted)snap(e.target);},true);
document.addEventListener('click',function(e){var t=e.target;if(!e.isTrusted||!t||!t.closest)return;
var b=t.closest('button,input[type=submit],input[type=button],[role=button]');if(!b)return;snap(b.form||b.closest('form')||document);},true);
document.addEventListener('keydown',function(e){if(e.key==='Enter'&&e.isTrusted&&isPw(e.target))snap(e.target.form||document);},true);
// every page reports whether it shows a password field: a page without one after a login means the login worked
function page(){setTimeout(function(){try{send('page',pwIn(document)?'1':'0');}catch(x){}},800);}
if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',page);else page();
})();
)NNJS";

static const char* SMOOTH_JS = R"NNJS(
(function(){
var reg=window.__nnpc;try{delete window.__nnpc;}catch(e){}
if(typeof reg!=='function'||window!==window.top)return;
var on=false,step=120,time=400,anim=null,raf=0;
reg(function(o,s,t){on=+o===1;step=+s||120;time=+t||400;if(!on)anim=null;});
function can(el,dy){var cs=getComputedStyle(el);if(!/^(auto|scroll)$/.test(cs.overflowY))return false;
if(el.scrollHeight<=el.clientHeight+1)return false;
return dy>0?el.scrollTop+el.clientHeight<el.scrollHeight-1:el.scrollTop>0;}
function targetFor(el,dy){var rd=document.getElementById('__nn_reader_host');if(rd&&rd.shadowRoot){var rw=rd.shadowRoot.querySelector('.nn-wrap');if(rw)return can(rw,dy)?rw:null;}for(;el&&el!==document.documentElement;el=el.parentElement)if(can(el,dy))return el;
var r=document.scrollingElement||document.documentElement;
return (dy>0?r.scrollTop+r.clientHeight<r.scrollHeight-1:r.scrollTop>0)?r:null;}
function run(el,delta){var max=el.scrollHeight-el.clientHeight,cur=el.scrollTop,base=(anim&&anim.el===el)?anim.to:cur;
var to=Math.max(0,Math.min(max,base+delta));if(to===cur&&!anim)return;
anim={el:el,from:cur,to:to,t0:0};if(!raf)raf=requestAnimationFrame(tick);}
function tick(now){raf=0;if(!anim)return;if(!anim.t0)anim.t0=now;var p=Math.max(0,Math.min(1,(now-anim.t0)/time)),e=1-Math.pow(1-p,3);
anim.el.scrollTo({top:anim.from+(anim.to-anim.from)*e,behavior:'instant'});
if(p<1)raf=requestAnimationFrame(tick);else anim=null;}
// mouse wheel: the page's own handlers run first (this one is on the window, in the bubbling phase), and a page that
// already handled the wheel is left alone. A precision touchpad is already smooth and keeps rolling by itself, so its
// whole gesture is left to the browser: animating any part of it makes the page move on after the gesture. Its steps
// are small or fractional, or, in a fast swipe, big ones that are not the 120 a wheel notch has in wheelDeltaY. A step
// of exactly 120 right after such a step belongs to the gesture too.
var pad=-1e9;
addEventListener('wheel',function(e){
if(!on||e.defaultPrevented||e.ctrlKey||e.shiftKey||e.altKey||e.metaKey||e.deltaMode===2)return;
var dy=e.deltaY;if(!dy)return;
if(e.deltaMode===0){if(Math.abs(dy)<40||dy%1!==0||e.wheelDeltaY%120!==0){pad=e.timeStamp;anim=null;return;}
if(e.timeStamp-pad<500)return;}
if(Math.abs(e.deltaX)>Math.abs(dy))return;
var el=targetFor(e.target,dy);if(!el)return;
e.preventDefault();run(el,(e.deltaMode===1?dy*40:dy)*step/100);},{passive:false});
// keyboard: arrows, space, page up and down, home and end, but never in a text field or on a control that uses the key
addEventListener('keydown',function(e){
if(!on||e.defaultPrevented||e.ctrlKey||e.altKey||e.metaKey)return;
var t=e.target,tg=t&&t.tagName;
if(tg==='INPUT'||tg==='TEXTAREA'||tg==='SELECT'||tg==='OBJECT'||tg==='EMBED'||tg==='VIDEO'||tg==='AUDIO'||(t&&t.isContentEditable))return;
var k=e.key,r=document.scrollingElement||document.documentElement,h=r.clientHeight,d=0;
if(k===' '){if(tg==='BUTTON'||tg==='A'||tg==='SUMMARY'||(t&&t.getAttribute&&t.getAttribute('role')))return;d=(e.shiftKey?-1:1)*h*0.87;}
else if(e.shiftKey)return;
else if(k==='ArrowDown')d=40*step/100;else if(k==='ArrowUp')d=-40*step/100;
else if(k==='PageDown')d=h*0.87;else if(k==='PageUp')d=-h*0.87;
else if(k==='Home')d=-r.scrollTop;else if(k==='End')d=r.scrollHeight;
else return;
if(!d)return;var el=targetFor(t,d>0?1:-1);if(!el)return;e.preventDefault();run(el,d);},{passive:false});
})();
)NNJS";

// Renderer side of the password manager. "send" passes a message to the browser process; "reg" gives the
// renderer the page function that receives the answers (it is kept here, out of the page's reach).
struct PwRecv { CefRefPtr<CefV8Context> ctx; CefRefPtr<CefV8Value> fn; };
static std::map<std::string, PwRecv> g_pwRecv;   // renderer process: by frame
static std::map<std::string, PwRecv> g_cfgRecv;  // the smooth scrolling script's receiver, by frame

class PwReporter : public CefV8Handler {
public:
    bool Execute(const CefString& name, CefRefPtr<CefV8Value>, const CefV8ValueList& args, CefRefPtr<CefV8Value>&, CefString&) override {
        CefRefPtr<CefV8Context> ctx = CefV8Context::GetCurrentContext();
        if (!ctx || !ctx->GetFrame() || !ctx->GetFrame()->IsMain()) return true;
        if (name == "regcfg") {
            if (args.size() == 1 && args[0]->IsFunction()) g_cfgRecv[ctx->GetFrame()->GetIdentifier().ToString()] = { ctx, args[0] };
            return true;
        }
        if (name == "reg") {
            if (args.size() == 1 && args[0]->IsFunction()) g_pwRecv[ctx->GetFrame()->GetIdentifier().ToString()] = { ctx, args[0] };
            return true;
        }
        if (args.empty() || args.size() > 3 || !args[0]->IsString()) return true;
        CefRefPtr<CefProcessMessage> msg = CefProcessMessage::Create("nn.pw");
        for (size_t i = 0; i < args.size(); i++) if (args[i]->IsString()) msg->GetArgumentList()->SetString(i, args[i]->GetStringValue());
        ctx->GetFrame()->SendProcessMessage(PID_BROWSER, msg);
        return true;
    }
    IMPLEMENT_REFCOUNTING(PwReporter);
};

// The size the extension popup page wants, reported by the script of extpopup::PopupScript().
class ExtPopupSize : public CefV8Handler {
public:
    bool Execute(const CefString&, CefRefPtr<CefV8Value>, const CefV8ValueList& args, CefRefPtr<CefV8Value>&, CefString&) override {
        CefRefPtr<CefV8Context> ctx = CefV8Context::GetCurrentContext();
        if (!ctx || !ctx->GetFrame() || !ctx->GetFrame()->IsMain() || args.size() != 2) return true;
        for (const auto& a : args) if (!a->IsInt() && !a->IsUInt() && !a->IsDouble()) return true;
        CefRefPtr<CefProcessMessage> msg = CefProcessMessage::Create("nn.extpopup.size");
        msg->GetArgumentList()->SetInt(0, (int)args[0]->GetDoubleValue());
        msg->GetArgumentList()->SetInt(1, (int)args[1]->GetDoubleValue());
        ctx->GetFrame()->SendProcessMessage(PID_BROWSER, msg);
        return true;
    }
    IMPLEMENT_REFCOUNTING(ExtPopupSize);
};

class Renderer : public CefRenderProcessHandler {
public:
    void OnBrowserCreated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefDictionaryValue> extra) override {
        if (extra && extra->HasKey("nnExtPopup")) extPopupBrowsers_.insert(browser->GetIdentifier());
    }
    void OnBrowserDestroyed(CefRefPtr<CefBrowser> browser) override { extPopupBrowsers_.erase(browser->GetIdentifier()); }

    void OnContextCreated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context) override {
        if (frame->IsMain()) {
            // Which process runs this tab: the performance panel measures and limits it.
            CefRefPtr<CefProcessMessage> pm = CefProcessMessage::Create("nn.pid");
            pm->GetArgumentList()->SetInt(0, (int)GetCurrentProcessId());
            frame->SendProcessMessage(PID_BROWSER, pm);
        }
        std::string url = frame->GetURL();
        if (frame->IsMain() && url.rfind("chrome-extension://", 0) == 0 && extPopupBrowsers_.count(browser->GetIdentifier())) {
            // The popup of an extension reports the size it wants through this (see extpopup::PopupScript(), which
            // the browser process adds as a "new document" script: chrome.tabs does not exist yet at this point).
            context->GetGlobal()->SetValue("__nnExtPopupSize", CefV8Value::CreateFunction("size", new ExtPopupSize()), V8_PROPERTY_ATTRIBUTE_NONE);
            return;
        }
        if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return;
        if (url.rfind("https://chrome.neonnet.ui/", 0) == 0) return;
        bool isUi = url.rfind("https://neonnet.ui/", 0) == 0;
        CefRefPtr<CefV8Value> ret; CefRefPtr<CefV8Exception> ex;
        if (!isUi) {
            context->GetGlobal()->SetValue("__nn", CefV8Value::CreateFunction("r", new MediaReporter()), V8_PROPERTY_ATTRIBUTE_NONE);
            context->Eval(MEDIA_HOOK_JS, "", 0, ret, ex);
        }
        if (frame->IsMain()) {
            CefRefPtr<PwReporter> pw = new PwReporter();
            if (!isUi) {
                context->GetGlobal()->SetValue("__nnp", CefV8Value::CreateFunction("send", pw), V8_PROPERTY_ATTRIBUTE_NONE);
                context->GetGlobal()->SetValue("__nnpr", CefV8Value::CreateFunction("reg", pw), V8_PROPERTY_ATTRIBUTE_NONE);
                context->Eval(PW_HOOK_JS, "", 0, ret, ex);
            }
            context->GetGlobal()->SetValue("__nnpc", CefV8Value::CreateFunction("regcfg", pw), V8_PROPERTY_ATTRIBUTE_NONE);
            context->Eval(SMOOTH_JS, "", 0, ret, ex);
        }
    }
    void OnContextReleased(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context>) override {
        g_pwRecv.erase(frame->GetIdentifier().ToString());
        g_cfgRecv.erase(frame->GetIdentifier().ToString());
    }
    // The browser process answers the password manager: the list of saved user names, or the login to fill in.
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, CefProcessId, CefRefPtr<CefProcessMessage> message) override {
        if (message->GetName() == "nn.cfg") {
            auto ci = g_cfgRecv.find(frame->GetIdentifier().ToString());
            if (ci == g_cfgRecv.end()) return true;
            CefRefPtr<CefListValue> c = message->GetArgumentList();
            CefV8ValueList cargs;
            for (size_t i = 0; i < 3; i++) cargs.push_back(CefV8Value::CreateInt(c->GetInt(i)));
            ci->second.ctx->Enter();
            ci->second.fn->ExecuteFunction(nullptr, cargs);
            ci->second.ctx->Exit();
            return true;
        }
        if (message->GetName() != "nn.pw") return false;
        auto it = g_pwRecv.find(frame->GetIdentifier().ToString());
        if (it == g_pwRecv.end()) return true;
        CefRefPtr<CefListValue> a = message->GetArgumentList();
        CefV8ValueList args;
        for (size_t i = 0; i < 3; i++) args.push_back(CefV8Value::CreateString(a->GetString(i)));
        it->second.ctx->Enter();
        it->second.fn->ExecuteFunction(nullptr, args);
        it->second.ctx->Exit();
        return true;
    }

private:
    std::set<int> extPopupBrowsers_;   // the browsers made for an extension popup

    IMPLEMENT_REFCOUNTING(Renderer);
};

}  // namespace

CefRefPtr<CefRenderProcessHandler> Handler() {
    static CefRefPtr<Renderer> handler = new Renderer();
    return handler;
}

}  // namespace renderer
