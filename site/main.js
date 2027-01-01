const find = selector => document.querySelector(selector)
const calm = matchMedia('(prefers-reduced-motion: reduce)')

const soundToggle = find('#key-sound')
let muted = false
let audio, recording, decoded
try { muted = localStorage.getItem('keytray-muted') === 'true' } catch {}

function loadClicks() {
  recording ??= fetch('oreo-classic.wav').then(response => {
    if (!response.ok) throw Error('Key sounds unavailable')
    return response.arrayBuffer()
  }).catch(() => null)
  return recording
}

function updateSound() {
  soundToggle.setAttribute('aria-pressed', String(!muted))
  soundToggle.title = muted ? 'Enable key sounds' : 'Mute key sounds'
  if (!muted) loadClicks()
}

if (window.AudioContext) {
  soundToggle.hidden = false
  updateSound()
  soundToggle.addEventListener('click', () => {
    muted = !muted
    updateSound()
    try { localStorage.setItem('keytray-muted', String(muted)) } catch {}
  })
}

// Touch browsers only allow sound from a press or release, so wake it there and not mid-drag.
function wakeSound() {
  if (muted || !window.AudioContext) return
  try {
    audio ??= new AudioContext({latencyHint:'interactive'})
    if (audio.state !== 'running') audio.resume().catch(() => {})
    decoded ??= loadClicks().then(bytes => bytes && audio.decodeAudioData(bytes))
    decoded.catch(() => {})
  } catch {}
}

async function clickKey(key, notch = false) {
  if (muted || !window.AudioContext) return
  const slot = ({smiley:12,knob:13,roller:14})[key] ?? Number(key) - 1
  const time = performance.now()
  try {
    audio ??= new AudioContext({latencyHint:'interactive'})
    if (audio.state !== 'running') await audio.resume()
    decoded ??= loadClicks().then(bytes => bytes && audio.decodeAudioData(bytes))
    const buffer = await decoded
    if (!buffer || muted || document.hidden || performance.now() - time > 250) return
    const sample = audio.createBufferSource()
    sample.buffer = buffer
    if (notch) {
      // A notch is a lighter, shorter tick than a full key press.
      const level = audio.createGain()
      const now = audio.currentTime
      level.gain.setValueAtTime(.5, now)
      level.gain.setTargetAtTime(0, now + .03, .01)
      sample.playbackRate.value = 1.35 + Math.random() * .15
      sample.connect(level).connect(audio.destination)
    } else sample.connect(audio.destination)
    sample.start(0, slot * .125, .125)
  } catch {
    soundToggle.hidden = true
  }
}

// Ticks each time a dragged dial has travelled one more notch, in either direction.
function ratchet(key) {
  const spacing = 10
  let last = 0, played = -Infinity
  return distance => {
    const notches = Math.trunc((distance - last) / spacing)
    if (!notches) return
    last += notches * spacing
    const now = performance.now()
    if (now - played < 28) return
    played = now
    clickKey(key, true)
  }
}

function nearby(selector, run) {
  const observer = new IntersectionObserver(([entry]) => {
    if (!entry.isIntersecting) return
    observer.disconnect()
    run().catch(error => console.warn('Using static artwork', error))
  }, {rootMargin: '900px'})
  observer.observe(find(selector))
}

nearby('#layouts', () => import('./ink-box/ink-box.js'))
nearby('#setup', async () => {
  async function artwork(size) {
    return Promise.all(['1', '2', '3', 'cover', 'flap'].map(async side => {
      const response = await fetch(`${size}-${side}.svg`)
      if (!response.ok) throw Error('Leaflet artwork unavailable')
      return response.text()
    }))
  }
  const [wide, tall] = await Promise.all([artwork('wide'), artwork('phone')])
  window.LEAFLET = {wide, tall}
  await import('./leaflet/leaflet.js')
  await window.paperLeaflet.loaded
  if (find('#fold')) find('#fold').hidden = false
})

function gesture(surface, start) {
  let active
  surface.addEventListener('pointerdown', event => {
    if (active || !event.isPrimary || event.button !== 0) return
    const action = start(event)
    if (!action) return
    wakeSound()
    active = {id:event.pointerId, left:event.clientX, top:event.clientY, action}
    surface.setPointerCapture(event.pointerId)
    surface.classList.add('held')
  })
  surface.addEventListener('pointermove', event => {
    if (active?.id !== event.pointerId) return
    const horizontal = event.clientX - active.left
    const vertical = event.clientY - active.top
    if (!active.drag && Math.hypot(horizontal, vertical) < 5) return
    active.drag = true
    active.action.move(horizontal, vertical)
  })
  function finish(event) {
    if (active?.id !== event.pointerId) return
    if (event.type === 'pointerup') wakeSound()
    active.action.end(!active.drag && event.type === 'pointerup')
    active = null
    surface.classList.remove('held')
  }
  surface.addEventListener('pointerup', finish)
  surface.addEventListener('pointercancel', finish)
  surface.addEventListener('lostpointercapture', finish)
}

