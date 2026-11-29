#!/usr/bin/env python3
"""Mock of Orvo's HTTP API serving the real main/portal.html (gzip, like the firmware).
Wi-Fi is set up on Orvo's touch screen, so the page only ever sees an Orvo that is online.
usage: mock_server.py PORT [dash]   -- 'dash' = also paired with Home Assistant. POST /_reset resets state."""
import http.server, json, sys, time, gzip, os, urllib.parse
ROOT=os.path.dirname(os.path.abspath(__file__))
PAGE=os.path.join(ROOT,'../../main/portal.html')
DASH=len(sys.argv)>2 and sys.argv[2]=='dash'
def fresh(): return dict(ha=DASH,face="happy",t0=time.time())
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
        return {"wifi":{"connected":True,"ssid":"Home Wi-Fi","ip":"192.0.2.50","rssi":-47,
                "connecting":False,"last_reason":0,"last_reason_text":"","provisioned":True},
                "ip":"192.0.2.50","ha":{"connected":S['ha'],"streaming":S['ha'],"timers":0,"wyoming_port":10700},
                "face":S['face'],"name":"Orvo","hostname":"orvo.local","fw":"1.5.1","uptime_s":int(time.time()-S['t0'])+5400}
    def do_GET(self):
        p=self.path.split('?')[0]
        if p=='/': return self.send(200,gzip.compress(open(PAGE,'rb').read(),9),'text/html; charset=utf-8',True)
        if p=='/status': return self.j(self.status())
        self.j({"error":"nf"},404)
    def do_POST(self):
        n=int(self.headers.get('Content-Length') or 0); body=self.rfile.read(n).decode()
        f={k:v[0] for k,v in urllib.parse.parse_qs(body,keep_blank_values=True).items()}
        p=self.path.split('?')[0]
        if p=='/_reset': S.clear(); S.update(fresh()); return self.j({"ok":True})
        if p=='/face': S['face']='drinking' if f.get('e')=='drink' else f.get('e','happy'); return self.j({"ok":True,"face":S['face'],"hold":8})
        self.j({"error":"nf"},404)
http.server.ThreadingHTTPServer(('127.0.0.1',int(sys.argv[1])),H).serve_forever()
