// Optional mock API browser integration test. Requires Playwright and Chromium.
const { chromium }=require('playwright');
const fs=require('fs'), path=require('path');
(async()=>{
  const pageHtml=fs.readFileSync(path.join(__dirname,'../main/index.html'),'utf8');
  const browser=await chromium.launch({headless:true,args:['--no-sandbox'],...(process.env.CHROMIUM_PATH?{executablePath:process.env.CHROMIUM_PATH}:{})});
  try {
    const page=await browser.newPage({viewport:{width:1000,height:850}});
    const errors=[];
    page.on('pageerror',e=>errors.push(e.message));
    let mode='upload', saved=false;
    await page.route('http://saturn.test/**',async route=>{
      const path=new URL(route.request().url()).pathname;
      if(path==='/')return route.fulfill({contentType:'text/html',body:pageHtml});
      if(route.request().headers()['x-saturn-key']!=='prototype-test-key')return route.fulfill({status:401,body:'Dashboard key required'});
      if(path==='/api/status')return route.fulfill({json:{mode,storage_ready:true,uart_enabled:false,uart_initialized:false,confirmed:false,state:'unknown',filename:'',current_bytes:0,total_bytes:0,z_mm:null,controls_enabled:false}});
      if(path==='/api/files')return route.fulfill({json:{files:saved?[{name:'gnome.ctb',size:1048576}]:[],truncated:false}});
      if(path==='/api/upload'){
        if(route.request().method()!=='POST'||route.request().headers()['x-filename']!=='gnome.ctb')throw new Error('invalid upload request');
        saved=true;return route.fulfill({status:201,body:'File saved'});
      }
      if(path==='/api/mode'){mode=route.request().headers()['x-storage-mode'];return route.fulfill({status:202,body:'Mode saved. Restarting.'})}
      return route.fulfill({status:404});
    });
    await page.goto('http://saturn.test/');
    await page.locator('#key').fill('prototype-test-key');await page.locator('#connect').click();
    await page.locator('#dashboard').waitFor({state:'visible'});
    if(!await page.locator('#controlCard').isHidden())throw new Error('Controls should be hidden');
    await page.locator('#file').setInputFiles({name:'gnome.ctb',mimeType:'application/octet-stream',buffer:Buffer.alloc(1048576)});
    await page.locator('#send').click();
    await page.getByText('Saved successfully').waitFor();
    await page.getByText('gnome.ctb',{exact:true}).waitFor();
    if(process.env.SATURN_SCREENSHOT)await page.screenshot({path:process.env.SATURN_SCREENSHOT});
    await page.setViewportSize({width:400,height:850});
    if(await page.evaluate(()=>document.documentElement.scrollWidth>innerWidth))throw new Error('mobile overflow');
    if(errors.length)throw new Error(errors.join('; '));
    console.log('Mock browser dashboard: login, upload, listing, control gating and mobile no-overflow passed.');
  } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exit(1)});
