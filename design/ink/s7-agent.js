const change = (a, k, b, k2, ic) => row({ name: 'Change ' + b, w: 'fill', gap: 12, h: 52 }, glyph(ic, 20, '$ink'), col({ gap: 1, w: 'fill' }, text(b, { weight: 600, size: 14 }), text('Was ' + a, { size: 12, color: '$muted' })), keys(k2, '$ink'), icon('x', 14, '$muted'));
const past = (who, what, when, act) => col({ name: 'History ' + what, w: 'fill', gap: 3, pad: [10, 8] }, row({ w: 'fill', name: 'Who' }, text(who, { size: 12, color: '$muted', w: 'fill' }), text(when, { size: 12, color: '$muted' })), text(what, { w: 'fill', weight: 500 }), act ? row({ name: act, gap: 6, pad: [4, 0, 0, 0] }, icon(act === 'Restore' ? 'clock-counter-clockwise' : 'arrow-counter-clockwise', 14), text(act, { weight: 600 })) : null);
screen('agent', 'Agent', 0, 3060, 1440, 900, {},
  titlebar(3, [button('Discard', { small: true, id: 'agent-no' }), button('Put 4 on pad', { kind: 'main', small: true, id: 'agent-yes' })], { prefix: 'agent-' }),
  row({ name: 'Body', w: 'fill', h: 'fill', align: 'start' },
    col({ name: 'History', w: 216, h: 'fill', pad: [20, 12, 16, 12], gap: 2, fill: '$surface' }, box({ name: 'Head', w: 'fill', h: 28 }, text('History', { size: 15, weight: 600, x: 8, y: 0 })),
      past('Claude', 'Made the Arrange layer, 12 keys', '14:02', 'Undo'), past('You', 'Changed lights to Swirl', '13:48'), past('You', 'Turned the knob into Undo and Redo', '13:40'), past('Keytray', 'Backed up the pad as it was', '13:31', 'Restore')),
    box({ name: 'Stage', w: 'fill', h: 'fill', clip: true },
      model('day', { id: 'agent-pad', x: 0, y: 0, w: 'fill', h: 'fill', faces: toolFaces({ 'cap-4': 'face-t-4c', ...Object.fromEntries([7, 8, 9, 10].map(i => ['cap-' + i, 'face-n-' + i])) }), pose: { 'lift-7': .1, 'lift-8': .1, 'lift-9': .1, 'lift-10': .1 }, camera: BIRD }), viewBar({ x: 20, y: 788 })),
    panel({ gap: 16 },
      col({ gap: 6, w: 'fill' }, text('Claude wants to change 4 keys', { size: 20, weight: 600, lh: 1.2, w: 'fill' }), text('Claude’s note: “Component shortcuts together on the third row. The align keys they replace are still on Arrange.”', { color: '$muted', w: 'fill' })),
      col({ name: 'Changes', w: 'fill' }, change('Align left', '⌥A', 'Create component', '⌥⌘K', 'component'), change('Space down', '', 'Detach instance', '⌥⌘B', 'link-break'), change('Space across', '', 'Quick insert', '⇧I', 'plus-square'), change('Align right', '', 'Auto layout', '⇧A', 'rows')),
      box({ name: 'Space', w: 'fill', h: 'fill' }), rule(),
      col({ name: 'Connection', w: 'fill', gap: 12 }, row({ w: 'fill', gap: 8, name: 'State' }, L('ellipse', { name: 'State', width: 8, height: 8, fill: '$good' }), text('Claude Code is connected', { weight: 600, w: 'fill' }), row({ id: 'agent-more', name: 'Connect another' }, text('Connect another', { weight: 600 }))),
        text('Works only on this Mac, while Keytray is open.', { color: '$muted', w: 'fill' }),
        row({ w: 'fill', gap: 12, name: 'Ask first' }, text('Ask me before changing the pad', { w: 'fill' }), toggle(true))))));

const step = (n, t, ...kids) => row({ name: 'Step ' + n, w: 'fill', gap: 14, align: 'start' }, row({ name: 'Number', w: 26, h: 26, radius: 13, justify: 'center', fill: '$ink' }, text(String(n), { weight: 600, color: '$surface' })), col({ name: 'What to do', w: 'fill', gap: 10, pad: [3, 0, 0, 0] }, text(t, { size: 15, weight: 600, w: 'fill' }), ...kids));
screen('agent-connect', 'Agent, connect Claude', 1560, 3060, 1440, 900, {},
  titlebar(3, [text('Everything is on the pad', { color: '$muted' })], { prefix: 'connect-' }),
  row({ name: 'Body', w: 'fill', h: 'fill', align: 'start' },
    box({ name: 'Stage', w: 'fill', h: 'fill', clip: true }, model('day', { id: 'connect-pad', x: 0, y: 0, w: 'fill', h: 'fill', faces: toolFaces({ 'cap-4': 'face-t-4c' }), camera: { yaw: 20, pitch: 50, lens: 85, distance: 41, target: [0, 0, -.5] } })),
    col({ name: 'Connect', w: 560, h: 'fill', fill: '$surface', pad: [56, 56, 40, 56], gap: 28 },
      col({ w: 'fill', gap: 12, name: 'Words' }, text('Let Claude set up your pad', { size: 36, weight: 600, lh: 1.12, ls: -.6, w: 'fill' }), text('Connect it once. After that it can suggest keys, and you decide what goes on the pad.', { size: 16, color: '$muted', w: 'fill' })),
      tabs(['Claude Code', 'Claude Desktop'], 0, { w: 'fill', each: 'fill' }),
      col({ w: 'fill', gap: 26, name: 'Steps' },
        step(1, 'Copy this', col({ name: 'Command', w: 'fill', gap: 12, pad: 14, radius: 8, fill: '$raised', line: '$line' }, code('claude mcp add --transport http keytray http://127.0.0.1:4127/mcp')), button('Copy', { kind: 'main', ic: 'copy', id: 'connect-copy' })),
        step(2, 'Paste it in Terminal and press Return', button('Open Terminal', { ic: 'terminal-window' })),
        step(3, 'Ask Claude for what you want', text('“Set up my pad for the way I use Figma.”', { size: 14, color: '$muted', w: 'fill' }))),
      box({ name: 'Space', w: 'fill', h: 'fill' }), rule(),
      row({ name: 'Waiting', w: 'fill', gap: 10 }, L('ellipse', { name: 'State', width: 8, height: 8, line: '$muted', lineWidth: 1.5 }), text('Waiting for Claude', { weight: 600, w: 'fill' }), text('Works only on this Mac, while Keytray is open', { color: '$muted' })))));
return [...Check('agent'), ...Check('agent-connect')].map(i => [i.kind, i.name, i.by]).slice(0, 12);
