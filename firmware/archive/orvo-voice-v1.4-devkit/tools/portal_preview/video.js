// node video.js OUT.mp4 -- records a phone-size walkthrough against mock_server.py on :8821
const {chromium}=require('playwright-core');
const {execSync}=require('child_process');const fs=require('fs');
(async()=>{const b=await chromium.launch({executablePath:'/usr/bin/google-chrome',args:['--no-sandbox']});
 const ctx=await b.newContext({viewport:{width:390,height:844},recordVideo:{dir:'/tmp/orvo_vid',size:{width:390,height:844}},hasTouch:true});
 const p=await ctx.newPage();await p.request.post('http://127.0.0.1:8821/_reset');
 await p.goto('http://127.0.0.1:8821/');const w=ms=>p.waitForTimeout(ms);
 await w(1900);await p.click('#next');await w(2000);
 await p.click('.net[data-i="0"]');await w(600);await p.type('#pass','correct horse',{delay:45});await w(300);
 await p.click('#next');await w(3400);
 for(const t of [1400,2600,1800,1800]){await p.click('#next');await w(t)}
 await p.click('#next');await w(600);
 for(const f of ['fierce','drinking','sleepy']){await p.click(`.fb[data-f="${f}"]`);await w(1300)}
 await p.click('#next');await w(1200);await p.click('#next');await w(2100);
 const v=p.video();await ctx.close();const src=await v.path();await b.close();
 execSync(`ffmpeg -loglevel error -y -i ${src} -vf "fps=30,scale=390:844:flags=lanczos,format=yuv420p" -c:v libx264 -crf 20 -preset slow -movflags +faststart ${process.argv[2]}`);
 console.log('video',process.argv[2]);})();
