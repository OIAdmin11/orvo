// node shots.js OUTDIR  -- screenshots of every slide + dashboard at 390x844 (mock servers on 8821/8822)
const {chromium}=require('playwright-core');
const out=process.argv[2];
(async()=>{
 const b=await chromium.launch({executablePath:'/usr/bin/google-chrome',args:['--no-sandbox']});
 const ctx=await b.newContext({viewport:{width:390,height:844},deviceScaleFactor:2,isMobile:true,hasTouch:true});
 const p=await ctx.newPage(); const errs=[]; p.on('pageerror',e=>errs.push(e.message)); p.on('console',m=>{if(m.type()==='error')errs.push(m.text())});
 await p.request.post('http://127.0.0.1:8821/_reset');
 await p.goto('http://127.0.0.1:8821/'); const w=ms=>p.waitForTimeout(ms);
 const shot=async n=>{await p.screenshot({path:`${out}/${n}.png`});console.log('shot',n)};
 await w(1400); await shot('01-hi');
 await p.click('#next'); await w(2200); await shot('02-network-list');
 await p.click('.net[data-i="0"]'); await w(1200); await p.fill('#pass','oops1234'); await shot('03a-password');
 await p.click('#next'); await w(1400); await shot('03b-wrong-password');
 await p.fill('#pass','correct horse'); await p.click('#next'); await w(700); await shot('03c-connecting');
 await w(3200); await shot('03d-online');
 for (const [n,id,t] of [['04-pair-home-assistant','pair',1200],['05-tour-hey-orvo','wake',1500],['06-tour-home','home',1500],['07-tour-ask-anything','ask',2600],['08-tour-faces','faces',1000]]){
   await p.click('#next'); await w(t); await shot(n);}
 await p.click('.fb[data-f="fierce"]'); await w(900); await shot('08b-faces-fierce');
 await p.click('.fb[data-f="drinking"]'); await w(1400); await shot('08c-faces-ready-bull');
 await p.click('.fb[data-f="sleepy"]'); await w(1400); await shot('08d-faces-sleepy');
 await p.click('#next'); await w(1200); await shot('09-tour-timers');
 await p.click('#next'); await w(1100); await shot('10-all-set');
 const p2=await ctx.newPage(); p2.on('pageerror',e=>errs.push(e.message));
 await p2.goto('http://127.0.0.1:8822/'); await p2.waitForTimeout(1600); await p2.screenshot({path:`${out}/11-dashboard.png`});
 await p2.click('#dash .fb[data-f="thinking"]'); await p2.waitForTimeout(900); await p2.screenshot({path:`${out}/11b-dashboard-thinking.png`,fullPage:false});
 const d=await b.newContext({viewport:{width:1280,height:800}}); const p3=await d.newPage(); await p3.goto('http://127.0.0.1:8821/'); await p3.waitForTimeout(1400); await p3.screenshot({path:`${out}/12-desktop-welcome.png`});
 console.log('errors:',JSON.stringify(errs)); await b.close();
})();
