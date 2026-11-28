import unittest, tempfile, datetime as dt, urllib.request, urllib.error, json, threading
from pathlib import Path
from test_collector import event, NOW, open_db, ingest, archive, daily, Invalid, Handler, ThreadingHTTPServer

def stamp(day):return int(dt.datetime.fromisoformat(day+'T00:00:00+00:00').timestamp())

class ArchiveTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.db=open_db(Path(self.tmp.name)/'net.db')
    def tearDown(self):self.db.close();self.tmp.cleanup()
    def seed(self):
        for i in range(55):
            ingest(self.db,event(packet_id=f'{i:064x}',event_id=f'{i+100:064x}',received_utc=NOW-i,text='DV2ABC: test '+str(i)),NOW)
        ingest(self.db,event(packet_id='f'*64,event_id='e'*64,received_utc=stamp('2026-11-01'),text='dV2aBc: month boundary'),NOW)
        ingest(self.db,event(packet_id='e'*64,event_id='f'*64,received_utc=stamp('2026-10-31')+86399,text='DV2XYZ: earlier'),NOW)
        ingest(self.db,event(packet_id='d'*64,event_id='c'*64,received_utc=NOW,text='N2RAC: other'),NOW)
        ingest(self.db,event(packet_id='d'*64,event_id='b'*64,listener='b',received_utc=NOW,text='N2RAC: other'),NOW)
    def test_search_pagination_and_order(self):
        self.seed();a=archive(self.db,'aprsph','#net','day','2026-11-28','dv2abc','oldest',1)
        self.assertEqual((a['messages'],a['station_names'],a['pages'],len(a['recent'])),(55,1,2,50));self.assertEqual(a['recent'][0]['text'],'DV2ABC: test 54')
        b=archive(self.db,'aprsph','#net','day','2026-11-28','DV2ABC','oldest',2);self.assertEqual(len(b['recent']),5);self.assertEqual(b['recent'][-1]['text'],'DV2ABC: test 0')
        c=archive(self.db,'aprsph','#net','day','2026-11-28','DV2ABC','newest',1);self.assertEqual(c['recent'][0]['text'],'DV2ABC: test 0')
        self.assertEqual(len(daily(self.db,'aprsph','#net','2026-11-28')['recent']),50)
    def test_month_and_dedup(self):
        self.seed();a=archive(self.db,'aprsph','#net','month','2026-11')
        self.assertEqual((a['messages'],a['station_names'],a['listeners_heard']),(57,2,2));self.assertEqual([x['day_utc'] for x in a['days']],['2026-11-01','2026-11-28']);self.assertEqual([x['messages'] for x in a['days']],[1,56])
        self.assertEqual(archive(self.db,'aprsph','#net','month','2026-10')['messages'],1)
        self.assertEqual(archive(self.db,'aprsph','#net','month','2026-11','n2rac')['messages'],1)
    def test_literal_and_invalid(self):
        self.seed();self.assertEqual(archive(self.db,'aprsph','#net','month','2026-11','%')['messages'],0)
        for view,period,order,page in [('month','2026-13','newest',1),('all','2026','newest',1),('day','2026-11-28','wrong',1),('day','2026-11-28','oldest',0)]:
            with self.assertRaises(ValueError):archive(self.db,'aprsph','#net',view,period,'',order,page)
        self.assertEqual(archive(self.db,'aprsph','#net','month','2026-12')['messages'],0)
    def test_http_contract(self):
        self.seed();s=ThreadingHTTPServer(('127.0.0.1',0),Handler);s.db=Path(self.tmp.name)/'net.db';s.tokens=[];s.public={('aprsph','#net')};s.default_net='aprsph';s.default_channel='#net';t=threading.Thread(target=s.serve_forever,daemon=True);t.start();url=f'http://127.0.0.1:{s.server_port}'
        try:
            with urllib.request.urlopen(url+'/api/meshcore/net?view=month&month=2026-11&search=DV2ABC') as r:self.assertEqual(json.load(r)['messages'],56)
            with urllib.request.urlopen(urllib.request.Request(url+'/meshcore/net/',method='HEAD')) as r:self.assertEqual((r.status,r.read()),(200,b''))
            with self.assertRaises(urllib.error.HTTPError) as e:urllib.request.urlopen(url+'/api/meshcore/net?view=month&month=2026-11&channel=%23private')
            self.assertEqual(e.exception.code,404)
        finally:s.shutdown();s.server_close();t.join()
