import datetime as dt,sys,tempfile,unittest,threading,urllib.request,urllib.error,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'server'))
from collector import *
from collector import Handler
NOW=int(dt.datetime(2026,11,28,12,tzinfo=dt.timezone.utc).timestamp())
def event(**kw):
    return dict({'version':1,'net':'aprsph','channel':'#net','listener':'a','packet_id':'a'*64,'event_id':'b'*64,'received_utc':NOW,'sent_utc':NOW-10,'hops':2,'hash_bytes':2,'path':'aabbccdd','snr_q4':-9,'rssi_dbm':-97,'text':'DV2XXX: Hello'},**kw)
class Tests(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory();self.db=open_db(Path(self.tmp.name)/'test.db')
    def tearDown(self):self.db.close();self.tmp.cleanup()
    def test_dedup(self):
        self.assertEqual(ingest(self.db,event(),NOW),'accepted');self.assertEqual(ingest(self.db,event(),NOW),'duplicate')
        self.assertEqual(ingest(self.db,event(listener='b',event_id='c'*64,path='01020304',snr_q4=12),NOW),'accepted')
        d=daily(self.db,'aprsph','#net','2026-11-28');self.assertEqual((d['messages'],d['station_names'],d['listeners_heard'],len(d['recent'][0]['receptions'])),(1,1,2,2))
    def test_rollover(self):
        midnight=NOW-43200
        ingest(self.db,event(received_utc=midnight-1,sent_utc=midnight-20),NOW)
        ingest(self.db,event(packet_id='d'*64,event_id='e'*64,received_utc=midnight,text='dv2xxx: Hello again'),NOW)
        ingest(self.db,event(packet_id='f'*64,event_id='1'*64,received_utc=NOW,text='DV2XXX: Hi'),NOW)
        self.assertEqual(daily(self.db,'aprsph','#net','2026-11-27')['messages'],1)
        d=daily(self.db,'aprsph','#net','2026-11-28');self.assertEqual((d['messages'],d['station_names']),(2,1))
    def test_bad_path_and_event_collision(self):
        with self.assertRaises(Invalid):ingest(self.db,event(path='abcd'),NOW)
        ingest(self.db,event(),NOW)
        with self.assertRaises(Conflict):ingest(self.db,event(text='Changed'),NOW)
        with self.assertRaises(Conflict):ingest(self.db,event(event_id='d'*64,text='Changed'),NOW)
    def test_fallback(self):
        ingest(self.db,event(received_utc=0,sent_utc=0,text='No prefix'),NOW)
        d=daily(self.db,'aprsph','#net','2026-11-28');self.assertEqual(d['station_names'],0);self.assertEqual(d['recent'][0]['receptions'][0]['clock_source'],'server_fallback')
    def test_auth_scope(self):
        token={'net':'aprsph','channel':'#net','listener':'a','token':'abc'}
        self.assertTrue(auth([token],event(),'Bearer abc'));self.assertFalse(auth([token],event(channel='#private'),'Bearer abc'));self.assertFalse(auth([token],event(listener='b'),'Bearer abc'))
    def test_http(self):
        s=ThreadingHTTPServer(('127.0.0.1',0),Handler);s.db=Path(self.tmp.name)/'web.db';s.tokens=[{'net':'aprsph','channel':'#net','listener':'a','token':'abc'}];s.public={('aprsph','#net')};s.default_net='aprsph';s.default_channel='#net';t=threading.Thread(target=s.serve_forever,daemon=True);t.start()
        try:
            url='http://127.0.0.1:'+str(s.server_port)
            def post(token):return urllib.request.urlopen(urllib.request.Request(url+'/api/meshcore/ingest',data=json.dumps(event(received_utc=0)).encode(),headers={'Authorization':'Bearer '+token,'Content-Type':'application/json'}))
            with self.assertRaises(urllib.error.HTTPError) as e:post('wrong')
            self.assertEqual(e.exception.code,403)
            with post('abc') as r:self.assertEqual(json.load(r)['status'],'accepted')
            with post('abc') as r:self.assertEqual(json.load(r)['status'],'duplicate')
            with urllib.request.urlopen(url+'/api/meshcore/net') as r:self.assertEqual(json.load(r)['messages'],1)
            with urllib.request.urlopen(url+'/meshcore/net/') as r:self.assertIn(b'APRSPH MESH Net',r.read())
        finally:s.shutdown();s.server_close();t.join()
if __name__=='__main__':unittest.main()
