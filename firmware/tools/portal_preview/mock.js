// Mock of Orvo's HTTP API for previewing portal.html in a normal browser.
// Wi-Fi is set up on Orvo's touch screen, so the page always sees an Orvo that is online.
// ?mode=dash -> also paired with Home Assistant.
(function(){
var q=location.search,M={ha:/mode=dash/.test(q),face:"happy",t0:Date.now()};
function ok(o,ms){return new Promise(function(r){setTimeout(function(){r({ok:true,status:200,json:function(){return Promise.resolve(o)}})},ms||120)})}
function form(b){var o={};(b||"").split("&").forEach(function(kv){var p=kv.split("=");o[decodeURIComponent(p[0])]=decodeURIComponent((p[1]||"").replace(/\+/g," "))});return o}
window.fetch=function(u,opt){opt=opt||{};var path=u.split("?")[0];
 if(path==="/status")return ok({wifi:{connected:true,ssid:"Home Wi-Fi",ip:"192.0.2.50",rssi:-47,connecting:false,last_reason:0,last_reason_text:"",provisioned:true},
   ip:"192.0.2.50",ha:{connected:M.ha,streaming:M.ha,timers:0,wyoming_port:10700},
   face:M.face,name:"Orvo",hostname:"orvo.local",fw:"1.5.1",uptime_s:Math.floor((Date.now()-M.t0)/1000)+5400});
 if(path==="/face"){var g=form(opt.body);M.face=g.e==="drink"?"drinking":g.e;return ok({ok:true,face:M.face,hold:8})}
 return ok({})};
})();
