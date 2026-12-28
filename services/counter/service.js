// The counter of the roadmap: the smallest service that keeps something.
service('counter')
  .doc({ text: 'Count completed jobs.' })
  .doc(({ state }) => `The count is ${state.value}.`)
  .state({ value: 40 })
  .call('increment', {
    doc: 'Add amount and return the new count.',
    takes: { amount: 'number' },
    returns: 'number',
    run: ({ state, amount }) => (state.value += amount),
  });