const diagram = find('.pad')
for (const cap of document.querySelectorAll('.orbit img')) {
  cap.draggable = false
  gesture(cap, () => {
    const origin = getComputedStyle(cap).translate.split(' ')
    const start = origin.map((value,index) => parseFloat(value) * (value.endsWith('%') ? (index ? cap.clientHeight : cap.clientWidth) / 100 : 1))
    return {
      move(horizontal, vertical) {
        cap.style.translate = `${start[0] + horizontal}px ${start[1] + vertical}px`
        cap.style.rotate = `${horizontal / 4}deg`
      },
      end(tap) {
        cap.style.translate = cap.style.rotate = ''
        if (tap) clickKey(Number(cap.style.getPropertyValue('--order')) % 12 + 1)
        if (tap && !calm.matches) cap.animate([{scale:1}, {scale:1.25}, {scale:1}], {duration:360})
      }
    }
  })
}
let turn = 0
let layer = 1
function spin(angle) {
  turn = angle
  find('.dial').style.rotate = `${angle}deg`
}
function press(button) {
  const part = button.dataset.part
  clickKey(part || button.dataset.key)
  if (part === 'knob') return spin(turn + 60)
  if (part === 'smiley') {
    layer = layer % 4 + 1
    find('.notes div:last-child dt').textContent = `Smiley · Layer ${layer}`
  }
  const target = part === 'roller' ? find('.grooves') : part ? find('.smile') : button.querySelector('img')
  if (!calm.matches) target.animate(part === 'roller' ? [{translate:'0 -5px'}, {translate:'0 5px'}, {translate:'0'}] : [{scale:1}, {scale:.86}, {scale:1}], {duration:240,easing:'ease-out'})
}
diagram.addEventListener('click', event => {
  if (!event.detail && event.target.matches('button')) press(event.target)
})
gesture(diagram, event => {
  const button = event.target.closest('button')
  const initial = turn
  const tick = ['knob','roller'].includes(button?.dataset.part) && ratchet(button.dataset.part)
  return {
    move(horizontal, vertical) {
      if (tick) tick(button.dataset.part === 'knob' ? horizontal - vertical : vertical + horizontal)
      if (button?.dataset.part === 'knob') return spin(initial + horizontal - vertical)
      if (button?.dataset.part === 'roller') {
        find('.grooves').style.translate = `0 ${(vertical + horizontal) % 6}px`
        return
      }
      const tilt = offset => Math.max(-25, Math.min(25, offset * 110 / diagram.clientWidth))
      diagram.style.transform = `perspective(1200px) rotateX(${-tilt(vertical)}deg) rotateY(${tilt(horizontal)}deg)`
    },
    end(tap) {
      diagram.style.transform = ''
      find('.grooves').style.translate = ''
      if (tap && button) press(button)
    }
  }
})

for (const selector of ['#keys','#lights','#ai']) {
  nearby(selector, async () => {
    if (!window.WebGL2RenderingContext) {
      find('#pad-tip').textContent = 'Enable WebGL 2 to turn the pad and try shortcuts in this preview.'
      return
    }
    const {mount} = await import('./pads.js')
    await mount(find(selector), gesture, calm, clickKey, ratchet)
  })
}

const edge = find('#edge')
const brightness = find('#brightness')
const speed = find('#speed')
const effect = find('#effect')
function lights() {
  edge.dataset.effect = effect.value
  const off = effect.value === 'Off'
  brightness.disabled = off
  speed.disabled = off || effect.value === 'Rainbow' || calm.matches
  edge.style.setProperty('--intensity', off ? .12 : brightness.valueAsNumber / 70)
  edge.style.animationDuration = `${1.75 / (.09 + speed.valueAsNumber / 100)}s`
  edge.style.animationPlayState = speed.valueAsNumber === 0 ? 'paused' : 'running'
  for (const slider of [brightness, speed]) {
    slider.previousElementSibling.value = `${slider.value}%`
  }
}
find('.controls').addEventListener('input', lights)
calm.addEventListener('change', lights)
lights()

const agent = find('#ai')
const heading = find('.request h3')
const choices = agent.querySelectorAll('[data-choice]')
let pending
function choose(state, manual) {
  clearTimeout(pending)
  agent.dataset.state = state
  agent.dispatchEvent(new Event('padchange'))
  if (!manual) return
  heading.textContent = state === 'after' ? 'Preview: 4 keys changed' : 'Preview: original keys kept'
  for (const button of choices) button.setAttribute('aria-pressed', button.dataset.choice === state)
}
for (const button of choices) button.addEventListener('click', () => choose(button.dataset.choice, true))
agent.addEventListener('interact', () => {
  clearTimeout(pending)
  if (agent.dataset.state !== 'after') choose('before')
})
heading.setAttribute('aria-live', 'polite')
new IntersectionObserver(([entry], observer) => {
  if (!entry.isIntersecting) return
  observer.disconnect()
  if (agent.dataset.state || calm.matches) return
  pending = setTimeout(() => {
    choose('lift')
    pending = setTimeout(() => {
      choose('after')
      choices[1].animate([{transform:'none'}, {transform:'scale(.92)'}, {transform:'none'}], 360)
    }, 3600)
  }, 1450)
}, {threshold:.25}).observe(agent)

if (!calm.matches) {
  const reveal = new IntersectionObserver(entries => {
    for (const entry of entries) {
      if (!entry.isIntersecting) continue
      entry.target.classList.replace('waiting', 'revealed')
      reveal.unobserve(entry.target)
    }
  }, {rootMargin:'0px 0px -4%'})
  for (const selector of ['.editor','.facts>div','.shelf li','.message,.request','.request li','#finish .orbit']) {
    document.querySelectorAll(selector).forEach((element, index) => {
      element.style.setProperty('--delay', `${index * 95}ms`)
      element.classList.add('waiting')
      element.addEventListener('focusin', () => element.classList.remove('waiting'))
      reveal.observe(element)
    })
  }
}
