#!/usr/bin/env python3
"""MeshBot Net Gateway reference collector; Python 3 standard library only."""
import datetime as dt, hashlib, hmac, json, os, re, sqlite3, time
from contextlib import closing
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit, parse_qs
HEX=re.compile(r'^[0-9a-f]{64}$'); NAME=re.compile(r'^[A-Za-z0-9_-]{1,48}$'); CH=re.compile(r'^#[A-Za-z0-9_-]{1,31}$')
FIELDS={'version','net','channel','listener','packet_id','event_id','received_utc','sent_utc','hops','hash_bytes','path','snr_q4','rssi_dbm','text'}
SCHEMA='''CREATE TABLE IF NOT EXISTS messages(net TEXT NOT NULL, channel TEXT NOT NULL, packet_id TEXT NOT NULL, first_utc INTEGER NOT NULL, sent_utc INTEGER, station TEXT, station_key TEXT, text TEXT NOT NULL, PRIMARY KEY(net,channel,packet_id));
CREATE TABLE IF NOT EXISTS receptions(net TEXT NOT NULL, channel TEXT NOT NULL, listener TEXT NOT NULL, event_id TEXT NOT NULL, packet_id TEXT NOT NULL, received_utc INTEGER NOT NULL, clock_source TEXT NOT NULL, ingested_utc INTEGER NOT NULL, hops INTEGER NOT NULL, hash_bytes INTEGER NOT NULL, path TEXT NOT NULL, snr_q4 INTEGER NOT NULL,rssi_dbm INTEGER NOT NULL, fingerprint TEXT NOT NULL, PRIMARY KEY(net,channel,listener,event_id), FOREIGN KEY(net,channel,packet_id) REFERENCES messages(net,channel,packet_id));
CREATE INDEX IF NOT EXISTS messages_day ON messages(net,channel,first_utc); CREATE INDEX IF NOT EXISTS receptions_msg ON receptions(net,channel,packet_id);'''
class Invalid(ValueError): pass
class Conflict(ValueError): pass

def open_db(path):
    db=sqlite3.connect(path,timeout=10); db.row_factory=sqlite3.Row; db.execute('PRAGMA foreign_keys=ON');db.execute('PRAGMA journal_mode=WAL');db.executescript(SCHEMA);return db

def validate(x):
    if not isinstance(x,dict) or set(x)!=FIELDS: raise Invalid('wrong record fields')
    def integer(k,lo,hi):
        if type(x[k]) is not int or not lo<=x[k]<=hi: raise Invalid(k)
    def match(k,pattern):
        if not isinstance(x[k],str) or not pattern.fullmatch(x[k]):raise Invalid(k)
    integer('version',1,1);match('net',NAME);match('listener',NAME);match('channel',CH);match('packet_id',HEX);match('event_id',HEX)
    integer('received_utc',0,4294967295);integer('sent_utc',0,4294967295);integer('hops',0,63);integer('hash_bytes',1,3);integer('snr_q4',-128,127);integer('rssi_dbm',-200,0)
    if not isinstance(x['path'],str) or len(x['path'])!=2*x['hops']*x['hash_bytes'] or not re.fullmatch('[0-9a-f]*',x['path']):raise Invalid('path')
    if not isinstance(x['text'],str) or not 0<len(x['text'].encode('utf-8'))<=255 or '\x00' in x['text']:raise Invalid('text')
    return x

def auth(tokens,x,header):
    if not header.startswith('Bearer '):return False
    for t in tokens:
        if (t['net'],t['channel'],t['listener'])==(x['net'],x['channel'],x['listener']) and hmac.compare_digest(t['token'].encode(),header[7:].encode()):return True
    return False

def ingest(db,x,now=None):
    validate(x);now=int(time.time()) if now is None else now
    source='listener' if 1577836800<=x['received_utc']<=now+300 else 'server_fallback';received=x['received_utc'] if source=='listener' else now
    sent=x['sent_utc'] if 1577836800<=x['sent_utc']<=now+300 else None
    name,sep,_=x['text'].partition(': ');name=name.strip() if sep and 0<len(name.strip())<=32 else None
    station_key=name.casefold() if name else None
    fingerprint=hashlib.sha256(json.dumps(x,sort_keys=True,ensure_ascii=False,separators=(',',':')).encode()).hexdigest()
    ident=(x['net'],x['channel'],x['listener'],x['event_id']);msg=(x['net'],x['channel'],x['packet_id'])
    with db:
        db.execute('BEGIN IMMEDIATE')
        old=db.execute('SELECT fingerprint FROM receptions WHERE net=? AND channel=? AND listener=? AND event_id=?',ident).fetchone()
        if old:
            if old['fingerprint']!=fingerprint:raise Conflict('event id reused')
            return 'duplicate'
        oldmsg=db.execute('SELECT text FROM messages WHERE net=? AND channel=? AND packet_id=?',msg).fetchone()
        if oldmsg and oldmsg['text']!=x['text']:raise Conflict('packet id collision')
        db.execute('INSERT INTO messages VALUES(?,?,?,?,?,?,?,?) ON CONFLICT(net,channel,packet_id) DO UPDATE SET first_utc=min(first_utc,excluded.first_utc)',(*msg,received,sent,name,station_key,x['text']))
        db.execute('INSERT INTO receptions VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)',(*ident,x['packet_id'],received,source,now,x['hops'],x['hash_bytes'],x['path'],x['snr_q4'],x['rssi_dbm'],fingerprint))
    return 'accepted'

