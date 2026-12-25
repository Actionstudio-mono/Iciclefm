import sys, time
from playwright.sync_api import sync_playwright
URL='file://'+sys.argv[1]
LV="""async()=>{const ac=window.__ac;if(!window.__an){window.__an=ac.createAnalyser();window.__an.fftSize=16384;(node||window.__sp).connect(window.__an)}await new Promise(r=>setTimeout(r,450));const b=new Float32Array(16384);window.__an.getFloatTimeDomainData(b);let p=0;for(const x of b)p=Math.max(p,Math.abs(x));const f=new Float32Array(8192);window.__an.getFloatFrequencyData(f);let m=0;for(let i=1;i<8192;i++)if(f[i]>f[m])m=i;return [p,m*ac.sampleRate/16384,ac.sampleRate,window.__mode,ac.state]}"""
with sync_playwright() as p:
    b=p.chromium.launch(executable_path='/usr/bin/google-chrome',args=['--no-sandbox']); c=b.new_context(viewport={'width':1366,'height':900}); g=c.new_page(); er=[]
    g.on('console',lambda m: er.append(m.text) if m.type=='error' else None); g.on('pageerror',lambda e: er.append(str(e)))
    g.goto(URL); g.screenshot(path='/tmp/s/e0.png')
    g.click('#scr'); time.sleep(1.6)
    print('silent', g.evaluate(LV))
    g.keyboard.down('KeyN'); print('A... key N = D4 293.7Hz', g.evaluate(LV))
    def wheel(name,d,n):
        x=g.locator(f'[aria-label="{name}"]').bounding_box(); g.mouse.move(x['x']+x['width']/2,x['y']+x['height']*.65)
        for _ in range(n): g.mouse.wheel(0,-100*d); time.sleep(.03)
    wheel('KNOB 1',1,12); wheel('KNOB 3',1,10); wheel('KNOB 4',1,3); time.sleep(.3)
    g.screenshot(path='/tmp/s/e1.png'); g.keyboard.up('KeyN')
    g.click('[aria-label="FX"]'); time.sleep(.2); g.click('[aria-label="FX"]'); wheel('KNOB 4',1,30); wheel('KNOB 1',1,2); time.sleep(1.4); print('page', g.inner_text('#pt'))
    k=g.locator('[data-k="14"] .cap').bounding_box(); g.mouse.move(k['x']+20,k['y']+80); g.mouse.down(); time.sleep(.6); g.screenshot(path='/tmp/s/e2.png'); g.mouse.up()
    g.click('[aria-label="SEL"]'); wheel('KNOB 2',1,2); time.sleep(1.2); g.screenshot(path='/tmp/s/e3.png')
    g.click('[aria-label="SAVE"]'); wheel('SELECT',1,2); time.sleep(.2); g.click('[aria-label="SAVE"]'); time.sleep(.5); print('stored', g.evaluate("(localStorage.getItem('icicle-flash')||'').length"))
    g.reload(); g.click('#scr'); time.sleep(1.8); g.screenshot(path='/tmp/s/e4.png'); print('vals after reload kept?'); 
    g.click('#zoom'); time.sleep(.3); g.screenshot(path='/tmp/s/e5.png'); g.keyboard.press('Escape')
    g.set_viewport_size({'width':420,'height':860}); time.sleep(.3); g.screenshot(path='/tmp/s/e6.png'); print('hscroll',g.evaluate('document.documentElement.scrollWidth'))
    print('errors',er); b.close()
