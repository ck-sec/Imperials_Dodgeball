// Rules demo: a dodgeball court from above that plays one short scene per rule.
// All units are metres. The home team (navy) plays left to right.
(function () {
  'use strict';
  const stage = document.querySelector('[data-court]');
  const buttons = Array.from(document.querySelectorAll('[data-play]'));
  if (!stage || !buttons.length) return;

  const NS = 'http://www.w3.org/2000/svg';
  const reduced = window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : { matches: false };

  // Player tracks are [time, x, y] key positions; players hold still between two equal keys.
  // Ball events: hold = carried by a player, fly = thrown to a point within d seconds.
  const home = [[4.6, 1.1], [5.4, 2.6], [4.4, 4.0], [5.6, 5.3], [4.6, 6.8], [5.2, 8.1]];
  const away = [[13.3, 1.0], [12.5, 2.4], [13.4, 3.8], [12.6, 5.2], [13.5, 6.6], [12.7, 8.0]];
  const box = 10.25;
  const at = function (point) { return [[0, point[0], point[1]]]; };
  const lineup = function () {
    const players = {};
    home.forEach(function (point, i) { players['h' + i] = at(point); });
    away.forEach(function (point, i) { players['a' + i] = at(point); });
    return players;
  };

  function kickoff() {
    const rows = [0.95, 2.35, 3.75, 5.25, 6.65, 8.05];
    const scene = { length: 6.4, still: 5.8, players: {}, balls: [], rings: [] };
    rows.forEach(function (y, i) {
      const ownBall = i > 2;
      scene.players['h' + i] = [[0, 0.55, y], [0.9, 0.55, y], [ownBall ? 2.6 : 2.3, ownBall ? 8.35 : 5.6, y], [2.75, ownBall ? 8.35 : 5.6, y], [4.5, home[i][0], home[i][1]]];
      scene.players['a' + i] = [[0, 17.45, y], [0.9, 17.45, y], [ownBall ? 2.3 : 2.6, ownBall ? 12.4 : 9.65, y], [2.75, ownBall ? 12.4 : 9.65, y], [4.5, away[i][0], away[i][1]]];
      scene.balls.push({ x: 9, y: y, events: [{ t: 2.62, hold: (ownBall ? 'h' : 'a') + i }] });
    });
    return scene;
  }

  function hit() {
    const players = lineup();
    players.h3 = [[0, 5.6, 5.3], [0.7, 5.6, 5.3], [1.5, 7.9, 4.9], [2.4, 7.9, 4.9], [3.6, 5.9, 5.2]];
    players.a2 = [[0, 13.4, 3.8], [1.45, 13.4, 3.8], [1.8, 13.5, 3.5], [2.6, 13.5, 3.5], [4.2, 15.3, 6.9], [5.4, 13.4, box]];
    return {
      length: 6.4, still: 1.8, players: players,
      balls: [
        { x: 0, y: 0, events: [{ t: 0, hold: 'h3' }, { t: 1.45, fly: [13.2, 3.6], d: 0.38, trail: true }, { t: 1.83, fly: [10.7, 2.2], d: 1.5 }] },
        { x: 0, y: 0, events: [{ t: 0, hold: 'a4' }] },
        { x: 0, y: 0, events: [{ t: 0, hold: 'h0' }] }
      ],
      rings: [{ t: 1.83, x: 13.4, y: 3.55, color: '#E0184A' }]
    };
  }

  function caught() {
    const players = lineup();
    players.h1 = [[0, 6.9, box], [2.9, 6.9, box], [4.9, 5.4, 2.6]];
    players.a3 = [[0, 12.6, 5.2], [0.7, 12.6, 5.2], [1.5, 10.1, 4.9], [2.7, 10.1, 4.9], [4.9, 11.2, box]];
    players.h2 = [[0, 4.4, 4.0], [1.5, 4.4, 4.0], [1.88, 4.7, 4.3]];
    return {
      length: 6.4, still: 1.9, players: players,
      balls: [
        { x: 0, y: 0, events: [{ t: 0, hold: 'a3' }, { t: 1.45, fly: [5.2, 4.45], d: 0.45, trail: true }, { t: 1.9, hold: 'h2' }] },
        { x: 0, y: 0, events: [{ t: 0, hold: 'h5' }] },
        { x: 0, y: 0, events: [{ t: 0, hold: 'a1' }] }
      ],
      rings: [{ t: 1.9, x: 5.1, y: 4.45, color: '#FFE21A' }]
    };
  }

  function block() {
    const players = lineup();
    players.a4 = [[0, 13.5, 6.6], [0.7, 13.5, 6.6], [1.5, 10.2, 5.6], [2.6, 10.2, 5.6], [3.8, 13.0, 6.4]];
    players.h2 = [[0, 4.6, 4.0], [2.4, 4.6, 4.0], [3.1, 6.6, 3.6], [4.3, 6.6, 3.6]];
    return {
      length: 6, still: 1.95, players: players,
      balls: [
        { x: 0, y: 0, events: [{ t: 0, hold: 'a4' }, { t: 1.45, fly: [5.35, 4.32], d: 0.45, trail: true }, { t: 1.9, fly: [8.2, 1.4], d: 1.6 }] },
        { x: 0, y: 0, events: [{ t: 0, hold: 'h2', front: true }] },
        { x: 0, y: 0, events: [{ t: 0, hold: 'h5' }] }
      ],
      rings: [{ t: 1.9, x: 5.2, y: 4.3, color: '#FFFFFF' }]
    };
  }

  function clear() {
    const players = lineup();
    [0, 1, 2, 3, 5].forEach(function (i, n) { players['a' + i] = [[0, 10.6 + n * 1.05, box]]; });
    players.a4 = [[0, 14.2, 4.6], [1.2, 14.2, 4.6], [1.7, 14.4, 2.9], [2.5, 14.3, 3.1], [3.3, 14.3, 3.1], [5.4, 16.4, box]];
    players.h1 = [[0, 5.4, 2.6], [0.5, 5.4, 2.6], [1.25, 8.0, 3.0], [3.4, 8.0, 3.0], [4.4, 7.4, 3.4]];
    players.h4 = [[0, 4.6, 6.8], [1.2, 4.6, 6.8], [2.05, 8.1, 5.4], [3.4, 8.1, 5.4], [4.4, 7.4, 5.2]];
    return {
      length: 6.6, still: 2.5, players: players, cheer: 2.7,
      balls: [
        { x: 0, y: 0, events: [{ t: 0, hold: 'h1' }, { t: 1.25, fly: [17.6, 5.3], d: 0.6, trail: true }] },
        { x: 0, y: 0, events: [{ t: 0, hold: 'h4' }, { t: 2.1, fly: [14.1, 3.2], d: 0.38, trail: true }, { t: 2.48, fly: [12.2, 1.6], d: 1.4 }] },
        { x: 0, y: 0, events: [{ t: 0, hold: 'h3' }] }
      ],
      rings: [{ t: 2.48, x: 14.2, y: 3.15, color: '#E0184A' }]
    };
  }

  const scenes = { kickoff: kickoff(), hit: hit(), catch: caught(), block: block(), clear: clear() };

  function make(name, attributes, parent) {
    const element = document.createElementNS(NS, name);
    Object.keys(attributes).forEach(function (key) { element.setAttribute(key, attributes[key]); });
    if (parent) parent.appendChild(element);
    return element;
  }

  const svg = make('svg', { viewBox: '-0.1 -0.1 18.2 11.3', focusable: 'false' }, stage);
  const lines = make('g', { fill: 'none', stroke: '#fff', 'stroke-width': 0.12 }, svg);
  make('rect', { x: 0, y: 0, width: 18, height: 9 }, lines);
  make('path', { d: 'M9 0V9' }, lines);
  make('path', { d: 'M0 11.05H8.6M9.4 11.05H18', 'stroke-dasharray': '.45 .3' }, lines);
  [[0, 'start'], [18, 'end']].forEach(function (entry) {
    make('text', { x: entry[0], y: 10.45, 'text-anchor': entry[1], fill: '#0E1D45', 'font-family': 'Barlow Condensed, sans-serif', 'font-weight': 700, 'font-size': 0.78 }, svg).textContent = 'Out-Box';
  });
  const shadows = make('g', { fill: '#0E1D45', opacity: 0.22 }, svg);
  const trails = make('g', { fill: 'none', stroke: '#fff', 'stroke-width': 0.09, 'stroke-dasharray': '.28 .2' }, svg);
  const actors = make('g', {}, svg);
  const rings = make('g', { fill: 'none' }, svg);

  const figures = {};
  ['h', 'a'].forEach(function (team) {
    for (let i = 0; i < 6; i += 1) {
      const group = make('g', {}, actors);
      make('ellipse', { rx: 0.31, ry: 0.6, fill: team === 'h' ? '#0E1D45' : '#FFFFFF' }, group);
      make('circle', { cx: 0.05, r: 0.27, fill: team === 'h' ? '#F5A520' : '#E0184A' }, group);
      figures[team + i] = { group: group, shadow: make('ellipse', { rx: 0.42, ry: 0.62 }, shadows), angle: team === 'h' ? 0 : 180 };
    }
  });
  const ballFigures = [0, 1, 2, 3, 4, 5].map(function () {
    return {
      shadow: make('circle', { r: 0.27 }, shadows),
      trail: make('path', {}, trails),
      ball: make('circle', { r: 0.29, fill: '#FFE21A' }, actors)
    };
  });
  const ringFigures = [make('circle', { 'stroke-width': 0.13 }, rings)];

  const smooth = function (p) { return p * p * (3 - 2 * p); };
  const clamp = function (p) { return Math.max(0, Math.min(1, p)); };

  function playerAt(scene, id, t) {
    const track = scene.players[id];
    let i = 0;
    while (i < track.length - 1 && t >= track[i + 1][0]) i += 1;
    const from = track[i];
    const to = track[i + 1];
    if (!to) return { x: from[1], y: from[2], moving: null };
    const p = smooth(clamp((t - from[0]) / (to[0] - from[0])));
    const dx = to[1] - from[1];
    const dy = to[2] - from[2];
    const speed = Math.hypot(dx, dy) / (to[0] - from[0]);
    return { x: from[1] + dx * p, y: from[2] + dy * p, moving: speed > 1.4 ? Math.atan2(dy, dx) * 180 / Math.PI : null };
  }

  function held(scene, event, t) {
    const player = playerAt(scene, event.hold, t);
    const side = event.hold[0] === 'h' ? 1 : -1;
    return { x: player.x + side * (event.front ? 0.62 : 0.4), y: player.y + side * (event.front ? 0.22 : 0.5), height: 0 };
  }

  function ballAt(scene, ball, t, index) {
    let i = index === undefined ? ball.events.length - 1 : index;
    while (i >= 0 && ball.events[i].t > t) i -= 1;
    if (i < 0) return { x: ball.x, y: ball.y, height: 0 };
    const event = ball.events[i];
    if (event.hold) return held(scene, event, t);
    const from = ballAt(scene, ball, event.t, i - 1);
    const p = clamp((t - event.t) / event.d);
    const travelled = event.trail ? p : 1 - Math.pow(1 - p, 2.4);
    return {
      x: from.x + (event.fly[0] - from.x) * travelled,
      y: from.y + (event.fly[1] - from.y) * travelled,
      height: event.trail ? 0.9 - 0.35 * p : Math.abs(Math.cos(p * Math.PI * 1.5)) * 0.6 * (1 - p)
    };
  }

  function draw(scene, t, still) {
    Object.keys(figures).forEach(function (id, n) {
      const figure = figures[id];
      const player = playerAt(scene, id, t);
      const homeTeam = id[0] === 'h';
      const out = player.y > 9;
      let x = player.x;
      let y = player.y;
      if (!still && !player.moving && !out) {
        x += Math.sin(t * 2.3 + n * 1.7) * 0.05;
        y += Math.sin(t * 1.9 + n * 2.6) * 0.07;
      }
      const target = player.moving !== null && (out || player.y > 8.6 || scene === scenes.kickoff && t > 2.7 && t < 3.6) ? player.moving : (homeTeam ? 0 : 180);
      const turn = ((target - figure.angle + 540) % 360) - 180;
      figure.angle += still ? turn : turn * 0.16;
      let scale = 1;
      if (scene.cheer && homeTeam && t > scene.cheer) scale = 1 + Math.abs(Math.sin((t - scene.cheer) * 5 + n * 0.8)) * 0.24;
      figure.group.setAttribute('transform', 'translate(' + x + ' ' + y + ') rotate(' + figure.angle + ') scale(' + scale + ')');
      figure.group.setAttribute('opacity', out ? 0.62 : 1);
      figure.shadow.setAttribute('transform', 'translate(' + (x + 0.1 * scale) + ' ' + (y + 0.14 * scale) + ')');
    });
    ballFigures.forEach(function (figure, i) {
      const ball = scene.balls[i];
      const visible = Boolean(ball);
      [figure.ball, figure.shadow, figure.trail].forEach(function (element) { element.style.display = visible ? '' : 'none'; });
      if (!visible) return;
      const position = ballAt(scene, ball, t);
      figure.ball.setAttribute('transform', 'translate(' + position.x + ' ' + (position.y - position.height * 0.25) + ') scale(' + (1 + position.height * 0.22) + ')');
      figure.shadow.setAttribute('transform', 'translate(' + (position.x + 0.07 + position.height * 0.25) + ' ' + (position.y + 0.1 + position.height * 0.45) + ')');
      const thrown = ball.events.findIndex(function (event) { return event.trail; });
      const event = ball.events[thrown];
      if (event && t >= event.t) {
        const start = ballAt(scene, ball, event.t, thrown - 1);
        const end = t < event.t + event.d ? position : { x: event.fly[0], y: event.fly[1] };
        figure.trail.setAttribute('d', 'M' + start.x + ' ' + start.y + 'L' + end.x + ' ' + end.y);
        figure.trail.setAttribute('opacity', still ? 1 : clamp(1 - (t - event.t - event.d - 0.9) / 0.6));
      } else {
        figure.trail.setAttribute('d', '');
      }
    });
    ringFigures.forEach(function (figure, i) {
      const ring = scene.rings[i];
      const age = ring ? t - ring.t : -1;
      const visible = Boolean(ring) && (still || (age >= 0 && age < 0.8));
      figure.style.display = visible ? '' : 'none';
      if (!visible) return;
      const p = still ? 0.45 : age / 0.8;
      figure.setAttribute('cx', ring.x);
      figure.setAttribute('cy', ring.y);
      figure.setAttribute('r', 0.4 + 1.1 * (1 - Math.pow(1 - p, 3)));
      figure.setAttribute('stroke', ring.color);
      figure.setAttribute('opacity', still ? 1 : 1 - p);
    });
  }

  let current = buttons[0].dataset.play;
  let started = 0;
  let visible = false;
  let frame = 0;

  function tick(now) {
    frame = 0;
    if (!visible || reduced.matches) return;
    const scene = scenes[current];
    if (!started) started = now;
    const t = (now - started) / 1000;
    if (t > scene.length) {
      started = now;
      draw(scene, 0, false);
    } else {
      draw(scene, t, false);
    }
    actors.setAttribute('opacity', Math.min(1, Math.min(t, scene.length - t) / 0.3 + 0.05));
    frame = requestAnimationFrame(tick);
  }

  function run() {
    if (reduced.matches) {
      actors.setAttribute('opacity', 1);
      draw(scenes[current], scenes[current].still, true);
    } else if (visible && !frame) {
      frame = requestAnimationFrame(tick);
    }
  }

  function select(name) {
    current = name;
    started = 0;
    Object.keys(figures).forEach(function (id) { figures[id].angle = id[0] === 'h' ? 0 : 180; });
    buttons.forEach(function (button) {
      const active = button.dataset.play === name;
      button.setAttribute('aria-expanded', String(active));
      document.getElementById(button.getAttribute('aria-controls')).hidden = !active;
    });
    run();
  }

  buttons.forEach(function (button) {
    button.addEventListener('click', function () { select(button.dataset.play); });
  });
  draw(scenes[current], 0, false);
  run();
  if ('IntersectionObserver' in window) {
    new IntersectionObserver(function (entries) {
      visible = entries[entries.length - 1].isIntersecting;
      if (visible) run();
    }, { threshold: 0.2 }).observe(stage);
  } else {
    visible = true;
    run();
  }
  if (typeof reduced.addEventListener === 'function') reduced.addEventListener('change', run);
})();
