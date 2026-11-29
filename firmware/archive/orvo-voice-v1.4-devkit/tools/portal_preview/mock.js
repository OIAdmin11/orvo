// Mock of Orvo's HTTP API for previewing portal.html in a normal browser.
// ?mode=dash -> already set up (dashboard). Password "oops1234" -> friendly error demo.
(function(){
var q=location.search,M={connected:/mode=dash/.test(q),ssid:/mode=dash/.test(q)?"Home Wi-Fi":"",ha:/mode=dash/.test(q),hotspot:!/mode=dash/.test(q),face:"happy",pending:null,polls:0,t0:Date.now()};
var NETS=[{ssid:"Home Wi-Fi",rssi:-46,secure:true,auth:"WPA/WPA2"},{ssid:"Home-Guest",rssi:-58,secure:true,auth:"WPA2"},{ssid:"NETGEAR-5G",rssi:-69,secure:true,auth:"WPA2"},{ssid:"Hallway Printer",rssi:-74,secure:false,auth:"open"},{ssid:"xfinitywifi",rssi:-83,secure:false,auth:"open"}];
function ok(o,ms){return new Promise(function(r){setTimeout(function(){r({ok:true,status:200,json:function(){return Promise.resolve(o)}})},ms||120)})}
function form(b){var o={};(b||"").split("&").forEach(function(kv){var p=kv.split("=");o[decodeURIComponent(p[0])]=decodeURIComponent((p[1]||"").replace(/\+/g," "))});return o}
window.fetch=function(u,opt){opt=opt||{};var path=u.split("?")[0];
 if(path==="/status"){if(M.pending){M.polls++;if(M.polls>=2){M.connected=true;M.ssid=M.pending;M.pending=null}}
  return ok({wifi:{connected:M.connected,ssid:M.connected?M.ssid:(M.pending||""),ip:M.connected?"192.0.2.50":"-",rssi:M.connected?-47:0,connecting:!!M.pending,last_reason:0,last_reason_text:"",provisioned:M.connected},
   setup:{hotspot:M.hotspot,hotspot_failed:false,ssid:"Orvo-Setup",open:true,url:"http://192.168.4.1/"},ip:"192.0.2.50",ha:{connected:M.ha,streaming:M.ha,timers:0,wyoming_port:10700},
   face:M.face,name:"Orvo",hostname:"orvo.local",fw:"1.2.0-portal2",uptime_s:Math.floor((Date.now()-M.t0)/1000)+5400})}
 if(path==="/scan")return ok({ok:true,networks:NETS},1300);
 if(path==="/wifi"){var f=form(opt.body);if(f.pass==="oops1234")return ok({ok:false,error:"(4-way handshake timeout: usually a wrong password)",ssid:f.ssid},700);M.pending=f.ssid;M.polls=0;return ok({ok:true,ssid:f.ssid},400)}
 if(path==="/face"){var g=form(opt.body);M.face=g.e==="drink"?"drinking":g.e;return ok({ok:true,face:M.face,hold:8})}
 return ok({})};
})();
