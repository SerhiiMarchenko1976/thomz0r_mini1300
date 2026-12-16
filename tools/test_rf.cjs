// Run from the repository root with playwright-core and Chrome installed.
const {chromium} = require('playwright-core');
const {spawn} = require('node:child_process');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {once} = require('node:events');

const mock = String.raw`
import sys, threading, json, urllib.parse
sys.path.insert(0,'tools')
import mini1300_app as app
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
class Mock(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_GET(self):
        path,_,query = self.path.partition('?')
        q = dict(urllib.parse.parse_qsl(query))
        f = int(q.get('f',0))
        data = {
          '/api/info':dict(main=True, version='2.9',ip='localhost',fmin=100000,fmax=1300000000,r0=50,cable_cm=0,vf=66,nscans=1),
          '/api/cal':dict(osl='A'),
          '/api/measure':dict(f=f,r=50,x=1,r0=50),
          '/api/sweep':dict(f=[1000000,2000000],r=[50,51],x=[1,2],r0=50)
        }.get(path)
        if path=='/api/rf' and 100000<=f<=1300000000:
            data=dict(f=f,att=0,div=3 if f==450000000 else 5)
            if q['mode']=='off':
                self.server.i+=1
                level=(10 if self.server.i<=4 else 5)
                data.update(rmsI=level,rmsV=2,peakI=4,peakV=3,hzI=750,hzV=1500,ifI=2,ifV=1)
            elif q['mode']=='on':
                self.server.i+=1
                data.update(rawR=49,rawX=-2,r=49+2*(self.server.i%2),x=0,hw=1,osl=1)
        self.send_response(503 if path=='/api/measure' and f==15000000 else 200 if data else 400)
        self.end_headers()
        self.wfile.write(json.dumps(data or dict(error='invalid')).encode())
device=ThreadingHTTPServer(('127.0.0.1',0),Mock)
device.i=0
threading.Thread(target=device.serve_forever,daemon=True).start()
app.appareil='127.0.0.1:%d'%device.server_port
app.telecharger_version=lambda: dict(tag_name='v2.10',html_url='https://example.org/release')
app.usb_mini.ports=lambda: [dict(port='/dev/ttyACM0', label='Mini1300 test')]
app.usb_mini.requete=lambda port,path,q: (200,dict(main=True,version='AA-600 401')) if path=='/api/info' else (501,dict(error=app.usb_mini.RESEAU))
relay=ThreadingHTTPServer(('127.0.0.1',0),app.Relais)
host='127.0.0.1:%d'%relay.server_port
app.hotes_autorises.add(host)
print('http://'+host,flush=True)
relay.serve_forever()
`;

