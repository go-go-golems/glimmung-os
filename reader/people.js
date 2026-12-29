// people.js — the people who are reading: my own name and colour.
import { $, button, make, post, toast } from './dom.js';
import { esc, tag } from './text.js';

// app.js puts these in: refresh()
export const app = {};
export let me = null; // {id, name, colour}, or null without a cookie

const circle = p =>
  tag(
    'button.face.person-' + p.colour,
    { type: 'button', 'data-id': p.id },
    esc([...(p.name || '?')][0].toUpperCase()),
  );

export function drawPeople(state) {
  me = state.me;
  const box = $('#people'),
    now = me ? circle(me) : '';
  if (box.dataset.was === now + me?.name) return;
  box.dataset.was = now + me?.name;
  box.innerHTML = now;
  if (!me) return;
  const b = box.lastElementChild;
  b.classList.add('me');
  b.title = me.name ? `You are ${me.name}` : 'Say who you are';
  b.onclick = () => nameMenu(b);
}

// a small window under my circle: name and colour
function nameMenu(by) {
  $('.menu')?.remove();
  const m = make(
      'form',
      'menu who',
      tag('input.field', {
        'aria-label': 'Your name',
        placeholder: 'Your name',
        maxlength: 40,
        value: me.name,
      }) +
        tag(
          'div.colours',
          { role: 'group', 'aria-label': 'Your colour' },
          [0, 1, 2, 3, 4, 5, 6, 7].map(c =>
            tag('button.face.person-' + c, {
              type: 'button',
              'data-c': c,
              'aria-label': 'Colour ' + (c + 1),
              'aria-pressed': String(c === me.colour),
            }),
          ),
        ) +
        tag('p.dim', {}, 'Others see it at your comments.'),
    ),
    field = $('input', m),
    off = () => {
      m.remove();
      removeEventListener('pointerdown', out, true);
    },
    out = e => m.contains(e.target) || off();
  let colour = me.colour;
  $('.colours', m).onclick = e => {
    if (!e.target.dataset.c) return;
    colour = +e.target.dataset.c;
    for (const b of $('.colours', m).children)
      b.setAttribute('aria-pressed', b === e.target);
  };
  m.append(button('Save', 'btn primary', () => m.requestSubmit()));
  m.onkeydown = e => e.key === 'Escape' && off();
  m.onsubmit = async e => {
    e.preventDefault();
    try {
      await post('/api/me', { name: field.value, colour });
      off();
      app.refresh();
    } catch (x) {
      toast(x.message);
    }
  };
  document.body.append(m);
  const r = by.getBoundingClientRect();
  m.style.top = r.bottom + 5 + 'px';
  m.style.left = Math.max(8, r.right - m.offsetWidth) + 'px';
  addEventListener('pointerdown', out, true);
  field.focus();
}
