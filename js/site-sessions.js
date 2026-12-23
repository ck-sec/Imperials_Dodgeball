// "Next training" box: works out the next weekly session from the public season calendar,
// in Vienna time, skipping Vienna school holidays and public holidays.
// Without JavaScript, or if the calendar cannot be loaded, the static season note stays in place.
(function () {
  'use strict';
  const box = document.querySelector('[data-next-session]');
  if (!box) return;

  const names = {
    'monday-basic': { de: 'Grundlagentraining', en: 'Basic skills', place: 'O-MS Max Winter Platz 12' },
    'thursday-social': { de: 'Social League', en: 'Social League', place: 'Volksschule in der Krieau' },
    'friday-youth': { de: 'Jugendtraining', en: 'Youth training', place: 'Am Kaisermühlendamm 2' },
    'friday-adults': { de: 'Erwachsenentraining', en: 'Adult training', place: 'Am Kaisermühlendamm 2' }
  };
  const breaks = {
    Herbstferien: 'the autumn break',
    Weihnachtsferien: 'the Christmas holidays',
    Semesterferien: 'the semester break',
    Osterferien: 'the Easter holidays',
    Pfingstferien: 'the Whitsun break'
  };
  let next = null;

  function viennaNow() {
    const parts = {};
    new Intl.DateTimeFormat('en-GB', {
      timeZone: 'Europe/Vienna', hourCycle: 'h23',
      year: 'numeric', month: '2-digit', day: '2-digit', hour: '2-digit', minute: '2-digit'
    }).formatToParts(new Date()).forEach(function (part) { parts[part.type] = part.value; });
    return { date: parts.year + '-' + parts.month + '-' + parts.day, time: parts.hour + ':' + parts.minute };
  }

  // Calendar dates are plain days, so they are moved around in UTC and never shift with the visitor's clock.
  function day(date) { return new Date(date + 'T12:00:00Z'); }
  function addDay(date) {
    const value = day(date);
    value.setUTCDate(value.getUTCDate() + 1);
    return value.toISOString().slice(0, 10);
  }

  function findNext(calendar, now) {
    let pause = null;
    let date = now.date > calendar.start_date ? now.date : calendar.start_date;
    for (; date <= calendar.end_date; date = addDay(date)) {
      const weekday = day(date).getUTCDay();
      const slots = calendar.slots.filter(function (slot) { return slot.recurring_day === weekday; })
        .sort(function (a, b) { return a.start_time.localeCompare(b.start_time); });
      if (!slots.length) continue;
      const holiday = calendar.school_holidays.find(function (range) { return date >= range.start_date && date <= range.end_date; });
      const freeDay = calendar.public_holidays.concat(calendar.school_free_days).find(function (entry) { return entry.date === date; });
      if (holiday) { pause = pause || { name: holiday.name.split(' ')[0], until: holiday.end_date }; continue; }
      if (freeDay) { pause = pause || { on: date }; continue; }
      const slot = slots.find(function (entry) { return date !== now.date || entry.end_time > now.time; });
      if (slot) return { date: date, slot: slot, running: date === now.date && slot.start_time <= now.time, pause: pause };
    }
    return null;
  }

  function format(date, lang, options) {
    return new Intl.DateTimeFormat(lang === 'en' ? 'en-GB' : 'de-AT', Object.assign({ timeZone: 'UTC' }, options)).format(day(date));
  }

  function render() {
    if (!next) return;
    const lang = window.SiteLanguage && window.SiteLanguage.get() === 'en' ? 'en' : 'de';
    const en = lang === 'en';
    const name = names[next.slot.id] || { de: next.slot.title, en: next.slot.title, place: next.slot.location };
    const short = { day: 'numeric', month: 'long' };
    const when = format(next.date, lang, { weekday: 'long', day: 'numeric', month: 'long' });
    let note = name[lang] + ', ' + name.place + '.';
    if (next.pause && next.pause.until) {
      const until = format(next.pause.until, lang, short);
      note += en ? ' No training until ' + until + ' because of ' + (breaks[next.pause.name] || 'school holidays') + '.'
        : ' Bis ' + until + ' ist Pause wegen der ' + next.pause.name + '.';
    } else if (next.pause) {
      const on = format(next.pause.on, lang, short);
      note += en ? ' No training on ' + on + ' (holiday).' : ' Am ' + on + ' ist kein Training (Feiertag).';
    }
    box.querySelector('[data-next-label]').textContent = next.running ? (en ? 'Training right now' : 'Gerade ist Training')
      : (en ? 'Next training' : 'Nächstes Training');
    box.querySelector('[data-next-when]').textContent = when + ', ' + next.slot.start_time + (en ? '' : ' Uhr');
    box.querySelector('[data-next-note]').textContent = note;
  }

  fetch('/data/season-2-calendar.json')
    .then(function (response) {
      if (!response.ok) throw new Error('Calendar request failed with status ' + response.status);
      return response.json();
    })
    .then(function (calendar) {
      next = findNext(calendar, viennaNow());
      render();
    })
    .catch(function (error) { console.warn('Next training could not be worked out. Showing the season note instead.', error); });
  document.addEventListener('site-language-change', render);
})();
