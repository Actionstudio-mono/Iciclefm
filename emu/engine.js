/* The machine: runs in the audio thread (or, where a browser refuses that, in the page). */
class Fm1 {
  constructor(bytes, rate, flash, post) {
    this.x = new WebAssembly.Instance(new WebAssembly.Module(bytes), {}).exports;
    this.post = post; this.rate = rate; this.n = 0; this.pos = 256; this.busy = 0; this.next = 0; this.bus = 0; this.meter = 0; this.saves = 0; this.lit = '';
    if (flash && flash.length) { new Uint8Array(this.x.memory.buffer).set(flash, this.x.e_flash()); this.x.e_flash_set(flash.length); }
    this.x.e_boot();
    this.a = new Int32Array(this.x.memory.buffer, this.x.e_audio(), 512);
    this.fb = new Uint16Array(this.x.memory.buffer, this.x.e_fb(), 240 * 240);
    this.screen();
  }
  screen() { const c = this.fb.slice(); this.post({ t: 'fb', fb: c.buffer }, [c.buffer]); }
  cmd(m) {
    const x = this.x;
    if (m.c === 'key') x.e_key(m.i, m.v); else if (m.c === 'btn') x.e_btn(m.i, m.v); else if (m.c === 'enc') x.e_enc(m.i, m.v);
    else if (m.c === 'master') x.e_master(m.v); else if (m.c === 'midi') x.e_midi(m.v >>> 0);
    this.quick = true;
  }
  block() {                                     /* 256 frames, as the FM-1's audio interrupt */
    const x = this.x, ms = Math.floor(this.n / this.rate * 1000);
    if (ms >= this.next || this.quick) {        /* the main loop: a picture when the screen's bus is free */
      const free = ms >= this.busy, tiles = x.e_frame(ms, free ? 1 : 0);
      this.quick = false; this.next = ms + 8;
      if (tiles) { const t = tiles * 512 * 8 / 12000; this.busy = ms + t; this.bus += t; this.screen(); }
      const l = [x.e_led(0) >>> 0, x.e_led(1) >>> 0, x.e_led(2) >>> 0, x.e_page()], s = l.join();
      if (s !== this.lit) { this.lit = s; this.post({ t: 'led', l }); }
      if (x.e_saves() !== this.saves) { this.saves = x.e_saves(); const p = x.e_flash(); this.post({ t: 'flash', f: Array.from(new Uint8Array(x.memory.buffer, p, x.e_flash_len())) }); }
    }
    if (ms - this.meter >= 500) { this.post({ t: 'meter', cpu: x.e_cycles() / 5440, bus: this.bus / (ms - this.meter), v: x.e_voices() }); this.meter = ms; this.bus = 0; }
    x.e_render(); this.n += 256; this.pos = 0;
  }
  fill(L, R) {
    for (let i = 0; i < L.length; i++) {
      if (this.pos >= 256) this.block();
      L[i] = this.a[2 * this.pos] / 8388608; R[i] = this.a[2 * this.pos + 1] / 8388608; this.pos++;
    }
  }
}