def daily(db,net,channel,day):
    start=int(dt.datetime.combine(dt.date.fromisoformat(day),dt.time(),tzinfo=dt.timezone.utc).timestamp());end=start+86400
    scope=(net,channel,start,end)
    stats=db.execute('SELECT count(*) AS messages,count(DISTINCT station_key) AS station_names FROM messages WHERE net=? AND channel=? AND first_utc>=? AND first_utc<?',scope).fetchone()
    stations=[dict(r) for r in db.execute('SELECT station_key,min(station) AS station,min(first_utc) AS first_utc,max(first_utc) AS last_utc,count(*) AS messages FROM messages WHERE net=? AND channel=? AND first_utc>=? AND first_utc<? AND station_key IS NOT NULL GROUP BY station_key ORDER BY first_utc',scope)]
    msgs=[]
    for row in db.execute('SELECT * FROM messages WHERE net=? AND channel=? AND first_utc>=? AND first_utc<? ORDER BY first_utc DESC LIMIT 50',scope):
        m=dict(row);m.pop('station_key');m['receptions']=[dict(r) for r in db.execute('SELECT listener,received_utc,clock_source,hops,hash_bytes,path,snr_q4,rssi_dbm FROM receptions WHERE net=? AND channel=? AND packet_id=? ORDER BY received_utc LIMIT 20',(net,channel,m['packet_id']))];msgs.append(m)
    listeners=db.execute('SELECT count(DISTINCT listener) FROM receptions WHERE net=? AND channel=? AND received_utc>=? AND received_utc<?',scope).fetchone()[0]
    return {'net':net,'channel':channel,'day_utc':day,'starts_utc':start,'ends_utc':end,**dict(stats),'listeners_heard':listeners,'stations':stations,'recent':msgs}

