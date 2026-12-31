if (Has('key-labels')) Delete('key-labels');
const AUTO = ['Auto layout', '⇧ A', 'rows'];
const set = TOOLS.map((t, i) => labelFace('face-t-' + (i + 1), OUT_OF_BOX[i], i === 3 ? AUTO : t, i === 3 ? { ring: true, selected: true } : {}));
Insert(ink.page, L('frame', { id: 'key-labels', name: 'Key labels, Tools', x: 0, y: 1120, w: 2720, h: 'fit', fill: '$surface', radius: 16, layout: { direction: 'row', gap: 16, padding: [24, 24, 24, 24], wrap: true, line_gap: 16 }, kids: [...set, labelFace('face-t-4c', 'pink', TOOLS[3])] }));
return Check('key-labels').length;
