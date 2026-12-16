'use strict';
(() => {
  const ui = id => $('rf' + id);
  const key = 'mini1300.rf.v1';
  const fields = {
    off: ['rmsI','rmsV','ifI','ifV','peakI','hzI','peakV','hzV'],
    on: ['rawR','rawX','r','x','hw','osl']
  };
  let runs = [], cancelled = false;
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
    if (!b) return;
    if (a && JSON.stringify(a.setup) !== JSON.stringify(b.setup)) {
      ui('Meta').textContent = 'Comparaison impossible · vérifier mode, fréquences, gain, appareil et calibration.';
      return;
    }
    const s = b.setup;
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
          if (b.mode === 'off' && !k.includes('Hz') && prior[k]>0 && v>0)
            diff += ' ('+(20*Math.log10(v/prior[k])).toFixed(2)+' dB)';
          cells.push(diff);
        }
        row(cells);
      }
    }
  }

  ui('Band').onchange = () => ui('MHz').hidden = ui('Band').value !== 'custom';
  ui('A').onchange = ui('B').onchange = render;
  ui('Stop').onclick = () => { cancelled = true; };
  function save(list) {
    localStorage.setItem(key, JSON.stringify(list));
    runs = list;
  }
  ui('Start').onclick = async () => {
    if (busy || ws) return status('Arrêter l’audio ou attendre la fin du balayage.');
    const mode = ui('Mode').value, count = +ui('Count').value;
    const name = ui('Name').value.trim();
    const freqs = (ui('Band').value === 'custom' ? ui('MHz').value : ui('Band').value)
      .split(',').map(x => Math.round(Number(x)*1e6));
    if (!name || !Number.isInteger(count) || count<2 || count>200)
      return status('Donner un nom et choisir de 2 à 200 points.');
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