(async()=>{
  const server = spawn('python3',['-B','-c',mock],{stdio:['ignore','pipe','inherit']});
  let browser;
  try {
    const [url] = await Promise.race([
      once(server.stdout,'data'),
      once(server,'exit').then(([code])=>{throw new Error('Démarrage du simulateur impossible (code '+code+')')})
    ]);
    browser = await chromium.launch({channel:'chrome',headless:true});
    const p = await browser.newPage({acceptDownloads:true});
    p.setDefaultTimeout(5000);
    const errors=[];
    p.on('pageerror', e=>errors.push(e.message));
    await p.goto(url.toString().trim());
    const tab = id=>p.click('[data-s="'+id+'"]');
    for(const id of ['sweep','meas','screen','audio','cfg','rf']){
      await tab(id);
      const button=p.locator('#'+id+' .qm'), help=p.locator('#'+id+' .help');
      assert.equal(await help.isVisible(),false,id);
      await button.click();
      assert.equal(await help.isVisible(),true,id);
      await button.click();
      assert.equal(await help.isVisible(),false,id);
      assert(await p.locator('#'+id+' [role=status]').count()>0,id);
    }
    assert.deepEqual(await p.locator('input,select,button').evaluateAll(nodes=>nodes.filter(n=>!n.title).map(n=>n.id)),[]);
    await tab('sweep');
    await p.click('#go');
    await p.waitForFunction(()=>document.querySelector('#smsg').textContent.includes('points en'));
    await tab('meas');
    await p.click('#mgo');
    await p.waitForSelector('#mres .kv');
    await p.waitForSelector('#mTrace');
    await p.click('#mgo');
    await p.waitForSelector('#mgo:enabled');
    assert.match(await p.innerText('#mTime'),/2 \/ 60/);
    await p.fill('#mf','15');
    await p.click('#mgo');
    await p.waitForSelector('#mgo:enabled');
    assert.match(await p.innerText('#mmsg'),/menu principal/);
    await p.fill('#mf','14');
    await p.click('#mgo');
    await p.waitForSelector('#mgo:enabled');
    assert.match(await p.innerText('#mTime'),/1 \/ 60/);
    await tab('rf');
    await p.fill('#rfCount','2');
    async function run(name) {
      await p.fill('#rfName',name);
      await p.click('#rfStart');
      await p.waitForSelector('#rfStart:enabled');
      return p.innerText('#rfStatus');
    }
    assert.match(await run('Avant'),/4 points/);
    assert.match(await run('Après, "B"'),/4 points/);
    const comparison = await p.innerText('#rfResults');
    for (const t of ['433.5 MHz','868 MHz','-6.02 dB','750.0000']) assert(comparison.includes(t),t);
    const download = p.waitForEvent('download');
    await p.click('#rfCsv');
    const csv=fs.readFileSync(await (await download).path(),'utf8');
    assert.equal(csv.trim().split('\n').length,9);
    assert(csv.includes('"Après, ""B"""'));
    await p.selectOption('#rfMode','on');
    assert.match(await run('Z'),/4 points/);
    assert.match(await p.innerText('#rfResults'),/R corrigé \(Ω\) · σ\s+1\.0000/);
    await p.selectOption('#rfA',{index:2});
    assert.match(await p.innerText('#rfMeta'),/impossible/);
    await p.click('#rfAll');
    assert.equal(await p.locator('#rfBand :checked').count(),12);
    await p.click('#rfNone');
    assert.match(await run(''),/au moins une fréquence/);
    for (const bad of ['2000','0.09','145,abc','145,,868']) {
      await p.fill('#rfMHz',bad);
      assert.match(await run(''),/hors bande/);
    }
    await p.check('#rfBand [value="145"]');
    await p.check('#rfBand [value="435"]');
    await p.fill('#rfMHz','1300 ; 144,3 0.1, 145');
    await p.fill('#rfCount','1');
    assert.match(await run(''),/2 à 200/);
    await p.fill('#rfCount','2');
    assert.match(await run(''),/10 points/);
    assert.match(await p.innerText('#rfB option:checked'),/^Campagne \d{2}\/\d{2} \d{2}:\d{2}/);
    assert.deepEqual(await p.evaluate(()=>JSON.parse(localStorage['mini1300.rf.v1'])[0].setup.freqs),
      [100000,144300000,145000000,435000000,1300000000]);
    await p.fill('#rfCount','200');
    await p.click('#rfStart');
    await p.click('#rfStop');
    await p.waitForSelector('#rfStart:enabled');
    assert.match(await p.innerText('#rfStatus'),/annulée/);
    await p.evaluate(()=>{
      const freqs = [450000000,868000000];
      const setup = {mode:'off',freqs,ip:'localhost',version:'test',att:0,div450000000:3,div868000000:5};
      const rows = freqs.flatMap(f=>[1,2].map(point=>({f,point,att:0,div:setup['div'+f],
        rmsI:9,rmsV:2,peakI:4,peakV:3,hzI:750,hzV:1500,ifI:2,ifV:1})));
      const runs = JSON.parse(localStorage['mini1300.rf.v1']);
      runs.unshift({name:'Archive',date:'2025-01-01T12:00:00Z',mode:'off',count:2,setup,rows});
      localStorage['mini1300.rf.v1'] = JSON.stringify(runs);
    });
    await p.reload();
    await tab('rf');
    assert.equal(await p.locator('#rfB option').count(),5);
    const archive = await p.innerText('#rfResults');
    for (const t of ['450 MHz','868 MHz','9.0000']) assert(archive.includes(t),t);
    await p.waitForFunction(()=>document.querySelector('#linkStatus').textContent.includes('Connecté par réseau'));
    await p.waitForSelector('#release:visible');
    assert.equal(await p.innerText('#release'),'Nouvelle version 2.10 disponible');
    assert.equal(await p.getAttribute('#release','target'),'_blank');
    const disconnect=async()=>{
      await p.getByRole('button',{name:'Se déconnecter',exact:true}).click();
      await p.waitForSelector('#offline:visible');
      assert.equal(await p.innerText('#state'),'déconnecté');
      assert.equal(await p.locator('#dot').evaluate(e=>getComputedStyle(e).backgroundColor),'rgb(136, 136, 136)');
      for(const id of ['go','mgo','rfStart','aon','cset'])assert(await p.isDisabled('#'+id),id);
    };
    await disconnect();
    await p.reload();
    await p.waitForSelector('#offline:visible');
    await p.selectOption('#mode','usb');
    await p.waitForSelector('#port option[value="/dev/ttyACM0"]',{state:'attached'});
    await p.click('#connect');
    await p.waitForFunction(()=>document.querySelector('#linkStatus').textContent.includes('Connecté par USB'));
    await p.reload();
    await p.waitForFunction(()=>document.querySelector('#ver').textContent==='Version inconnue par USB');
    await p.waitForSelector('#release:visible');
    assert.equal(await p.innerText('#release'),'Dernière version publiée 2.10');
    assert.equal(await p.inputValue('#mode'),'usb');
    for(const id of ['rf','screen','audio','cfg']){
      await tab(id);
      assert.equal(await p.innerText('#'+id+' .notice'),'Disponible seulement par le réseau');
      assert.equal(await p.locator('#'+id+' button:enabled').count(),0);
    }
    await disconnect();
    await p.selectOption('#mode','net');
    await p.route('**/api/info',route=>route.fulfill({json:{main:true,version:'2.10',ip:'localhost'}}));
    await p.fill('#host','localhost');
    await p.click('#connect');
    await p.waitForSelector('#cfg .notice',{state:'hidden'});
    await p.waitForFunction(()=>document.querySelector('#update').textContent==='Firmware à jour');
    assert(await p.locator('#cfg .qm').isEnabled());
    assert(await p.isEnabled('#go'));
    assert.deepEqual(errors,[]);
    console.log('OK · aides, bulles, historique, 503, relais, balayage, mesure, RF multi-fréquences, nom automatique, comparaison, CSV, erreurs, annulation, archive 450/868');
  } finally {server.kill(); if(browser) await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
