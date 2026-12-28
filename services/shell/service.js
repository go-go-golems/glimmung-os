// The shell: a place for a developer's lines. They run inside of this service, so
// they can use what every service can: use("counter") for the library of another
// one. init lets this service install others, too.
service('shell')
  .doc({ text: 'A place for lines of JavaScript. Try: await use("counter").' })
  .state({});
