"""NOMAD's real link code against the real, patched Atlas app, in a simulated radio world running 20x fast.
   ATLAS_REPO=/path/to/patched/atlas-control python3 test_link.py ./link_host"""
import json, os, subprocess, sys, threading, time as T, unittest
REPO=os.environ['ATLAS_REPO']; sys.path[:0]=[REPO,REPO+'/tests']; os.chdir(REPO)
import conftest  # noqa
from test_pairing import PairingTestBase, BASE, ENV
from unittest import mock
import nomad_link, device_identity
X=20.0
class Clock:
    def __getattr__(s,k): return getattr(T,k)
    def monotonic(s): return T.monotonic()*X
class World:
    def __init__(s,t):
        s.t=t; s.app=t.app; s.dev=device_identity.device(); s.host=s.dev['hostname']+'.local'; s.hot=(s.host,'k7m2qx9wp'); s.atlas=s.hot; s.ip='10.42.0.1'; s.psk={s.hot[0]:s.hot[1],'HomeNet':'home-pass-1','CabinNet':'cabin-pass-22'}
        s.near=True; s.nomad=None; s.saved=b''; s.log=[]; s.state=None; s.stats={}; s.inbox=[]; s.quit=False; s.rogue=None; s.meshOk=True; s.code=None
    def same(s): return s.near and s.nomad==s.atlas[0]
    def do(s,j):
        o=j['op']
        if o=='ms': return {'v':int(T.monotonic()*X*1000)&0xffffffff}
        if o=='boot': return {'saved':s.saved.hex(),'ssid':s.hot[0],'psk':s.hot[1]}
        if o=='scan': T.sleep(2/X); l=([n for n in s.psk if n!=s.hot[0]]+([s.hot[0]] if s.atlas==s.hot else [])) if s.near else []; return {'n':len(l),**{f's{i}':n for i,n in enumerate(l)}}
        if o=='join':
            T.sleep(3/X); ok=s.near and s.psk.get(j['ssid'])==j['psk'] and (j['ssid']!=s.hot[0] or s.atlas==s.hot); s.nomad=j['ssid'] if ok else None; return {'v':'1' if ok else '0'}
        if o=='linked':
            if s.nomad and (not s.near or (s.nomad==s.hot[0] and s.atlas!=s.hot)): s.nomad=None
            return {'v':'1' if s.nomad else '0'}
        if o=='ssid': return {'v':s.nomad or ''}
        if o=='resolve': return {'v':s.rogue or (s.ip if s.same() and j['host']==s.host else '')}
        if o=='beacon': T.sleep(1/X); return {'v':json.dumps({'app':'atlas-control','id':s.dev['device_id'],'accessUrls':['https://'+s.ip]}).encode().hex() if s.same() else ''}
        if o=='http':
            if s.rogue and j['ip']==s.rogue and s.near and s.nomad: r=(200,json.dumps({'app':'atlas-control','device_id':s.dev['device_id']}).encode()) if not j['pin'] else (0,b''); s.log.append('rogue contacted, token sent: %s'%bool(j['t'])); return {'status':r[0],'body':r[1].hex()}
            if not (s.same() and j['ip']==s.ip): T.sleep(3/X); return {'status':0,'body':''}
            if j['pin'] and j['pin']!=s.dev['tls_spki_sha256']: return {'status':0,'body':''}
            h={'Authorization':'Bearer '+j['t']} if j['t'] else {}; s.app.db._local.conn=getattr(s.app.db._local,'conn',None); c=s.app.app.test_client(use_cookies=False); r=c.open(j['p'],method=j['m'],data=j['b'] or None,content_type='application/json' if j['b'] else None,headers=h,base_url=BASE,environ_base=ENV)
            return {'status':r.status_code,'body':r.get_data().hex()} if s.same() or '/ack' in j['p'] else {'status':0,'body':''}
        if o=='mesh':
            if s.meshOk: s.app.nomad_links.on_mesh('!0000000a',bytes.fromhex(j['d']))
            return {}
        if o=='save': s.saved=bytes.fromhex(j['d']); return {}
        if o=='log': s.log.append(j['d']); print('      NOMAD:',j['d']); return {}
        if o=='code': s.code=j.get('code'); return {}
        if o=='sleep':
            s.state=int(j.get('state',-1)); s.stats=j; T.sleep(min(int(j['ms']),60000)/1000/X); return {'quit':'1' if s.quit else '0'}
    def serve(s,p):
        for line in p.stdout:
            r=s.do(json.loads(line)) or {}
            if s.inbox: m=s.inbox.pop(0); r.update(mesh=m.hex(),**{'from':0xA71A5})
            p.stdin.write((json.dumps(r)+'\n').encode()); p.stdin.flush()
    def boot(s): s.quit=False; s.p=subprocess.Popen([EXE],stdin=subprocess.PIPE,stdout=subprocess.PIPE); s.th=threading.Thread(target=s.serve,args=(s.p,),daemon=True); s.th.start()
    def stop(s): s.p.kill(); s.th.join(5)
    def until(s,f,sec):
        t0=T.monotonic(); 
        while T.monotonic()-t0<sec/X:
            if f(): return (T.monotonic()-t0)*X
            T.sleep(.01)
        return None
    online=lambda s: s.state==3 and s.same()
