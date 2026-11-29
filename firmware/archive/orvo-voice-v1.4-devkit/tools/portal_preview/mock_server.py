#!/usr/bin/env python3
"""Mock of Orvo's HTTP API serving the real main/portal.html (gzip, like the firmware).
usage: mock_server.py PORT [dash]   -- 'dash' = already online + paired. POST /_reset resets state."""
import http.server, json, sys, time, gzip, os, urllib.parse, threading
ROOT=os.path.dirname(os.path.abspath(__file__))
PAGE=os.path.join(ROOT,'../../main/portal.html')
DASH=len(sys.argv)>2 and sys.argv[2]=='dash'
NETS=[{"ssid":"Home Wi-Fi","rssi":-46,"secure":True,"auth":"WPA/WPA2"},{"ssid":"Home-Guest","rssi":-58,"secure":True,"auth":"WPA2"},
      {"ssid":"NETGEAR-5G","rssi":-69,"secure":True,"auth":"WPA2"},{"ssid":"Hallway Printer","rssi":-74,"secure":False,"auth":"open"},
      {"ssid":"xfinitywifi","rssi":-83,"secure":False,"auth":"open"}]
def fresh(): return dict(connected=DASH,ssid="Home Wi-Fi" if DASH else "",ha=DASH,hotspot=not DASH,face="happy",pending=None,polls=0,t0=time.time())
S=fresh()
class H(http.server.BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"
    def log_message(self,*a): pass
    def send(self,code,body,ctype,gz=False):
        self.send_response(code);self.send_header('Content-Type',ctype);self.send_header('Content-Length',str(len(body)))
        if gz: self.send_header('Content-Encoding','gzip')
        self.send_header('Cache-Control','no-store');self.end_headers();self.wfile.write(body)
    def j(self,o,code=200): self.send(code,json.dumps(o).encode(),'application/json')
    def status(self):
        if S['pending']:
            S['polls']+=1
            if S['polls']>=2: S.update(connected=True,ssid=S['pending'],pending=None)
        c=S['connected']
        return {"wifi":{"connected":c,"ssid":S['ssid'] if c else (S['pending'] or ""),"ip":"192.0.2.50" if c else "-","rssi":-47 if c else 0,
                "connecting":bool(S['pending']),"last_reason":0,"last_reason_text":"","provisioned":c},
                "setup":{"hotspot":S['hotspot'],"hotspot_failed":False,"ssid":"Orvo-Setup","open":True,"url":"http://192.168.4.1/"},
                "ip":"192.0.2.50","ha":{"connected":S['ha'],"streaming":S['ha'],"timers":0,"wyoming_port":10700},
                "face":S['face'],"name":"Orvo","hostname":"orvo.local","fw":"1.2.0-portal2","uptime_s":int(time.time()-S['t0'])+5400}
    def do_GET(self):
        p=self.path.split('?')[0]
        if p=='/': return self.send(200,gzip.compress(open(PAGE,'rb').read(),9),'text/html; charset=utf-8',True)
        if p=='/status': return self.j(self.status())
        if p=='/scan': time.sleep(1.3); return self.j({"ok":True,"networks":NETS})
        self.j({"error":"nf"},404)
    def do_POST(self):
        n=int(self.headers.get('Content-Length') or 0); body=self.rfile.read(n).decode()
        f={k:v[0] for k,v in urllib.parse.parse_qs(body,keep_blank_values=True).items()}
        p=self.path.split('?')[0]
        if p=='/_reset': S.clear(); S.update(fresh()); return self.j({"ok":True})
        if p=='/wifi':
            time.sleep(.4)
            if f.get('pass')=='oops1234': return self.j({"ok":False,"error":"(4-way handshake timeout: usually a wrong password)"},400)
            S.update(pending=f.get('ssid'),polls=0); return self.j({"ok":True,"ssid":f.get('ssid')})
        if p=='/face': S['face']='drinking' if f.get('e')=='drink' else f.get('e','happy'); return self.j({"ok":True,"face":S['face'],"hold":8})
        self.j({"error":"nf"},404)
http.server.ThreadingHTTPServer(('127.0.0.1',int(sys.argv[1])),H).serve_forever()
