const under = (kind, on) => { const k = kind === 'choc'; return col({ id: 'stem-' + kind, name: 'Stem ' + kind, w: 'fill', gap: 14, pad: 16, radius: 10, fill: on ? '$raised' : undefined, line: on ? '$ink' : '$line', lineWidth: on ? 1.5 : 1 },
  box({ name: 'Underside', w: 88, h: 88 }, L('rectangle', { name: 'Cap', x: 1, y: 1, width: 86, height: 86, radius: 18, line: '$ink', lineWidth: 1.5 }), L('rectangle', { name: 'Inside', x: 10, y: 10, width: 68, height: 68, radius: 12, line: '$ink', lineWidth: 1.5 }), ...(k ? [L('rectangle', { name: 'Leg', x: 31, y: 34, width: 7, height: 20, radius: 1.5, fill: '$ink' }), L('rectangle', { name: 'Leg', x: 50, y: 34, width: 7, height: 20, radius: 1.5, fill: '$ink' })] : [L('ellipse', { name: 'Post', x: 28, y: 28, width: 32, height: 32, line: '$ink', lineWidth: 1.5 }), L('rectangle', { name: 'Cross', x: 41.5, y: 34, width: 5, height: 20, fill: '$ink' }), L('rectangle', { name: 'Cross', x: 34, y: 41.5, width: 20, height: 5, fill: '$ink' })])),
  col({ gap: 2, w: 'fill' }, text(k ? 'Two small legs' : 'A cross', { weight: 600, size: 14 }), text(k ? 'Choc. Fits your pad.' : 'MX. Won’t fit this pad.', { color: k ? '$muted' : '$bad', w: 'fill' }))); };
const field = (n, ...kids) => col({ name: 'Field ' + n, w: 'fill', gap: 10 }, text(n, { weight: 600, size: 14 }), ...kids);
const count = (c, n, k) => row({ name: 'Colour ' + n, w: 'fill', h: 44, gap: 12 }, L('rectangle', { name: 'Swatch', width: 28, height: 28, radius: 8, fill: c, line: '$line' }), text(n, { w: 'fill' }), text(c, { mono: true, size: 12, color: '$muted' }), row({ name: 'Count', gap: 0, h: 32, radius: 8, fill: '$raised', line: '$line' }, row({ w: 32, h: 32, justify: 'center', name: 'Fewer' }, icon('minus', 14)), row({ w: 28, h: 32, justify: 'center', name: 'Number' }, text(String(k), { weight: 600 })), row({ w: 32, h: 32, justify: 'center', name: 'More' }, icon('plus', 14))));
screen('add-set', 'Add a keyset', 0, 2040, 1440, 900, {},
  titlebar(1, [button('Cancel', { small: true, id: 'add-cancel' }), button('Add 12 caps', { kind: 'main', small: true, id: 'add-done' })], { prefix: 'add-' }),
  row({ name: 'Body', w: 'fill', h: 'fill', align: 'start' },
    col({ name: 'Form', w: 520, h: 'fill', fill: '$surface', pad: [36, 40], gap: 28 },
      text('Add a keyset', { size: 32, weight: 600, lh: 1.15 }),
      field('Look under one cap. What do you see?', row({ w: 'fill', gap: 12, align: 'start', name: 'Stems' }, under('choc', true), under('mx'))),
      field('Name', row({ name: 'Input', w: 'fill', h: 40, pad: [0, 12], radius: 8, fill: '$raised', line: '$line' }, text('Lime and bone', { size: 14 }))),
      field('Colours', col({ w: 'fill', name: 'Colour list' }, count('#C6F135', 'Lime', 2), count('#EFE9DC', 'Bone', 10)), row({ name: 'Add', gap: 8 }, icon('plus', 16), text('Add a colour', { weight: 600 }))),
      box({ name: 'Space', w: 'fill', h: 'fill' }),
      row({ name: 'By photo', w: 'fill', gap: 12, align: 'start' }, icon('camera', 20, '$muted'), text('Connected to an agent? Send it a photo of your caps and ask it to add them.', { color: '$muted', w: 'fill' }))),
    box({ name: 'Stage', w: 'fill', h: 'fill', clip: true },
      model('day', { id: 'add-pad', x: 0, y: 0, w: 'fill', h: 'fill', faces: Object.assign({ plate: 'art-plate' }, ...Array.from({ length: 12 }, (_, i) => ({ ['cap-' + (i + 1)]: i === 0 || i === 11 ? 'face-lime' : 'face-bone' }))), camera: { yaw: 24, pitch: 38, lens: 85, distance: 31, target: [0, .2, -.2] } }))));
return Check('add-set').map(i => [i.kind, i.name, i.by]).slice(0, 12);
