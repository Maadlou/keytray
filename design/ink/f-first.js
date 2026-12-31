const bar = (o = {}) => row({ name: 'Title bar', w: 'fill', h: 56, pad: [0, 20], ...o }, lights());
const Y = '#FFC800';
screen('first-plug', 'First run, plug in', 0, 0, 1440, 900, { fill: Y }, box({ name: 'Page', w: 'fill', h: 'fill' },
  row({ name: 'Window buttons', x: 20, y: 0, h: 56 }, lights()),
  L('rectangle', { name: 'Cable', x: 963, y: -20, width: 34, height: 176, line: '#17171A', lineWidth: 5.5, fill: Y }), L('rectangle', { name: 'Plug', x: 944, y: 60, width: 72, height: 96, radius: 12, line: '#17171A', lineWidth: 5.5, fill: Y }),
  lid(660, {}, { x: 650, y: 156, ink: '#17171A', lw: 5.5, detail: true }),
  ...[0, 1, 2, 3, 4].map(i => L('rectangle', { name: 'Roller ridge', x: 784, y: 294 + i * 13, width: 62, height: 3.5, fill: '#17171A' })),
  L('rectangle', { name: 'Pointer', x: 813, y: 112, width: 3, height: 172, fill: '#17171A' }), text('The roller', { size: 18, weight: 600, color: '#17171A', x: 744, y: 80, w: 142, center: true }),
  col({ name: 'Words', x: 72, y: 190, w: 500, gap: 24 }, text('Plug in your Creator Micro', { size: 72, weight: 600, color: '#17171A', w: 'fill', lh: 1, ls: -2 }),
    text('Keep your fingers off the roller while you plug it in. Holding it down erases the pad.', { size: 18, weight: 600, color: '#17171A', w: 'fill', lh: 1.5 }),
    text('Use a USB-C cable that carries data. One that only charges lights the pad up, and nothing else works.', { size: 18, color: '#17171A', w: 'fill', lh: 1.5 }),
    row({ name: 'Waiting', gap: 10, pad: [8, 0, 0, 0] }, icon('usb', 22, '#17171A'), text('Waiting for the pad', { size: 16, weight: 600, color: '#17171A' })),
    text('Lights on, but still waiting? Try another cable.', { size: 15, color: '#17171A', w: 'fill' })),
  row({ id: 'first-skip', name: 'Skip', x: 72, y: 824, h: 36, gap: 8 }, text('Look around without it', { size: 14, weight: 600, color: '#17171A' }), icon('arrow-right', 16, '#17171A'))));
const choice = (t, d, on, id) => row({ id, name: 'Choice ' + t, w: 'fill', gap: 14, pad: [14, 16], radius: 10, align: 'start', fill: on ? '$raised' : undefined, line: on ? '$ink' : '$line', lineWidth: on ? 1.5 : 1 }, box({ name: on ? 'Chosen' : 'Not chosen', w: 20, h: 20, radius: 10, line: on ? '$ink' : '$muted', lineWidth: on ? 6 : 1.5 }), col({ gap: 2, w: 'fill' }, text(t, { size: 15, weight: 600 }), text(d, { color: '$muted', w: 'fill' })));
screen('first-found', 'First run, found', 1560, 0, 1440, 900, {}, box({ name: 'Page', w: 'fill', h: 'fill' },
  model('day', { id: 'found-pad', x: 0, y: 0, width: 880, h: 'fill', faces: capFaces(OUT_OF_BOX), camera: { yaw: 28, pitch: 44, lens: 85, distance: 44, target: [0, 0, -.4] } }),
  row({ name: 'Window buttons', x: 20, y: 0, h: 56 }, lights()),
  col({ name: 'Choices', x: 880, y: 0, w: 560, h: 'fill', fill: '$surface', pad: [96, 56, 40, 56], gap: 28 },
    col({ w: 'fill', gap: 12 }, text('There it is', { size: 44, weight: 600, lh: 1.1, ls: -1 }), text('Everything on it is saved, so you can always go back. What should it start with?', { size: 16, w: 'fill', color: '$muted' })),
    col({ w: 'fill', gap: 10, name: 'Options' }, choice('What’s on it now', '4 layers. You’ll see every key before you change one.', true), choice('The Figma set', 'Tools, arranging and components on three layers.'), choice('Let Claude set it up', 'Needs Claude Code or Claude Desktop on this Mac.', false, 'found-claude'), choice('Nothing', 'Four empty layers. The smiley still switches between them.')),
    button('Continue', { kind: 'main', id: 'found-go', h: 44, w: 'fill' }), box({ name: 'Space', w: 'fill', h: 'fill' }),
    row({ w: 'fill', gap: 10, name: 'Backup' }, icon('archive', 18, '$muted'), text('Saved today, 13:31. Restore it any time in History.', { color: '$muted', w: 'fill' }), text('Show file', { weight: 600 })))));
const fix = (ic, t, d, act, bad) => row({ name: 'Fix ' + t, w: 'fill', gap: 16, pad: [18, 0], align: 'start' }, icon(ic, 24, bad ? '$bad' : '$ink'), col({ gap: 4, w: 'fill' }, text(t, { size: 15, weight: 600 }), text(d, { color: '$muted', w: 'fill' })), act && button(act, { small: true }));
screen('first-stuck', 'First run, not answering', 0, 1020, 1440, 900, {}, box({ name: 'Page', w: 'fill', h: 'fill' },
  model('day', { id: 'stuck-pad', x: 0, y: 0, width: 880, h: 'fill', faces: capFaces(OUT_OF_BOX), camera: { yaw: 172, pitch: 34, lens: 85, distance: 30, target: [0, 0, -3.5] } }),
  row({ name: 'Window buttons', x: 20, y: 0, h: 56 }, lights()),
  col({ name: 'Fixes', x: 880, y: 0, w: 560, h: 'fill', fill: '$surface', pad: [96, 56, 40, 56], gap: 24 },
    col({ w: 'fill', gap: 12 }, text('Your Mac sees the pad, but it isn’t answering', { size: 36, weight: 600, lh: 1.12, ls: -.6, w: 'fill' }), text('It’s usually one of these.', { size: 16, w: 'fill', color: '$muted' })),
    col({ w: 'fill', name: 'Causes' }, fix('warning-circle', 'Karabiner-Elements is running', 'It takes over keyboards. Turn it off for the Creator Micro, or quit it.', 'Open it', true), rule(), fix('warning-circle', 'Logi Options+ is running', 'It can hold on to keyboards too. Quit it, then try again.', 'Open it', true), rule(), fix('browser', 'A browser tab may be holding the pad', 'Close any tab with VIA or a keyboard editor in it.'), rule(), fix('shield-check', 'macOS may be blocking Keytray', 'Look under Input Monitoring in Privacy & Security.', 'Open Settings')),
    button('Try again', { kind: 'main', id: 'stuck-retry', h: 44, w: 'fill' }))));
return ['first-plug', 'first-found', 'first-stuck'].flatMap(i => Check(i)).map(i => [i.kind, i.name, i.by]).slice(0, 12);
