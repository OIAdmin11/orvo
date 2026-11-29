// node shots.js OUTDIR  -- screenshots of the tour slides + dashboard at 390x844 (mock servers on 8821/8822)
const {chromium}=require('playwright-core');
const out=process.argv[2];
(async()=>{
 const b=await chromium.launch({executablePath:'/usr/bin/google-chrome',args:['--no-sandbox']});
 const ctx=await b.newContext({viewport:{width:390,height:844},deviceScaleFactor:2,isMobile:true,hasTouch:true});
 const p=await ctx.newPage(); const errs=[]; p.on('pageerror',e=>errs.push(e.message)); p.on('console',m=>{if(m.type()==='error')errs.push(m.text())});
 await p.request.post('http://127.0.0.1:8821/_reset');
 const w=ms=>p.waitForTimeout(ms);
 const shot=async n=>{await p.screenshot({path:`${out}/${n}.png`});console.log('shot',n)};
 // Wi-Fi is set up on Orvo's touch screen; the page opens on the dashboard, the tour is ?tour
 await p.goto('http://127.0.0.1:8821/?tour'); await w(1400); await shot('01-hi');
 for (const [n,t] of [['04-pair-home-assistant',1200],['05-tour-hey-orvo',1500],['06-tour-home',1500],['07-tour-ask-anything',2600],['08-tour-faces',1000]]){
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
