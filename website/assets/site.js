const $ = selector => document.querySelector(selector);
const lang = $('.languages');
const support = $('.support');
const nav = $('#nav');
const menu = $('.hamburger');

function toggleMenu(open) {
  nav.classList.toggle('open', open);
  menu.setAttribute('aria-expanded', String(open));
}
menu.addEventListener('click', () => toggleMenu(!nav.classList.contains('open')));
document.addEventListener('click', event => {
  if (!lang.contains(event.target)) lang.open = false;
  if (!support.contains(event.target)) support.open = false;
  if (!menu.contains(event.target)) toggleMenu(false);
});
document.addEventListener('keydown', event => {
  if (event.key === 'Escape') {
    if (support.open) {
      support.open = false;
      support.querySelector('summary').focus({preventScroll:true});
    }
    if (lang.open) lang.querySelector('summary').focus();
    if (nav.classList.contains('open')) menu.focus();
    lang.open = false;
    toggleMenu(false);
  }
});
support.addEventListener('focusout', event => {
  if (event.relatedTarget && !support.contains(event.relatedTarget)) support.open = false;
});

function gallery() {
  const dots = [...document.querySelectorAll('.dots button')];
  const dialog = $('dialog');
  const view = $('.viewport');
  const big = $('.viewport img');
  let current = 0;
  function select(index) {
    current = (index + dots.length) % dots.length;
    view.classList.remove('zoom');
    const dot = dots[current];
    const label = dot.getAttribute('aria-label');
    dots.forEach(item => item.setAttribute('aria-pressed', String(dot === item)));
    for (const img of [$('.shot'), big]) {
      img.alt = label;
      img.src = dot.dataset.image;
    }
    $('figcaption').textContent = label;
    $('.counter').textContent = (current + 1) + ' / ' + dots.length;
  }
  function open(event) {
    event.preventDefault();
    select(current);
    dialog.showModal();
  }
  dots.forEach((button, index) => button.addEventListener('click', () => select(index)));
  for (const button of document.querySelectorAll('.previous,.next')) {
    button.addEventListener('click', () => select(current + (button.matches('.next') ? 1 : -1)));
  }
  $('.frame').addEventListener('click', open);
  dialog.addEventListener('click', event => {
    if (event.target === big) {
      const rect = big.getBoundingClientRect();
      if (view.classList.toggle('zoom')) {
        view.scrollLeft = (event.clientX - rect.left) / rect.width * big.width - view.clientWidth / 2;
        view.scrollTop = (event.clientY - rect.top) / rect.height * big.height - view.clientHeight / 2;
      }
    } else if (!event.target.closest('.previous,.next')) dialog.close();
  });
  $('#screenshots').addEventListener('keydown', event => {
    if (event.key === 'ArrowRight' || event.key === 'ArrowLeft') {
      event.preventDefault();
      select(current + (event.key === 'ArrowRight' ? 1 : -1));
      if (dots.includes(event.target)) dots[current].focus();
    }
  });
  let start;
  $('#screenshots').addEventListener('touchstart', e => { start = e.touches[0]; }, {passive:true});
  $('#screenshots').addEventListener('touchend', e => {
    if (e.touches.length || !start || (dialog.open && view.matches('.zoom'))) return;
    const x = e.changedTouches[0].clientX - start.clientX;
    const y = e.changedTouches[0].clientY - start.clientY;
    if (Math.abs(x) > Math.max(55, Math.abs(y) * 1.4)) select(current + (x < 0 ? 1 : -1));
    start = null;
  });
}
if ($('#screenshots')) gallery();

for (const button of document.querySelectorAll('.command button')) {
  if (!navigator.clipboard) continue;
  button.hidden = false;
  const label = button.textContent;
  const code = button.previousElementSibling;
  let timer;
  button.addEventListener('click', async () => {
    try {
      await navigator.clipboard.writeText(code.textContent);
      button.textContent = button.dataset.done;
      clearTimeout(timer);
      timer = setTimeout(() => { button.textContent = label; }, 1800);
    } catch {
      const range = document.createRange();
      range.selectNodeContents(code);
      getSelection().removeAllRanges();
      getSelection().addRange(range);
    }
  });
}

// Paint once at each size. The compositor handles the gentle pulse.
function sky() {
  const canvas = $('canvas');
  const ctx = canvas.getContext('2d');
  if (!ctx) return;
  const still = matchMedia('(prefers-reduced-motion: reduce)');
  let animation;
  function draw() {
    animation?.cancel();
    const w = canvas.clientWidth, h = canvas.clientHeight;
    const scale = Math.min(devicePixelRatio, 2);
    canvas.width = w * scale;
    canvas.height = h * scale;
    ctx.scale(scale, scale);
    let seed = 9157;
    const random = () => (seed = seed * 16807 % 2147483647) / 2147483647;
    const mobile = w < 760;
    const base = document.querySelector('.frame')?.getBoundingClientRect().top + scrollY || 455;
    const y = Math.min(base, h * .82);
    ctx.globalCompositeOperation = 'lighter';
    for (let i = 0; i < w * .32; i++) {
      const x = random() * w, z = random() * h;
      ctx.fillStyle = 'rgba(165,201,255,' + (.07 + random() ** 4 * .56) + ')';
      ctx.beginPath();
      ctx.arc(x, z, .35 + random() * .85, 0, Math.PI * 2);
      ctx.fill();
    }
    for (const right of [false, true]) {
      ctx.save();
      if (right) { ctx.translate(w, 0); ctx.scale(-1, 1); }
      const spread = mobile ? .54 : 1;
      const tone = right ? '8,155,166' : '23,118,255';
      const light = right ? '92,244,210' : '99,204,255';
      const width = w * .6;
      const ribbon = (t, layer, glow) => {
        const color = ctx.createLinearGradient(0, 0, width, 0);
        const strength = glow ? .038 : (.05 + .33 * Math.pow(t, 4)) * (layer ? .58 : 1);
        color.addColorStop(0, 'rgba(' + (glow ? tone : light) + ',' + strength + ')');
        color.addColorStop(.41, 'rgba(' + tone + ',' + strength * .97 + ')');
        color.addColorStop(.87, 'rgba(' + tone + ',0)');
        ctx.strokeStyle = color;
        ctx.lineWidth = glow ? 6 + 130 * (1 - t) ** 2 : .45 + random() * .94;
        const a = right ? 48 : 0;
        ctx.beginPath();
        ctx.moveTo(-95, y + spread * (layer ? -340 + 400*t : -115 - 205*t + a));
        ctx.bezierCurveTo(width * .23, y + spread * (layer ? 160 - 220*t : -20 - a - 88*t),
          width * .32, y + spread * (layer ? -280 + a + 250*t : 148 - 212*t),
          width, y + 90);
        ctx.stroke();
      };
      for (let layer=0; layer<2; layer++) {
        for (let n=0;n<40;n++) ribbon(n/40,layer,true);
        for (let n=0;n<82;n++) ribbon(n/82,layer,false);
      }
      ctx.restore();
    }
    if (!still.matches && document.body.classList.contains('home')) {
      animation = canvas.animate([{opacity:.82},{opacity:1}], {duration:4400,iterations:Infinity,direction:'alternate',easing:'ease-in-out'});
    }
  }
  new ResizeObserver(draw).observe($('.hero') || canvas);
  still.addEventListener('change', draw);
}
sky();
