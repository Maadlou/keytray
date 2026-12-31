const turn = (n, how, k, ic, on) => row({ name: how, w: 'fill', gap: 14, pad: [10, 12], radius: 10, fill: on ? '$raised' : undefined, line: on ? '$ink' : '$line', lineWidth: on ? 1.5 : 1 }, icon(ic, 24), col({ gap: 2, w: 'fill' }, text(how, { size: 12, color: '$muted' }), text(n, { weight: 600, size: 15 })), k ? keys(k, '$ink', 14) : text('Choose', { weight: 600 }));
const tag = (n, ic, x, y, on) => row({ name: 'Tag ' + n, x, y, h: 36, gap: 8, pad: [0, 14], radius: 18, fill: on ? '$ink' : '$raised', line: on ? undefined : '$line' }, icon(ic, 18, on ? '$surface' : '$ink'), text(n, { weight: 600, color: on ? '$surface' : '$ink' }));
screen('knob', 'Keys, knob selected', 1560, 0, 1440, 900, {},
  titlebar(0, [text('Everything is on the pad', { color: '$muted' })], { prefix: 'knob-' }),
  row({ name: 'Body', w: 'fill', h: 'fill', align: 'start' },
    layerList(0, { prefix: 'knob-' }),
    box({ name: 'Stage', w: 'fill', h: 'fill', clip: true },
      model('day', { id: 'knob-pad', x: 0, y: 0, w: 'fill', h: 'fill', faces: toolFaces({ 'cap-4': 'face-t-4c' }), pose: { 'knob-turn': .2 }, camera: { yaw: -30, pitch: 42, lens: 85, distance: 21, target: [2.2, .6, -2.4] } }),
      tag('Undo', 'arrow-counter-clockwise', 288, 236), tag('Redo', 'arrow-clockwise', 580, 236, true),
      row({ name: 'View', x: 20, y: 788, gap: 8 }, button('Whole pad', { ic: 'arrow-left', id: 'knob-back' }))),
    panel({},
      col({ gap: 6, w: 'fill' }, text('Knob', { size: 22, weight: 600, lh: 1.2 }), text('Top right on Tools', { color: '$muted' })),
      col({ name: 'Moves', gap: 8, w: 'fill' }, turn('Undo', 'Turn left', '⌘Z', 'arrow-counter-clockwise'), turn('Redo', 'Turn right', '⇧⌘Z', 'arrow-clockwise', true), turn('Nothing yet', 'Press', null, 'arrow-line-down')),
      col({ name: 'Good on a knob', w: 'fill', h: 'fill', clip: true, gap: 2 }, row({ name: 'Find', w: 'fill', gap: 8 }, search('Search actions'), button('Record keys', { ic: 'record' })), groupHead('Works well on a knob'), actionRow('Redo', '⇧⌘Z', 'arrow-clockwise', true), actionRow('Zoom in', '=', 'magnifying-glass-plus'), actionRow('Bring forward', '⌘]', 'stack-plus'), actionRow('Volume up', '', 'speaker-high'), actionRow('Brightness up', '', 'sun'), actionRow('Next tab', '⌃Tab', 'tabs')),
      rule(), layoutNote())));
return Check('knob').map(i => [i.kind, i.name, i.by]).slice(0, 12);
