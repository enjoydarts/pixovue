// Optional anonymous local check. Requires Playwright and an available Chrome.
import {chromium} from 'playwright';
import {parseGeminiRenderedStatus} from '../server/src/infra-gemini-status.ts';
const browser=await chromium.launch({headless:true,...(process.env.PIXOVUE_CHROME_PATH?{executablePath:process.env.PIXOVUE_CHROME_PATH}:{})});
try{
 const page=await browser.newPage();
 await page.goto('https://aistudio.google.com/status',{waitUntil:'domcontentloaded',timeout:15000});
 await page.locator('[data-testid="service-name"]').first().waitFor({timeout:15000});
 const observations=[];
 for(const tier of ['all','paid','free']){
  const button=page.getByTestId(`tier-filter-${tier}`);
  if(await button.getAttribute('aria-selected')!=='true')await button.click();
  await page.waitForFunction(t=>document.querySelector(`[data-testid="tier-filter-${t}"]`)?.getAttribute('aria-selected')==='true'&&document.querySelector('.status-content')?.textContent?.trim(),tier,{timeout:10000});
  // Allow Angular to replace the selected tier's status banner.
  await page.waitForTimeout(500);
  observations.push({tier,...parseGeminiRenderedStatus(await page.content())});
 }
 process.stdout.write(JSON.stringify({source:'https://aistudio.google.com/status',observedAt:new Date().toISOString(),observations},null,2)+'\n');
 if(observations.some(o=>o.status!=='ok'))process.exitCode=1;
}finally{await browser.close()}
