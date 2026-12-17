const {chromium}=require('playwright'),assert=require('node:assert'),fs=require('fs');
(async()=>{
 const browser=await chromium.launch({executablePath:process.env.CHROME||'/usr/bin/chromium',args:['--no-sandbox']});
 try{
 const page=await browser.newPage();
 page.on('pageerror',e=>{throw e});
 const wav='desktop/build/fixtures/sequence.wav';
 await page.setContent(fs.readFileSync('web/editor.html','utf8').replace('__DEMO__',fs.readFileSync(wav).toString('base64')));
 await page.click('#demo');await page.waitForFunction(()=>document.querySelectorAll('#pads button').length>0);
 const count=()=>page.locator('#pads button').count();
 console.log(await count());assert.equal(await count(),16);
 await page.click('#one');await page.click('#stop');
 await page.click('#all');await page.click('#stop');
 const start=await page.evaluate(()=>clips[0].b);
 const rect=await page.locator('canvas').boundingBox();
 await page.mouse.move(rect.x+rect.width*start/576000,rect.y+90);
 await page.mouse.down();await page.mouse.move(rect.x+rect.width*start/576000-6,rect.y+90);await page.mouse.up();
 assert((await page.evaluate(()=>clips[0].b))<start);
 await page.click('#detect');
 const download=async path=>{
 const d=page.waitForEvent('download');await page.click('#save');await (await d).saveAs(path);
 };
 await download('desktop/build/full.vcb');
 await page.click('#remove');await download('desktop/build/test.vcb');
 const bad=fs.readFileSync('desktop/build/test.vcb');bad[18]^=1;fs.writeFileSync('desktop/build/bad.vcb',bad);
 await page.setInputFiles('#file',wav);await page.waitForFunction(()=>document.querySelectorAll('#pads button').length===16);
 await page.click('#pads button');await page.click('#split');assert.equal(await count(),17);
 console.log('PASS');
 }finally{await browser.close()}
})();
