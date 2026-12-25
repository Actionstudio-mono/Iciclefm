# the looper in the browser: python3 emu_loop_test.py NEW.html [OLD.html]   (OLD: a first-version emulator, to test the update of its saved sounds)
import sys, time, json
from playwright.sync_api import sync_playwright
LV="""async(ms)=>{const ac=window.__ac;if(!window.__an){window.__an=ac.createAnalyser();window.__an.fftSize=2048;(node||window.__sp).connect(window.__an)}const b=new Float32Array(2048);let p=0,q=0,n=0;const e=performance.now()+ms;while(performance.now()<e){await new Promise(r=>setTimeout(r,40));window.__an.getFloatTimeDomainData(b);let s=0;for(const x of b){p=Math.max(p,Math.abs(x));s+=x*x}q+=s/2048;n++}return [+p.toFixed(3),+Math.sqrt(q/n).toFixed(3)]}"""
with sync_playwright() as p:
    b=p.chromium.launch(executable_path='/usr/bin/google-chrome',args=['--no-sandbox']); c=b.new_context(viewport={'width':1366,'height':900}); g=c.new_page(); er=[]
    g.on('console',lambda m: er.append(m.text) if m.type=='error' else None); g.on('pageerror',lambda e: er.append(str(e)))
    def wheel(name,d,n):
        x=g.locator(f'[aria-label="{name}"]').bounding_box(); g.mouse.move(x['x']+x['width']/2,x['y']+x['height']*.65)
        for _ in range(n): g.mouse.wheel(0,-100*d); time.sleep(.06)
    def tap(n,t=.12): g.click(f'[aria-label="{n}"]',delay=60); time.sleep(t)
    def shot(n): g.locator('#lcd').screenshot(path=f'/tmp/s/q_{n}.png')
    if len(sys.argv)>2:
        g.goto('file://'+sys.argv[2]); g.click('#scr'); time.sleep(1.5); wheel('KNOB 1',1,30); wheel('KNOB 4',1,2); tap('SAVE'); tap('SAVE',.5)
        old=g.evaluate("localStorage.getItem('icicle-flash')"); a=json.loads(old); shot('old'); print('old store',len(a),'bytes')
    g.goto('file://'+sys.argv[1])
    if len(sys.argv)>2: g.evaluate("v=>localStorage.setItem('icicle-flash',v)",old); g.reload()
    g.click('#scr'); time.sleep(1.8); shot('home')
    slot=0
    for n in (1,2,5,6,7,13,14,15):
        while slot<n: wheel('SELECT',1,1); slot+=1
        time.sleep(.7); tap('SEQ'); tap('PLAY'); r=g.evaluate(LV,4300); shot(f'riff{n}'); print('riff',n,'peak, rms',r,g.inner_text('#tc'),g.inner_text('#tb'))
        tap('HOME',.3); shot(f'home{n}'); tap('PLAY',.3)
    time.sleep(2)
    # live: count-in, two notes and a knob
    while slot<16: wheel('SELECT',1,1); slot+=1
    time.sleep(.7); tap('REC'); tap('PLAY',.4); shot('count'); time.sleep(1.6)
    tap('HOME',.05); g.keyboard.down('KeyN'); time.sleep(.3); g.keyboard.up('KeyN'); wheel('KNOB 1',1,14); shot('reclive'); tap('SEQ',.1); shot('rec'); time.sleep(.6); tap('REC'); time.sleep(1.5); shot('played')
    print('loop sounds',g.evaluate(LV,2200)); tap('PLAY'); time.sleep(1.2); print('stopped',g.evaluate(LV,400))
    tap('SAVE'); tap('SAVE',.5); print('stored',g.evaluate("JSON.parse(localStorage.getItem('icicle-flash')).length"))
    g.reload(); g.click('#scr'); time.sleep(1.8); tap('SEQ',.3); shot('kept'); tap('PLAY'); print('after reload',g.evaluate(LV,2200)); tap('PLAY')
    tap('LFO',.2); g.screenshot(path='/tmp/s/q_page.png',full_page=True)
    g.set_viewport_size({'width':420,'height':860}); time.sleep(.3); print('hscroll',g.evaluate('document.documentElement.scrollWidth'))
    print('errors',er); b.close()