class LinkTest(PairingTestBase):
    def test_everything(self):
        w=World(self); A=self.app; owner=A.app.test_client(); tok=self.post('/api/pair/claim',json={'setup_code':self.setup_code,'name':'Phone','kind':'android'}).get_json()['token']; H={'Authorization':'Bearer '+tok}
        O=lambda m,p,**k: owner.open(p,method=m,headers=H,base_url=BASE,environ_base=ENV,**k); clk=Clock()
        class M:                                       # Atlas's radio
            def send_private(s,n,d): w.inbox.append(bytes(d))
            def node_id_str(s): return '!000a71a5'
        def perform(ssid,password='',**k):
            T.sleep(8/X)
            if w.psk.get(ssid)!=password: A._nomad_announce(*w.hot,hotspot=True,ip='10.42.0.1',wait=0); w.atlas,w.ip=w.hot,'10.42.0.1'; return {'ok':False,'error':'bad password','hotspotRestored':True}
            w.atlas=(ssid,password); w.ip={'HomeNet':'192.168.1.20','CabinNet':'192.168.50.7'}[ssid]; return {'ok':True}
        ps=[mock.patch.object(A,'time',clk),mock.patch.object(nomad_link,'time',clk),mock.patch.object(A.atlas_blocking,'sleep',lambda s:T.sleep(s/X)),mock.patch.object(A,'mesh',M()),mock.patch.object(A,'_perform_wifi_connect',perform),mock.patch.object(A,'_current_hotspot_state',lambda *a,**k:{'active':w.atlas==w.hot}),mock.patch.object(A.limiter,'enabled',False)]
        for p in ps: p.start(); self.addCleanup(p.stop)
        say=lambda t,s: print(f'  [{"ok" if s is not None else "FAIL"}] {t}'+(f' ({s:.0f} s)' if s else '')) or self.assertIsNotNone(s,t)
        A.nomad_links.announce(*w.hot,hotspot=True,ip='10.42.0.1',wait=0); w.boot(); say('joins the hotspot and shows a code',w.until(lambda:w.code,60)); reqs=O('GET','/api/pair/requests').get_json(); reqs=reqs if isinstance(reqs,list) else reqs['requests']; self.assertEqual(reqs[0]['match_code'],w.code); rid=reqs[0].get('id') or reqs[0]['request_id']; O('POST',f'/api/pair/request/{rid}/approve'); say('owner approves the same code, NOMAD goes online',w.until(w.online,60))
        cid=[c for c in O('GET','/api/pair/clients').get_json() if c['kind']=='nomad'][0]['id']; self.assertTrue(O('PUT',f'/api/nomad/{cid}/share',json={'share_wifi':True}).get_json()['ok']); T.sleep(2/X)
        move=lambda n,pw: O('POST','/api/wifi/connect',json={'ssid':n,'password':pw,'background':True})
        move('HomeNet','home-pass-1'); w.until(lambda:w.atlas[0]=='HomeNet',60); say('Atlas moves to HomeNet: NOMAD follows over Wi-Fi',w.until(w.online,180)); self.assertEqual(int(w.stats['handoffs']),1)
        w.ip='192.168.1.77'; say('Atlas gets a new address: found again by .local name',w.until(lambda:w.online() and b'192.168.1.77' in w.saved,300))
        w.stop(); w.nomad=None; w.state=None; w.boot(); say('NOMAD restarts: back online by itself',w.until(w.online,180))
        w.near=False; w.until(lambda:w.state==2,200); move('CabinNet','cabin-pass-22'); w.until(lambda:w.atlas[0]=='CabinNet',60); T.sleep(120/X); say('out of Wi-Fi range while Atlas moves: told over the mesh',w.until(lambda:int(w.stats.get('rescues',0))>=1,1500)); w.near=True; say('back in range: joins CabinNet, never typed in',w.until(w.online,300))
        w.rogue='192.168.50.66'; w.ip='192.168.50.8'; say('an impostor with the same name is refused, the real Atlas is found',w.until(lambda:w.online() and b'192.168.50.8' in w.saved,300)); w.rogue=None; self.assertFalse(any('token sent: True' in l for l in w.log))
        w.atlas=w.hot; w.ip='10.42.0.1'; A._nomad_announce(*w.hot,hotspot=True,ip='10.42.0.1',wait=0); say('Atlas falls back to its own hotspot: NOMAD follows',w.until(w.online,300))
        T.sleep(3/X); move('HomeNet','WRONG'); T.sleep(12/X); say('a failed switch: both end up on the hotspot again',w.until(w.online,400))
        O('DELETE',f'/api/pair/clients/{cid}'); say('removed by the owner: NOMAD unpairs and forgets the networks',w.until(lambda:w.state==0 and b'cabin-pass' not in w.saved,300)); w.stop()
if __name__=='__main__': EXE=os.path.abspath(sys.argv.pop(1)) if False else sys.argv.pop(1); unittest.main(argv=[sys.argv[0]])
