// A service with a setting, for tests/keeps.py: goal is kept, now is not.
service('heater')
  .doc({ text: 'Keep a room warm.' })
  .state({ now: 15 })
  .state({ goal: 50, name: 'one' }, { until: 'changed' })
  .call('set', {
    takes: { goal: 'number' }, returns: 'number',
    run: ({ state, goal }) => (state.goal = goal),
  })
  .call('warm', { returns: 'number', run: ({ state }) => ++state.now })
  .call('look', { run: ({ state }) => state });
