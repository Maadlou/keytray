for (const id of ['cap-faces', 'art-plate', 'art-plate-lit']) if (Has(id)) Delete(id);
const face = (id, name, c, kid) => box({ id, name, w: 256, h: 256, fill: CAPS[c], clip: true }, kid);
const solids = Object.keys(CAPS).map(c => face('face-' + c, 'Cap ' + c, c));
const printed = PRINTED.map(([k, name]) => face('face-i-' + k, 'Cap ' + name, 'black', { ...fig(k, 88, ON.black), x: 84, y: 84 }));
Insert(ink.page, L('frame', { id: 'cap-faces', name: 'Cap faces', x: 0, y: 0, w: 2720, h: 'fit', fill: '$surface', radius: 16, layout: { direction: 'row', gap: 16, padding: [24, 24, 24, 24], wrap: true, line_gap: 16 }, kids: [...solids, ...printed] }));
Insert(ink.page, plateArt('art-plate', 2800, 0)); Insert(ink.page, plateArt('art-plate-lit', 2800, 1000, VIOLET));
return { faces: solids.length + printed.length, issues: Check('cap-faces').length };
