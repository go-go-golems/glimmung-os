// diagrams.js — draws the ```mermaid blocks of a document. text.js writes each
// as <mermaid-picture> with the source inside, so without this file, or if the
// source is wrong, one can still read it.
//
// The library is large, so it is fetched with the first diagram. It is version
// 13.0.0 from npmjs.org, unchanged.
let library;
const load = () =>
  (library ||= new Promise((done, failed) => {
    const s = document.createElement('script');
    s.src = '/reader/vendor/mermaid.min.js';
    s.onload = () => done(window.mermaid);
    s.onerror = () => failed(new Error('the library is missing'));
    document.head.append(s);
  }));

// It calculates with colours, so it needs numbers and not the names of ours
function colour(name) {
  const e = document.body.appendChild(document.createElement('i'));
  e.style.color = `var(--${name})`;
  const c = getComputedStyle(e).color;
  e.remove();
  return c;
}
function settings() {
  const [paper, panel, line, ink, quiet, link, note] = [
    'paper',
    'panel',
    'line',
    'ink',
    'quiet',
    'link',
    'note',
  ].map(colour);
  return {
    startOnLoad: false,
    securityLevel: 'strict',
    theme: 'base',
    fontFamily: getComputedStyle(document.body).fontFamily,
    sequence: { mirrorActors: false, messageMargin: 30, useMaxWidth: true },
    themeVariables: {
      fontSize: '14px',
      background: paper,
      primaryColor: panel,
      primaryBorderColor: quiet,
      primaryTextColor: ink,
      secondaryColor: panel,
      tertiaryColor: paper,
      tertiaryBorderColor: line,
      lineColor: quiet,
      textColor: ink,
      actorBkg: panel,
      actorBorder: quiet,
      actorTextColor: ink,
      actorLineColor: line,
      signalColor: quiet,
      signalTextColor: ink,
      labelBoxBkgColor: panel,
      labelBoxBorderColor: line,
      labelTextColor: ink,
      loopTextColor: ink,
      noteBkgColor: paper,
      noteBorderColor: note,
      noteTextColor: quiet,
      activationBkgColor: line,
      activationBorderColor: link,
      sequenceNumberColor: paper,
    },
  };
}

let count = 0;
class Picture extends HTMLElement {
  connectedCallback() {
    this.source ??= this.textContent;
    this.draw();
  }
  async draw() {
    try {
      const mermaid = await load();
      mermaid.initialize(settings());
      const { svg } = await mermaid.render('drawn' + ++count, this.source);
      this.innerHTML = svg;
      this.dataset.drawn = 'yes';
    } catch (e) {
      const pre = document.createElement('pre');
      pre.textContent = `This diagram has a mistake: ${e.message}\n\n${this.source}`;
      this.replaceChildren(pre);
      this.dataset.drawn = 'no';
    }
  }
}
customElements.define('mermaid-picture', Picture);

const again = () =>
  document.querySelectorAll('mermaid-picture').forEach(p => p.draw());
matchMedia('(prefers-color-scheme: dark)').addEventListener('change', again);
new MutationObserver(again).observe(document.documentElement, {
  attributeFilter: ['data-theme'],
});
