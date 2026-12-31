const go = (id, to) => Update(id, { design: { interactions: { click: { actions: [{ type: 'go', to, transition: { kind: 'dissolve', ms: 240 } }] } } } });
go('first-skip', 'keys'); go('found-go', 'keys'); go('found-claude', 'agent-connect'); go('stuck-retry', 'first-found');
Update('first-plug', { design: { interactions: { delay: { after_ms: 2600, actions: [{ type: 'go', to: 'first-found', transition: { kind: 'dissolve', ms: 300 } }] } }, prototype: { start: { name: 'First run' } } } });
const run = Play('first-plug', [{ wait: 3000 }, { click: 'found-go' }]); return [run.done, run.screen, run.trace.filter(t => t.problem)];
