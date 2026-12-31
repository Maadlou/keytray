const NOW = ['purple', 'purple', ...OUT_OF_BOX.slice(2)], after = ['purple', 'purple', 'i-arrow'];
const step = SLOT.map(([t], i) => { const n = SLOT.slice(0, i).filter(s => s[0] === 'cap').length; return t !== 'cap' ? undefined : n < 2 ? '$ink' : n === 2 ? '$action' : undefined; });
const big = (c, t, d, kid) => row({ name: t, w: 'fill', gap: 16 }, box({ name: 'Cap', w: 72, h: 72, radius: 18, fill: CAPS[c] }, L('ellipse', { name: 'Dish', x: 9, y: 9, width: 54, height: 54, fill: '#FFFFFF', opacity: .08 }), kid), col({ gap: 3, w: 'fill' }, text(t, { size: 16, weight: 600, w: 'fill' }), text(d, { color: '$muted', w: 'fill' })));
screen('swaps', 'Caps, swap guide', 3120, 2040, 1440, 900, {},
  titlebar(1, [button('Stop', { small: true, id: 'swaps-stop' }), button('Next cap', { kind: 'main', small: true, id: 'swaps-next' })], { prefix: 'swaps-' }),
  row({ name: 'Body', w: 'fill', h: 'fill', align: 'start' },
    box({ name: 'Stage', w: 'fill', h: 'fill', clip: true },
      model('day', { id: 'swaps-pad', x: 0, y: 0, w: 'fill', h: 540, faces: capFaces(NOW), pose: { 'lift-3': .8 }, camera: { yaw: -16, pitch: 52, lens: 85, distance: 66, target: [0, .2, -.2] } }),
      model('tray', { id: 'swaps-tray', x: 0, y: 526, w: 'fill', h: 318, faces: trayFaces, pose: taken(after, 3), camera: { yaw: 0, pitch: 64, lens: 85, distance: 99, target: [0, -.5, 0] } })),
    panel({ gap: 24 },
      col({ gap: 6, w: 'fill' }, text('Swap 3 of 12', { size: 22, weight: 600, lh: 1.2 }), text('Row 2, first key', { color: '$muted' })),
      big('red', 'Pull the red cap straight up', 'Hold it by two opposite sides.'),
      big('black', 'Press the arrow cap on', 'It’s lifted out in the bag below. The arrow should point up and right.', { ...fig('arrow', 40, '#E6E6EA', 2.4), x: 16, y: 16 }),
      rule(), row({ name: 'Where', w: 'fill', gap: 16 }, lid(112, step, { lw: 1.2 }), text('2 done, 10 to go. You can stop and come back.', { color: '$muted', w: 'fill' })),
      box({ name: 'Space', w: 'fill', h: 'fill' }), button('I’ve already swapped them all', { w: 'fill', id: 'swaps-all' }))));
return Check('swaps').map(i => [i.kind, i.name, i.by]).slice(0, 12);
