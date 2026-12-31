const swatches = list => row({ name: 'Colours', gap: 3 }, ...list.map(c => L('rectangle', { name: c, width: 14, height: 14, radius: 4, fill: CAPS[c] })));
const set = (n, d, list, on) => col({ name: 'Keyset ' + n, w: 'fill', gap: 8, pad: 12, radius: 10, fill: on ? '$raised' : undefined, line: on ? '$ink' : undefined, lineWidth: 1.5 }, text(n, { weight: 600, size: 14 }), swatches(list), text(d, { size: 12, color: '$muted' }));
const look = (id, n, list, on) => col({ id, name: 'Look ' + n, gap: 8, w: 'fill' }, box({ name: 'Picture', w: 'fill', h: 150, radius: 10, fill: on ? '$raised' : '$ground', line: on ? '$ink' : undefined, lineWidth: 1.5 }, lid(122, lookFills(list), { x: 13, y: 14, lw: 1 })), text(n, { weight: on ? 600 : 400 }));
const RED = [...Array(11).fill('black'), 'red'];
const said = (ic, t) => row({ name: 'Note ' + t.slice(0, 12), w: 'fill', gap: 10, align: 'start' }, icon(ic, 18, '$muted'), text(t, { w: 'fill' }));
const caps = (id, name, x, list, lifted, selected, notes) => { const p = id + '-', same = list === OUT_OF_BOX;
screen(id, name, x, 1020, 1440, 900, {},
  titlebar(1, same ? [button('Undo', { small: true })] : [button('Undo', { small: true }), button('Show me the swaps', { kind: 'main', small: true, id: p + 'swaps' })], { prefix: p }),
  row({ name: 'Body', w: 'fill', h: 'fill', align: 'start' },
    col({ name: 'Keysets', w: 216, h: 'fill', pad: [20, 12, 16, 12], gap: 4, fill: '$surface' }, box({ name: 'Head', w: 'fill', h: 28 }, text('Your keysets', { size: 15, weight: 600, x: 8, y: 0 })),
      set('Together bag', '30 icons, 15 plain', ['black', 'red', 'pink', 'purple', 'blue', 'green'], true), set('Came on the pad', '12 plain caps', ['red', 'pink', 'purple', 'blue', 'green']),
      row({ id: p + 'add', name: 'Add a keyset', gap: 8, pad: 12, w: 'fill' }, icon('plus', 16), text('Add a keyset', { weight: 600 })),
      box({ name: 'Space', w: 'fill', h: 'fill' }), row({ name: 'Note', gap: 10, pad: [0, 8], w: 'fill', align: 'start' }, icon('eye', 20, '$muted'), text('Caps are for looks. Changing them here never changes what a key does.', { size: 12, color: '$muted', w: 'fill' }))),
    box({ name: 'Stage', w: 'fill', h: 'fill', clip: true },
      model('day', { id: p + 'pad', x: 0, y: 0, w: 'fill', h: 540, faces: capFaces(list), pose: lifted ? { ['lift-' + lifted]: .62 } : {}, camera: { yaw: -16, pitch: 52, lens: 85, distance: 51, target: [0, .2, -.3] } }),
      model('tray', { id: p + 'tray', x: 0, y: 526, w: 'fill', h: 318, faces: trayFaces, pose: same ? {} : taken(list, lifted), camera: { yaw: 0, pitch: 64, lens: 85, distance: 79, target: [0, -.5, 0] } }),
      lifted ? row({ name: 'What this key does', x: 640, y: 96, h: 36, gap: 8, pad: [0, 14], radius: 18, fill: '$raised', line: '$line' }, glyph('line', 18, '$ink'), text('This key does Line', { weight: 600 })) : null),
    panel({ gap: 16 },
      row({ name: 'Head', w: 'fill' }, text('Looks', { size: 22, weight: 600, lh: 1.2, w: 'fill' }), selected == null ? null : row({ name: 'Save as new', gap: 6 }, icon('plus', 14), text('Save as new', { weight: 600 }))),
      col({ name: 'Looks', w: 'fill', gap: 14 }, row({ name: 'Looks row', w: 'fill', gap: 12 }, look(p + 'look-mix', 'Purple ends', MIX, selected === 0), look(p + 'look-box', 'Out of the box', OUT_OF_BOX, selected === 1)), row({ name: 'Looks row', w: 'fill', gap: 12 }, look(p + 'look-icons', 'All icons', ALL_ICONS, selected === 2), look(p + 'look-red', 'One red key', RED))),
      rule(),
      row({ name: 'Knob', w: 'fill', gap: 6 }, text('Knob', { w: 'fill' }), ...['#292928', '#F4F4F6', '#DDE6EC', '#F07A2B', '#7E5BC2'].map((c, i) => box({ name: ['Black', 'White', 'Clear', 'Orange', 'Atomic purple'][i], w: 28, h: 28, radius: 14, line: i ? undefined : '$ink', lineWidth: 1.5 }, L('ellipse', { name: 'Colour', x: 4, y: 4, width: 20, height: 20, fill: c, line: '$line' })))),
      box({ name: 'Space', w: 'fill', h: 'fill' }), rule(), ...notes.map(n => said(...n)),
      same ? null : button('I’ve already swapped them', { w: 'fill', id: p + 'done' })))); };
caps('caps', 'Caps, swapping one', 0, MIX, 6, 0, [['check', 'All 8 icons match what their keys do.'], ['info', 'Uses 3 purple caps from the bag and 1 that came on the pad.'], ['hand', '12 caps differ from what you last said is on the pad.']]);
caps('caps-icons', 'Caps, all icons', 1560, ALL_ICONS, 0, 2, [['check', 'All 12 icons match what their keys do.'], ['hand', '12 caps differ from what you last said is on the pad.']]);
caps('caps-box', 'Caps, out of the box', 3120, OUT_OF_BOX, 0, 1, [['hand', 'This is what you last said is on the pad.']]);
return ['caps', 'caps-icons', 'caps-box'].flatMap(i => Check(i)).map(i => [i.kind, i.name, i.by]).slice(0, 12);
