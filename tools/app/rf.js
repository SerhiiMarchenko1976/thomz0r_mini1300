'use strict';
(() => {
  const ui = id => $('rf' + id);
  const key = 'mini1300.rf.v1';
  const fields = {
    off: ['rmsI','rmsV','ifI','ifV','peakI','hzI','peakV','hzV'],
    on: ['rawR','rawX','r','x','hw','osl']
  };
  let runs = [], cancelled = false;
  // Courbes : clé, libellé, couleur. Les graphiques utilisent les couleurs de l'appli.
  const series = {
    off: [['rmsI','I · RMS','#2196f3'],['rmsV','V · RMS','#ff9800'],['ifI','I · FI','#00a896'],['ifV','V · FI','#e91e63']],
    on: [['r','R corrigé','#2196f3'],['x','X corrigé','#ff9800'],['rawR','R brut','#00a896'],['rawX','X brut','#e91e63']]
  };
  const legend = (id, items) => {
    ui(id).replaceChildren(...items.map(([, t, c]) => {
      const span = document.createElement('span'), i = document.createElement('i');
      i.style.background = c; span.append(i, t); return span;
    }));
  };
  function frame(ctx, W, H) {
    ctx.clearRect(0, 0, W, H);
    ctx.font = '12px system-ui'; ctx.lineWidth = 1;
  }
  const nice = v => { const e = 10**Math.floor(Math.log10(v || 1)), m = v/e; return (m<=1?1:m<=2?2:m<=5?5:10)*e; };
  // Mesures en cours : chaque point de la campagne, fréquence par fréquence.
  function drawLive(run) {
    const c = ui('Live');
    const width = Math.max(840, 240 + 120 * run.setup.freqs.length);
    if (c.width !== width) c.width = width;
    c.style.minWidth = width > 840 ? width+'px' : '';
    const ctx = c.getContext('2d'), W = c.width, H = c.height;
    frame(ctx, W, H);
    const list = series[run.mode], rows = run.rows, total = run.count * run.setup.freqs.length;
    legend('LiveLegend', list);
    const vals = rows.flatMap(p => list.map(([k]) => p[k]));
    let lo = Math.min(0, ...vals), hi = Math.max(1e-9, ...vals);
    const step = nice((hi - lo) / 4); hi = Math.ceil(hi/step)*step; lo = Math.floor(lo/step)*step;
    const L = 52, R = 10, T = 10, B = 24, x = i => L + (W-L-R) * i / Math.max(1, total-1), y = v => T + (H-T-B) * (hi-v) / (hi-lo || 1);
    ctx.strokeStyle = '#343a48'; ctx.fillStyle = '#aab0be'; ctx.textAlign = 'right';
    for (let v = lo; v <= hi + step/2; v += step) {
      ctx.beginPath(); ctx.moveTo(L, y(v)); ctx.lineTo(W-R, y(v)); ctx.stroke();
      ctx.fillText(+v.toPrecision(3), L-6, y(v)+4);
    }
    ctx.textAlign = 'left';
    run.setup.freqs.forEach((f, n) => {
      const x0 = x(n * run.count);
      if (n) { ctx.strokeStyle = '#6b7385'; ctx.beginPath(); ctx.moveTo(x0, T); ctx.lineTo(x0, H-B); ctx.stroke(); }
      ctx.fillText(f/1e6 + ' MHz', x0 + 4, H-6);
    });
    for (const [k, , col] of list) {
      ctx.strokeStyle = ctx.fillStyle = col; ctx.lineWidth = 2;
      run.setup.freqs.forEach((f, n) => {
        const pts = rows.filter(p => p.f === f);
        ctx.beginPath();
        pts.forEach((p, i) => { const X = x(n*run.count + i), Y = y(p[k]); i ? ctx.lineTo(X, Y) : ctx.moveTo(X, Y); });
        ctx.stroke();
        if (pts.length === 1) ctx.fillRect(x(n*run.count)-2, y(pts[0][k])-2, 4, 4);
      });
    }
  }
  // Comparaison : un petit graphique par grandeur, barres avant / après par fréquence, trait = ± σ.
  function drawCompare(a, b) {
    const c = ui('Chart');
    const width = Math.max(840, 240 + 120 * b.setup.freqs.length * series[b.mode].length);
    if (c.width !== width) c.width = width;
    c.style.minWidth = width > 840 ? width+'px' : '';
    const ctx = c.getContext('2d'), W = c.width, H = c.height;
    c.hidden = false; frame(ctx, W, H);
    const list = series[b.mode], freqs = b.setup.freqs, gap = 16, pw = (W - gap*(list.length-1)) / list.length;
    const stat = (run, f, k) => {
      const v = run.rows.filter(p => p.f === f).map(p => p[k]), m = v.reduce((s,t) => s+t, 0)/v.length;
      return [m, Math.sqrt(v.reduce((s,t) => s+(t-m)**2, 0)/v.length)];
    };
    const items = [['', 'Après' + (a ? '' : ' (campagne)'), '#aab0be']];
    if (a) items.unshift(['', 'Avant (référence)', '#4b5263']);
    legend('ChartLegend', items);
    list.forEach(([k, title, col], n) => {
      const X0 = n * (pw + gap), T = 22, B = 22, L = 40;
      const data = freqs.map(f => [a && stat(a, f, k), stat(b, f, k)]);
      const all = data.flat().filter(Boolean).flatMap(([m, s]) => [m+s, m-s]);
      let lo = Math.min(0, ...all), hi = Math.max(1e-9, ...all);
      const step = nice((hi - lo) / 3); hi = Math.ceil(hi/step)*step; lo = Math.floor(lo/step)*step;
      const y = v => T + (H-T-B) * (hi-v) / (hi-lo || 1);
      ctx.fillStyle = col; ctx.textAlign = 'left'; ctx.font = '600 12px system-ui'; ctx.fillText(title, X0 + L, 14);
      ctx.font = '11px system-ui'; ctx.textAlign = 'right';
      for (let v = lo; v <= hi + step/2; v += step) {
        ctx.strokeStyle = '#343a48'; ctx.beginPath(); ctx.moveTo(X0+L, y(v)); ctx.lineTo(X0+pw, y(v)); ctx.stroke();
        ctx.fillStyle = '#aab0be'; ctx.fillText(+v.toPrecision(3), X0+L-4, y(v)+4);
      }
      const gw = (pw - L) / freqs.length, bw = Math.min(28, gw / 3);
      data.forEach(([pa, pb], i) => {
        const cx = X0 + L + gw * (i + .5);
        ctx.textAlign = 'center'; ctx.fillStyle = '#aab0be'; ctx.fillText(freqs[i]/1e6 + ' MHz', cx, H-6);
        [[pa, '#4b5263', a ? cx - bw*0.55 : cx], [pb, col, a ? cx + bw*0.55 : cx]].forEach(([d, fill, bx]) => {
          if (!d) return;
          const [m, sd] = d, y0 = y(Math.max(lo, 0)), y1 = y(m);
          ctx.fillStyle = fill; ctx.fillRect(bx - bw/2, Math.min(y0, y1), bw, Math.abs(y1 - y0) || 1);
          ctx.strokeStyle = '#eef0f4'; ctx.lineWidth = 1;
          ctx.beginPath(); ctx.moveTo(bx, y(m-sd)); ctx.lineTo(bx, y(m+sd));
          ctx.moveTo(bx-4, y(m-sd)); ctx.lineTo(bx+4, y(m-sd)); ctx.moveTo(bx-4, y(m+sd)); ctx.lineTo(bx+4, y(m+sd)); ctx.stroke();
        });
      });
    });
  }
  const status = text => ui('Status').textContent = text;
  const selected = id => runs.find(r => r.date === ui(id).value);
  const label = r => [r.name, r.mode === 'on' ? 'Z' : 'Bruit',
    new Date(r.date).toLocaleString('fr-FR')].join(' · ');
  function menus(before, after) {
    for (const id of ['A','B']) {
      const menu = ui(id);
      menu.replaceChildren();
      if (id === 'A') menu.add(new Option('Aucune',''));
      for (const r of runs) menu.add(new Option(label(r), r.date));
      const date = id === 'A' ? before : after;
      if (runs.some(r => r.date === date)) menu.value = date;
    }
    render();
  }

  function metrics(mode, rows) {
    const out = {};
    const mean = values => values.reduce((a,b) => a+b, 0) / values.length;
    function stats(k, title) {
      const values = rows.map(r => r[k]), avg = mean(values);
      out[title + ' · moyenne'] = avg;
      out[title + ' · σ'] = Math.sqrt(mean(values.map(v => (v-avg)**2)));
    }
    if (mode === 'on') {
      stats('rawR','R brut (Ω)'); stats('r','R corrigé (Ω)');
      stats('rawX','X brut (Ω)'); stats('x','X corrigé (Ω)');
    } else {
      for (const ch of ['I','V']) {
        stats('rms'+ch, ch+' · RMS AC (points ADC)');
        stats('if'+ch, ch+' · niveau FI');
        const peak = rows.reduce((a,b) => a['peak'+ch] >= b['peak'+ch] ? a : b);
        out[ch+' · pic maximal'] = peak['peak'+ch];
        out[ch+' · fréquence du pic (Hz audio)'] = peak['hz'+ch];
      }
    }
    return out;
  }

  function render() {
    const a = selected('A'), b = selected('B'), box = ui('Results');
    box.replaceChildren();
    ui('Csv').disabled = ui('Delete').disabled = !b;
    ui('Meta').textContent = '';
    ui('Chart').hidden = true; ui('ChartLegend').replaceChildren();
    if (!b) return;
    if (!busy) drawLive(b);
    if (a && JSON.stringify(a.setup) !== JSON.stringify(b.setup)) {
      ui('Meta').textContent = 'Comparaison impossible · vérifier mode, fréquences, gain, appareil et calibration.';
      return;
    }
    const s = b.setup;
    drawCompare(a, b);
    ui('Meta').textContent = s.ip+' · '+s.version+' · '+ (a ? a.count+' → ' : '')+b.count+' points/fréquence · '+
      (b.mode === 'on' ? 'Correction matérielle '+(s.hw?'chargée':'absente')+' · OSL '+(s.osl?s.profile:'invalide ou absent')+' · câble '+s.cable+' cm'
        : 'Atténuation '+s.att+' · niveaux FFT relatifs · Δ dB négatif = baisse');
    const table = document.createElement('table');
    box.append(table);
    const row = cells => {
      const tr = table.insertRow();
      for (const text of cells) tr.insertCell().textContent = text;
    };
    for (const f of s.freqs) {
      const data = run => metrics(run.mode, run.rows.filter(p => p.f === f));
      const current = data(b), prior = a && data(a);
      row([f/1e6+' MHz', ...(a ? ['Avant','Après','Δ après − avant'] : ['Valeur'])]);
      for (const [k,v] of Object.entries(current)) {
        const cells = [k];
        if (a) cells.push(prior[k].toFixed(4));
        cells.push(v.toFixed(4));
        if (a) {
          let diff = (v-prior[k]).toFixed(4);
          let trend = '';
          if (b.mode === 'off' && !k.includes('Hz') && prior[k]>0 && v>0) {
            const db = 20*Math.log10(v/prior[k]);
            diff += ' ('+db.toFixed(2)+' dB)';
            if (Math.abs(db) >= 1) trend = db < 0 ? 'down' : 'up';
          }
          cells.push(diff);
          row(cells);
          if (trend) table.rows[table.rows.length-1].lastChild.className = trend;
          continue;
        }
        row(cells);
      }
    }
  }

  const bands = ui('Band').querySelectorAll('input[type=checkbox]');
  ui('All').onclick = () => bands.forEach(box => box.checked = true);
  ui('None').onclick = () => bands.forEach(box => box.checked = false);

  function frequencies() {
    const values = [...bands].filter(box => box.checked).map(box => box.value);
    const extra = ui('MHz').value.trim();
    // Séparateurs : espace, point-virgule ou « , » suivi d'un espace ; décimales avec point ou virgule (7,05 ou 7.05).
    if (extra) values.push(...extra.split(/\s*;\s*|,\s+|\s+/).filter(Boolean).map(v => v.replace(',', '.')));
    if (values.some(v => !/^\d+(?:\.\d+)?$/.test(v) || +v < 0.1 || +v > 1300))
      throw Error('Fréquence invalide ou hors bande (0,1 à 1300 MHz). Exemple : 7,05 ; 144,3');
    if (!values.length) throw Error('Choisir au moins une fréquence.');
    return [...new Set(values.map(v => Math.round(+v * 1e6)))].sort((a,b) => a-b);
  }
  ui('A').onchange = ui('B').onchange = render;
  ui('Stop').onclick = () => { cancelled = true; };
  function save(list) {
    localStorage.setItem(key, JSON.stringify(list));
    runs = list;
  }
  ui('Start').onclick = async () => {
    if (busy || ws) return status('Arrêter l’audio ou attendre la fin du balayage.');
    const mode = ui('Mode').value, count = +ui('Count').value;
    if (!Number.isInteger(count) || count<2 || count>200)
      return status('Choisir de 2 à 200 points.');
    let freqs;
    try { freqs = frequencies(); }
    catch (e) { return status(e.message); }
    const now = new Date();
    const pad = n => String(n).padStart(2,'0');
    const name = ui('Name').value.trim() ||
      `Campagne ${pad(now.getDate())}/${pad(now.getMonth()+1)} ${pad(now.getHours())}:${pad(now.getMinutes())}`;
    busy = true;
    cancelled = false;
    const controls = document.querySelectorAll('nav button, #rf input, #rf select, #rf button');
    controls.forEach(e => e.disabled = true);
    ui('Stop').disabled = false;
    try {
      status('Vérification du Mini1300…');
      const dev = await api('/api/info');
      if (!dev.main) throw Error('Revenir au menu principal.');
      if (!freqs.every(f => f>=dev.fmin && f<=dev.fmax)) throw Error('Fréquence hors bande.');
      const setup = {mode, freqs, ip:dev.ip, version:dev.version};
      if (mode === 'on') {
        const cal = await api('/api/cal');
        Object.assign(setup,{profile:cal.osl, cable:dev.cable_cm, vf:dev.vf, r0:dev.r0});
      }
      const run = {date:new Date().toISOString(), name, mode, count, setup, rows:[]};
      const total = count * freqs.length;
      ui('Prog').style.width = '0';
      for (const f of freqs) {
        for (let i=1; i<=count; i++) {
          if (cancelled) throw Error('Campagne annulée.');
          status(f/1e6+' MHz · '+i+' / '+count);
          const p = await api('/api/rf?f='+f+'&mode='+mode);
          if (cancelled) throw Error('Campagne annulée.');
          if (p.f!==f || !['div','att',...fields[mode]].every(k => Number.isFinite(p[k])))
            throw Error('Réponse RF invalide. Vérifier le firmware.');
          for (const k of mode==='on' ? ['hw','osl','att'] : ['att']) {
            if (k in setup && setup[k]!==p[k]) throw Error('Réglages modifiés en cours de mesure.');
            setup[k] = p[k];
          }
          const harmonic = 'div'+f;
          if (harmonic in setup && setup[harmonic]!==p.div) throw Error('Harmonique modifiée.');
          setup[harmonic] = p.div;
          $('gmsg').textContent = 'générateur éteint';
          run.rows.push({...p, point:i, utc:new Date().toISOString()});
          ui('Prog').style.width = (100 * run.rows.length / total) + '%';
          drawLive(run);
        }
      }
      const previous = selected('B');
      save([run,...runs]);
      menus(previous && JSON.stringify(previous.setup)===JSON.stringify(setup) ? previous.date : null, run.date);
      status('Campagne enregistrée · '+run.rows.length+' points.');
    } catch (e) {
      status('Non enregistrée · '+e.message);
    } finally {
      busy = false;
      controls.forEach(e => e.disabled = false);
      ui('Stop').disabled = true;
      render();
    }
  };
  ui('Delete').onclick = () => {
    const b = selected('B');
    if (!b || !confirm('Supprimer '+label(b)+' ?')) return;
    try { save(runs.filter(r => r!==b)); menus(); status('Campagne supprimée.'); }
    catch (e) { status(e.message); }
  };
  ui('Csv').onclick = () => {
    const list = [...new Set([selected('A'),selected('B')].filter(Boolean))];
    const keys = ['utc','point','f','div','att',...fields.on,...fields.off];
    const lines = [['campagne','debut_utc','mode','ip','version','profil','cable_cm','vf','r0',...keys].join(',')];
    const quote = value => {
      let text = String(value ?? '');
      if (typeof value === 'string' && /^[\s]*[=+@-]/.test(text)) text = "'"+text;
      return '"'+text.replaceAll('"','""')+'"';
    };
    for (const r of list) {
      const s = r.setup;
      for (const p of r.rows)
        lines.push([r.name,r.date,r.mode,s.ip,s.version,s.profile,s.cable,s.vf,s.r0,...keys.map(k=>p[k])].map(quote).join(','));
    }
    dl('mini1300-rf.csv',lines.join('\r\n')+'\r\n');
  };
  try { runs = JSON.parse(localStorage.getItem(key) || '[]'); menus(); }
  catch (e) { ui('Start').disabled = true; status('Stockage local indisponible · '+e.message); }
})();
