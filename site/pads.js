import * as Three from 'three'
import {GLTFLoader} from 'three/examples/jsm/loaders/GLTFLoader.js'

const views = {
  keys: {yaw:-12, pitch:60, distance:40, center:[0,0,-.6]},
  lights: {yaw:24, pitch:42, distance:44.5, center:[-1.2,0,.2]},
  ai: {yaw:18, pitch:50, distance:46.5, center:[0,0,0]}
}
const actions = [
  ['Move','V'], ['Pen','P'], ['Arrow','⇧ L'], ['Auto layout','⇧ A'],
  ['Ellipse','O'], ['Line','L'], ['Align left','⌥ A'], ['Space down','⌃ ⌥ V'],
  ['Space across','⌃ ⌥ H'], ['Align right','⌥ D'], ['Frame','F'], ['Comment','C'],
  ['Rectangle','R'], ['Create component','⌥ ⌘ K'], ['Detach instance','⌥ ⌘ B'], ['Quick insert','⇧ I']
]
const initial = Array.from({length:12}, (_, index) => index)
const clamp = Three.MathUtils.clamp
const radians = Three.MathUtils.degToRad
const maps = new Map()
let model

async function artwork(night) {
  const loader = new Three.TextureLoader()
  const [atlas, plate] = await Promise.all([
    loader.loadAsync(night ? 'night.webp' : 'faces.webp'),
    loader.loadAsync(night ? 'art-plate-lit.webp' : 'art-plate.webp')
  ])
  plate.colorSpace = Three.SRGBColorSpace
  plate.flipY = false
  const faces = Array.from({length:night ? 12 : 17}, (_, index) => {
    const image = document.createElement('canvas')
    image.width = image.height = 256
    image.getContext('2d').drawImage(atlas.image, index % 4 * 256, Math.floor(index / 4) * 256, 256, 256, 0, 0, 256, 256)
    const texture = new Three.CanvasTexture(image)
    texture.colorSpace = Three.SRGBColorSpace
    texture.flipY = false
    texture.anisotropy = 4
    return texture
  })
  return {faces, plate}
}

function shortcuts(section, faces, refresh) {
  const panel = section.querySelector('.inspector')
  const filter = panel.querySelector('input')
  const list = panel.querySelector('.options')
  const layers = section.querySelectorAll('.layers button')
  const undo = section.querySelector('.preview-bar button')
  const history = []
  const defaults = [initial, [6,9,7,8,3,10,0,12,4,5,2,11], [0,1,2,12,4,5,13,14,15,3,10,11], [10,11,0,1,2,12,4,5,6,9,7,8]]
  const layouts = defaults.map(layout => [...layout])
  let selected = 3, layer = 0
  const buttons = [3,13,14,15,...initial.filter(index => index !== 3),12].map(index => {
    const [label, shortcut] = actions[index]
    const button = document.createElement('button')
    const key = document.createElement('kbd')
    key.textContent = shortcut
    button.append(label, key)
    const color = faces[index].image.getContext('2d').getImageData(2,2,1,1).data
    button.style.setProperty('--color', `rgb(${color[0]},${color[1]},${color[2]})`)
    button.addEventListener('click', () => {
      if (layouts[layer][selected] === index) return
      history.push({layer,selected,action:layouts[layer][selected]})
      layouts[layer][selected] = index
      update()
    })
    list.append(button)
    return {index, button}
  })
  function update() {
    const layout = layouts[layer]
    undo.disabled = !history.length
    layers.forEach((button, index) => button.setAttribute('aria-pressed', layer === index))
    panel.querySelector('strong').textContent = actions[layout[selected]][0]
    panel.querySelector('span').textContent = `Key ${selected + 1} · Layer ${layer + 1}`
    for (const {index, button} of buttons) {
      button.setAttribute('aria-pressed', index === layout[selected])
      button.hidden = !actions[index][0].toLowerCase().includes(filter.value.trim().toLowerCase())
    }
    refresh(layout, selected)
  }
  function select(index, nextLayer = layer) {
    selected = index
    layer = nextLayer
    filter.value = ''
    list.scrollTop = 0
    update()
  }
  filter.addEventListener('input', update)
  layers.forEach((button,index) => button.onclick = () => select(selected, index))
  undo.onclick = () => {
    const last = history.pop()
    layouts[last.layer][last.selected] = last.action
    select(last.selected, last.layer)
  }
  panel.querySelector('.restore').onclick = () => {
    layouts[layer] = [...defaults[layer]]
    history.length = 0
    select(3)
  }
  update()
  panel.hidden = false
  return {select, next:() => select(selected, (layer + 1) % 4)}
}

