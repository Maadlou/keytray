if (Has('extra-faces')) Delete('extra-faces');
Insert(ink.page, L('frame', { id: 'extra-faces', name: 'Caps from a keyset you add', x: 1300, y: 2620, w: 'fit', h: 'fit', fill: '$surface', radius: 16, layout: { direction: 'row', gap: 16, padding: [24, 24, 24, 24] }, kids: [box({ id: 'face-lime', name: 'Lime', w: 256, h: 256, fill: '#C6F135' }), box({ id: 'face-bone', name: 'Bone', w: 256, h: 256, fill: '#EFE9DC' })] }));
return 1;
