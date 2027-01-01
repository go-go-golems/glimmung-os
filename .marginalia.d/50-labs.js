// How a lab is shown: its answers are closed until the reader wants them.

/** @type {import("marginalia").Part} */
export default s => s
  .view('Lab', v => v
    .files('handbook/**/[0-9][0-9]-*.md')
    .section('Answers', x => x
      .about('Closed, so that you can try the questions first.')
      .fold()));
