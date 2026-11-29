const {chromium}=require('playwright-core');
(async()=>{const b=await chromium.launch({executablePath:'/usr/bin/google-chrome',args:['--no-sandbox']});
const p=await (await b.newContext({viewport:{width:390,height:844},deviceScaleFactor:2})).newPage();
await p.goto('http://127.0.0.1:8822/');await p.waitForTimeout(1200);
for(const m of process.argv.slice(3)){await p.evaluate(m=>{orvo.mood(m)},m);await p.waitForTimeout(900);await p.locator('#orvo').screenshot({path:`/tmp/m-${m}.png`});}
await b.close()})();