function edgeLighting(section, shell) {
  const ring = document.createElement('canvas')
  ring.width = ring.height = 512
  const context = ring.getContext('2d')
  const gradient = context.createConicGradient(0, 256, 256)
  const colors = ['#ff9238','#91ff57','#36dbff','#655cff','#d247ff','#ff4460','#ff9238']
  colors.forEach((color,index) => gradient.addColorStop(index / 6, color))
  context.fillStyle = gradient
  context.fillRect(0,0,512,512)
  const glow = new Three.CanvasTexture(ring)
  glow.colorSpace = Three.SRGBColorSpace
  glow.center.set(.5,.5)
  shell.geometry = shell.geometry.clone()
  const {position, uv} = shell.geometry.attributes
  for (let index = 0; index < position.count; index++) {
    uv.setXY(index, .5 + position.getX(index) / 16, .5 + position.getZ(index) / 16)
  }
  shell.material = new Three.MeshStandardMaterial({color:0x24242d, roughness:.55, emissive:0xffffff, emissiveMap:glow})
  const effect = section.querySelector('#effect')
  const speed = section.querySelector('#speed')
  const brightness = section.querySelector('#brightness')
  let phase = 0
  return (seconds, calm) => {
    const moving = !calm && speed.valueAsNumber > 0 && ['Swirl','Breathing'].includes(effect.value)
    if (moving) phase += seconds * (speed.valueAsNumber / 100 + .09) * 2 * Math.PI / 1.75
    glow.rotation = effect.value === 'Swirl' ? phase : 0
    const pulse = effect.value === 'Breathing' && moving ? .56 + .44 * Math.cos(phase) : 1
    shell.material.emissiveIntensity = effect.value === 'Off' ? 0 : brightness.valueAsNumber / 100 * pulse
    return moving
  }
}