def archive(db,net,channel,view,period,search='',order='newest',page=1):
    """Bounded historical queries. Legacy daily() remains unchanged."""
    if view not in ('day','month') or order not in ('newest','oldest') or not 1<=page<=100000:
        raise Invalid('archive parameters')
    if len(search)>80 or '\x00' in search:raise Invalid('search')
    if view=='day':
        if not re.fullmatch(r'\d{4}-\d{2}-\d{2}',period):raise Invalid('date')
        first=dt.date.fromisoformat(period);last=first+dt.timedelta(days=1)
    else:
        if not re.fullmatch(r'\d{4}-\d{2}',period):raise Invalid('month')
        first=dt.date.fromisoformat(period+'-01')
        last=dt.date(first.year+(first.month==12),first.month%12+1,1)
    if not 1970<=first.year<=2106:raise Invalid('date range')
    epoch=lambda d:int(dt.datetime.combine(d,dt.time(),tzinfo=dt.timezone.utc).timestamp())
    start,end=epoch(first),epoch(last)
    where='net=? AND channel=? AND first_utc>=? AND first_utc<?'
    args=(net,channel,start,end)
    # Literal substring match on the displayed station name. No SQL wildcards.
    if search.strip():
        where+=' AND instr(station_key,?)>0';args+=(search.strip().casefold(),)
    stats=dict(db.execute('SELECT count(*) AS messages,count(DISTINCT station_key) AS station_names FROM messages WHERE '+where,args).fetchone())
    listeners=db.execute('SELECT count(DISTINCT r.listener) FROM receptions r JOIN (SELECT net,channel,packet_id FROM messages WHERE '+where+') m USING(net,channel,packet_id)',args).fetchone()[0]
    stations=[dict(r) for r in db.execute('SELECT station_key,min(station) AS station,min(first_utc) AS first_utc,max(first_utc) AS last_utc,count(*) AS messages FROM messages WHERE '+where+' AND station_key IS NOT NULL GROUP BY station_key ORDER BY station_key LIMIT 200',args)]
    days=[dict(r) for r in db.execute("SELECT date(first_utc,'unixepoch') AS day_utc,count(*) AS messages,count(DISTINCT station_key) AS station_names FROM messages WHERE "+where+' GROUP BY day_utc ORDER BY day_utc',args)] if view=='month' else []
    direction='DESC' if order=='newest' else 'ASC';size=50;pages=max(1,(stats['messages']+size-1)//size);page=min(page,pages)
    recent=[]
    for row in db.execute('SELECT * FROM messages WHERE '+where+' ORDER BY first_utc '+direction+', packet_id '+direction+' LIMIT ? OFFSET ?',(*args,size,(page-1)*size)):
        m=dict(row);m.pop('station_key');m['receptions']=[dict(r) for r in db.execute('SELECT listener,received_utc,clock_source,hops,hash_bytes,path,snr_q4,rssi_dbm FROM receptions WHERE net=? AND channel=? AND packet_id=? ORDER BY received_utc,listener,event_id LIMIT 20',(net,channel,m['packet_id']))];recent.append(m)
    return dict(net=net,channel=channel,view=view,period=period,starts_utc=start,ends_utc=end,search=search,order=order,page=page,pages=pages,page_size=size,**stats,listeners_heard=listeners,stations=stations,stations_truncated=stats['station_names']>len(stations),days=days,recent=recent)

class Handler(BaseHTTPRequestHandler):
    def reply(self,code,payload):
        body=json.dumps(payload,ensure_ascii=False,separators=(',',':')).encode();self.send_response(code);self.send_header('Content-Type','application/json; charset=utf-8');self.send_header('Content-Length',str(len(body)));self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff');self.end_headers();
        if self.command!='HEAD':self.wfile.write(body)
    def do_POST(self):
        if urlsplit(self.path).path!='/api/meshcore/ingest':return self.reply(404,{'error':'not found'})
        try:
            n=int(self.headers.get('Content-Length','0'))
            if not 0<n<=4096:raise Invalid('body length')
            self.connection.settimeout(10)
            x=validate(json.loads(self.rfile.read(n)))
            if not auth(self.server.tokens,x,self.headers.get('Authorization','')):return self.reply(403,{'error':'not authorized'})
            with closing(open_db(self.server.db)) as db: result=ingest(db,x)
            return self.reply(200,{'status':result,'event_id':x['event_id']})
        except (ValueError,AssertionError,UnicodeError,TimeoutError) as e:return self.reply(409 if isinstance(e,Conflict) else 400,{'error':'invalid record or conflict'})
        except sqlite3.Error:return self.reply(503,{'error':'storage temporarily unavailable'})
    def do_HEAD(self):
        self.do_GET()
    def do_GET(self):
        u=urlsplit(self.path)
        if u.path in ('/meshcore/net','/meshcore/net/'):
            data=(Path(__file__).parent/'index.html').read_bytes();self.send_response(200);self.send_header('Content-Type','text/html; charset=utf-8');self.send_header('Content-Length',str(len(data)));self.send_header('X-Content-Type-Options','nosniff');self.send_header('Cache-Control','no-store');self.end_headers();
            if self.command!='HEAD':self.wfile.write(data)
            return
        if u.path!='/api/meshcore/net':return self.reply(404,{'error':'not found'})
        q=parse_qs(u.query);net=q.get('net',[self.server.default_net])[0];channel=q.get('channel',[self.server.default_channel])[0];day=q.get('day',[dt.datetime.now(dt.timezone.utc).date().isoformat()])[0]
        if (net,channel) not in self.server.public:return self.reply(404,{'error':'net not found'})
        try:
            with closing(open_db(self.server.db)) as db:
                if 'view' not in q:return self.reply(200,daily(db,net,channel,day))
                view=q['view'][0];period=day if view=='day' else q.get('month',[day[:7]])[0]
                db.execute('BEGIN')
                return self.reply(200,archive(db,net,channel,view,period,q.get('search',[''])[0],q.get('order',['newest'])[0],int(q.get('page',['1'])[0])))
        except (ValueError,OverflowError):return self.reply(400,{'error':'invalid date'})
        except sqlite3.Error:return self.reply(503,{'error':'storage temporarily unavailable'})

if __name__=='__main__':
    cfg=json.loads(Path(os.environ['MESHNET_CONFIG']).read_text());tokens=cfg['tokens'];public={(p['net'],p['channel']) for p in cfg['public_nets']};assert public and tokens
    for t in tokens:
        assert NAME.fullmatch(t['net']) and NAME.fullmatch(t['listener']) and CH.fullmatch(t['channel']) and len(t['token'])>=32
    assert all(NAME.fullmatch(n) and CH.fullmatch(c) for n,c in public)
    server=ThreadingHTTPServer(('127.0.0.1',int(cfg.get('port',8767))),Handler);server.db=cfg['database'];server.tokens=tokens;server.public=public;server.default_net,server.default_channel=cfg['public_nets'][0]['net'],cfg['public_nets'][0]['channel'];open_db(server.db).close();server.serve_forever()