export async function mount(section, gesture, calm, clickKey, ratchet) {
  const night = section.id === 'lights'
  const editor = section.id === 'keys'
  const surface = section.querySelector('.viewport,.lit,.example')
  const canvas = document.createElement('canvas')
  const context = canvas.getContext('webgl2', {alpha:true, antialias:true})
  if (!context) {
    if (editor) section.querySelector('#pad-tip').textContent = 'Enable WebGL 2 to turn the pad and try shortcuts in this preview.'
    return
  }
  model ??= new GLTFLoader().loadAsync('creator-micro.glb')
  if (!maps.has(night)) maps.set(night, artwork(night))
  const [asset, {faces, plate}] = await Promise.all([model, maps.get(night)])
  const renderer = new Three.WebGLRenderer({canvas, context, alpha:true, antialias:true})
  const scene = new Three.Scene()
  const camera = new Three.PerspectiveCamera(24, 1, .5, 100)
  const pad = asset.scene.clone()
  const get = name => pad.getObjectByName(name)
  const caps = initial.map(index => get(`cap-${index + 1}`))
  const stems = initial.map(index => get(index ? `stem-${index + 1}` : 'stem'))
  const materials = []
  pad.traverse(mesh => {
    if (!mesh.isMesh) return
    const material = mesh.material = mesh.material.clone()
    mesh.castShadow = mesh.receiveShadow = true
    if (material.name === 'plate') {
      material.map = plate
      material.metalness = night ? .08 : .29
      material.color.set(0xffffff)
    }
    if (material.name.startsWith('cap-')) {
      const index = Number(material.name.slice(4)) - 1
      materials[index] = material
      material.color.set(0xffffff)
      material.map = faces[index]
      if (night) {
        material.emissiveMap = material.map
        material.emissive.setScalar(.55)
      }
    }
  })
  const illuminate = night && edgeLighting(section, get('case'))
  const sun = new Three.DirectionalLight(0xfffaf5, night ? 1.45 : 2.65)
  sun.position.set(-6,13,7)
  sun.castShadow = true
  Object.assign(sun.shadow.camera,{left:-8,right:8,bottom:-8,top:8,near:.5,far:36})
  sun.shadow.mapSize.set(1024,1024)
  sun.shadow.normalBias = .025
  sun.shadow.radius = 4
  renderer.shadowMap.enabled = true
  renderer.shadowMap.autoUpdate = false
  renderer.shadowMap.needsUpdate = true
  const rim = new Three.DirectionalLight(0xeeefff, night ? .95 : 1.55)
  rim.position.set(5,3,-7)
  scene.add(pad,sun,rim,new Three.HemisphereLight(0xffffff,0xcad2f4,night ? 1.25 : 2.05))

  const home = views[section.id]
  const view = {...home}
  const targetView = {...home}
  const knob = get('knob'), roller = get('roller')
  const dials = [{node:knob,axis:'y',angle:0}, {node:roller,axis:'x',angle:0}]
  const aim = new Three.Vector3(...home.center)
  const rest = caps.map(cap => cap.position.y)
  const pressed = new Set()
  let visible = false, pending = false, previous = 0, selected = -1, hover = -1
  let lift = 0, raised = false, chosen = 3, inspector
  function draw() {
    if (!visible || pending || document.hidden || context.isContextLost()) return
    pending = true
    requestAnimationFrame(render)
  }
  function render(time) {
    pending = false
    if (!visible) return
    const seconds = Math.min(.05, (time - previous) / 1000)
    previous = time
    const ease = calm.matches ? 1 : 1 - Math.exp(-seconds * 21)
    let moving = night && illuminate(seconds, calm.matches)
    function approach(current, target) {
      if (Math.abs(current - target) < .001) return target
      moving = true
      return Three.MathUtils.lerp(current, target, ease)
    }
    for (const field of ['pitch','yaw','distance']) view[field] = approach(view[field],targetView[field])
    for (const {node,axis,angle} of dials) {
      if (node.rotation[axis] === angle) continue
      node.rotation[axis] = approach(node.rotation[axis],angle)
      renderer.shadowMap.needsUpdate = true
    }
    lift = Three.MathUtils.lerp(lift, Number(raised), ease)
    caps.forEach((cap,index) => {
      const height = index >= 6 && index <= 9 ? lift : 0
      const down = pressed.has(index)
      const target = rest[index] + (down ? -.28 : height * .6 + (selected === index || hover === index ? .14 : 0))
      if (target !== cap.position.y) renderer.shadowMap.needsUpdate = true
      cap.position.y = approach(cap.position.y, target)
      cap.rotation.x = height * .075
      stems[index].position.y = Math.min(0, cap.position.y - rest[index])
    })
    camera.position.setFromSphericalCoords(view.distance, radians(90 - view.pitch), radians(view.yaw)).add(aim)
    camera.lookAt(aim)
    renderer.render(scene,camera)
    if (moving) draw()
  }
  function resize() {
    const width = surface.clientWidth, height = surface.clientHeight
    if (!width || !height) return
    renderer.setPixelRatio(Math.min(devicePixelRatio, 2, 1600 / Math.max(width,height)))
    renderer.setSize(width,height,false)
    camera.aspect = width / height
    if (editor) aim.z = camera.aspect < 1 ? .12 : -.4
    camera.fov = Three.MathUtils.radToDeg(2 * Math.atan(18 / (85 * Math.max(1,camera.aspect))))
    camera.updateProjectionMatrix()
    draw()
  }
  function refresh(layout, index) {
    selected = index
    materials.forEach((material, slot) => {
      material.map = faces[layout[slot]]
      material.emissive.setHex(slot === selected ? 0x3c2400 : 0)
    })
    draw()
  }
  if (editor) {
    section.querySelector('.workbench').hidden = false
    inspector = shortcuts(section, faces, refresh)
  } else if (night) {
    section.querySelector('.controls').addEventListener('input', draw)
  } else {
    const change = () => {
      const layout = [...initial]
      layout[3] = 12
      raised = section.dataset.state === 'lift'
      if (raised || section.dataset.state === 'after') layout.splice(6,4,13,14,15,16)
      refresh(layout, -1)
    }
    section.addEventListener('padchange', change)
    change()
  }

  const ray = new Three.Raycaster()
  const smiley = new Three.Vector3(2.85,0,3.173)
  const body = get('pad')
  function hit(event) {
    const box = canvas.getBoundingClientRect()
    ray.setFromCamera({x:2*(event.clientX-box.left)/box.width-1, y:1-2*(event.clientY-box.top)/box.height}, camera)
    const contact = ray.intersectObject(pad)[0]
    let node = contact?.object
    while (node && node.parent !== body) node = node.parent
    if (editor && node === get('plate') && body.worldToLocal(contact.point).distanceTo(smiley) < .75) return smiley
    return node
  }
  function point(index) {
    if (hover === index) return
    hover = index
    draw()
  }
  function setView(mode) {
    if (mode === 'home') Object.assign(targetView,home)
    if (mode === 'top') Object.assign(targetView,{yaw:0,pitch:89.9})
    if (mode === 'front') Object.assign(targetView,{yaw:0,pitch:16})
    if (mode === 'in' || mode === 'out') {
      targetView.distance = clamp(targetView.distance + (mode === 'in' ? -4 : 4),26,62)
      draw()
      return
    }
    targetView.yaw += Math.round((view.yaw - targetView.yaw) / 360) * 360
    for (const button of section.querySelectorAll('[data-view]')) {
      if (!['in','out'].includes(button.dataset.view)) button.setAttribute('aria-pressed',button.dataset.view === mode)
    }
    draw()
  }
  for (const button of section.querySelectorAll('[data-view]')) button.onclick = () => setView(button.dataset.view)
  const reset = section.querySelector('.reset-view')
  if (reset) {
    reset.hidden = false
    reset.onclick = () => setView('home')
  }
  let release
  function activate(index) {
    clickKey(index + 1)
    clearTimeout(release)
    pressed.delete(chosen)
    chosen = index
    inspector?.select(index)
    pressed.add(index)
    draw()
    release = setTimeout(() => { pressed.delete(index); draw() }, 145)
  }
  canvas.className = 'model'
  canvas.tabIndex = 0
  canvas.setAttribute('role','group')
  canvas.setAttribute('aria-label','3D Creator Micro. Drag or use arrows to rotate, Home to reset. Use 1 to 9, 0, minus and equals to press keys 1 through 12. K turns the knob, R spins the roller.' + (editor ? ' S switches layers.' : ''))
  canvas.addEventListener('keydown', event => {
    const index = '1234567890-='.indexOf(event.key)
    if (event.ctrlKey || event.metaKey || event.altKey) return
    if (index >= 0) activate(index)
    else if (event.key === 'Home') setView('home')
    else if (event.key === 'ArrowLeft') targetView.yaw += 12
    else if (event.key === 'ArrowRight') targetView.yaw -= 12
    else if (event.key === 'ArrowDown') targetView.pitch = Math.max(-75, targetView.pitch - 10)
    else if (event.key === 'ArrowUp') targetView.pitch = Math.min(89.9, targetView.pitch + 10)
    else if (event.key === 'k') turnDial(dials[0])
    else if (event.key === 'r') turnDial(dials[1])
    else if (editor && event.key === 's') nextLayer()
    else if (event.key === 'Enter' || event.key === ' ') activate(chosen)
    else return
    event.preventDefault()
    if (event.key.startsWith('Arrow')) setView('free')
    section.dispatchEvent(new Event('interact'))
    renderer.shadowMap.needsUpdate = true
    draw()
  })
  function nextLayer() {
    clickKey('smiley')
    inspector.next()
  }
  function turnDial(dial) {
    clickKey(dial.node === knob ? 'knob' : 'roller')
    dial.angle += dial.node === knob ? -.8 : .65
    renderer.shadowMap.needsUpdate = true
  }
  canvas.addEventListener('pointermove', event => {
    if (event.buttons || event.pointerType !== 'mouse') return
    const node = hit(event)
    point(caps.indexOf(node))
    canvas.style.cursor = node === knob || node === roller ? 'ew-resize' : hover >= 0 || node === smiley ? 'pointer' : ''
  })
  canvas.addEventListener('pointerleave', () => point(-1))
  canvas.addEventListener('dblclick', event => {
    const node = hit(event)
    if (!caps.includes(node) && ![knob,roller,smiley].includes(node)) setView('home')
  })
  gesture(canvas, event => {
    const node = hit(event)
    const index = caps.indexOf(node)
    const dial = dials.find(control => node === control.node)
    const start = dial ? node.rotation[dial.axis] : 0
    const tick = dial && ratchet(node === knob ? 'knob' : 'roller')
    const {yaw,pitch} = view
    Object.assign(targetView,view)
    if (dial) dial.angle = start
    section.dispatchEvent(new Event('interact'))
    canvas.style.cursor = ''
    point(-1)
    if (index >= 0) pressed.add(index)
    draw()
    return {
      move(horizontal,vertical) {
        pressed.delete(index)
        if (dial) {
          tick(vertical - horizontal)
          dial.angle = node.rotation[dial.axis] = start + (vertical - horizontal) / 32
          renderer.shadowMap.needsUpdate = true
        } else {
          view.yaw = yaw - horizontal * 230 / canvas.clientWidth
          view.pitch = clamp(pitch + vertical * 160 / canvas.clientHeight,-75,89.9)
          Object.assign(targetView,view)
          setView('free')
        }
        draw()
      },
      end(tap) {
        if (tap && index >= 0) activate(index)
        else pressed.delete(index)
        if (tap && node === smiley) nextLayer()
        if (tap && dial) turnDial(dial)
        draw()
      }
    }
  })
  surface.append(canvas)
  setView('home')
  resize()
  new ResizeObserver(resize).observe(surface)
  new IntersectionObserver(([entry]) => {
    visible = entry.isIntersecting
    draw()
  }, {rootMargin:'120px'}).observe(surface)
  calm.addEventListener('change', draw)
  document.addEventListener('visibilitychange', draw)
  function available(ready) {
    surface.classList.toggle('live',ready)
    if (reset) reset.hidden = !ready
    if (editor) {
      section.querySelector('.editor').classList.toggle('interactive',ready)
      section.querySelector('.editor').classList.toggle('unavailable',!ready)
      section.querySelector('picture').setAttribute('aria-hidden', ready)
      section.querySelector('#pad-tip').textContent = ready ? 'Drag to turn the pad. Tap a key, then pick a shortcut to try it out.' : 'WebGL is unavailable. Showing a still preview.'
    }
  }
  canvas.addEventListener('webglcontextlost', () => available(false))
  canvas.addEventListener('webglcontextrestored', () => { available(true); draw() })
  available(true)
}
