#pragma once
// Experimental APRSPH MeshBot, ESP32 companion, pinned MeshCore 1.18.
// Included only from MyMesh.cpp after MyMesh.h. All callbacks run on mesh loop.
#include <Preferences.h>
#include <SPIFFS.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <strings.h>

class MeshBot {
  static constexpr int CH = 40, USERS = 32, CAP = 100, PAGE = 5;
  static constexpr uint32_t IDLE = 30UL*60*1000, COOLDOWN = 30UL*60*1000;
  static constexpr uint32_t MAGIC = 0x4d423031;
  struct Channel { uint8_t key[16]; uint8_t enabled; };
  struct User { uint8_t key[32]; uint64_t access, notify; };
  struct Config { uint32_t magic; uint8_t enabled, names; Channel ch[CH]; User users[USERS]; } cfg{};
  struct Record { uint32_t seq, sent, received; uint8_t key[16]; char text[MAX_TEXT_LEN+1]; uint32_t checksum; };
  struct State { bool seen, pendingNotice; uint32_t last, lastNotice, lastRequest; uint32_t base[CH], from[CH], to[CH]; } state[USERS]{};
  struct Job { bool active, waiting, notice; int user, slot, count, pos; uint32_t ack, deadline, next; char text[PAGE*2][MAX_TEXT_LEN+1]; uint32_t delivered[PAGE*2]; } job{};
  Preferences prefs;
  bool ready=false, attempted=false, scanned[CH]{};
  uint32_t latest[CH]{}, errors=0, nextTx=0;
  static uint64_t bit(int c) { return 1ULL<<c; }
  static bool due(uint32_t now, uint32_t at) { return (int32_t)(now-at)>=0; }
  static bool slotOK(int c) { return c>=0 && c<CH; }
  static uint32_t checksum(const Record& r) { const uint8_t* p=(const uint8_t*)&r; uint32_t h=2166136261UL; for(size_t i=0;i<offsetof(Record,checksum);i++) h=(h^p[i])*16777619UL; return h; }
  static void fileName(int c, char* p) { snprintf(p,16,"/mb%02d.dat",c); }
  bool init() {
    if(attempted) return ready;
    attempted=true;
    if(!prefs.begin("meshbot01",false)) return false;
    size_t n=prefs.getBytesLength("cfg");
    if(n==0) { cfg.magic=MAGIC; ready=true; return true; }
    if(n!=sizeof(cfg) || prefs.getBytes("cfg",&cfg,sizeof(cfg))!=sizeof(cfg) || cfg.magic!=MAGIC) return false;
    ready=true; return true;
  }
  bool save() { if(prefs.putBytes("cfg",&cfg,sizeof(cfg))==sizeof(cfg)) return true; cfg.enabled=0; job.active=false; ready=false; errors++; return false; }
  static bool fingerprint(MyMesh& m,int c,uint8_t* out) {
    ChannelDetails d; if(!slotOK(c)||!m.getChannel(c,d)||!d.name[0]) return false;
    mesh::Utils::sha256(out,16,d.channel.secret,sizeof(d.channel.secret)); return true;
  }
  bool allowedChannel(MyMesh& m,int c) { uint8_t k[16]; return slotOK(c)&&cfg.ch[c].enabled&&fingerprint(m,c,k)&&!memcmp(k,cfg.ch[c].key,16); }
  int resolveSlot(MyMesh& m,const char* token) {
    if(!token[0])return -1; char* end=nullptr; long v=strtol(token,&end,10);
    if(end&&!*end&&v>=0&&v<CH)return (int)v;
    int match=-1;for(int i=0;i<CH;i++){ChannelDetails d;if(m.getChannel(i,d)&&d.name[0]&&!strcasecmp(token,d.name)){if(match>=0)return -1;match=i;}}return match;
  }
  int userFor(const uint8_t* key) { for(int i=0;i<USERS;i++) if(cfg.users[i].access && !memcmp(key,cfg.users[i].key,32)) return i; return -1; }
  bool access(MyMesh& m,int u,int c) { return u>=0 && u<USERS && allowedChannel(m,c) && (cfg.users[u].access&bit(c)); }
  static int hexDigit(char x) { if(x>='0'&&x<='9')return x-'0'; if(x>='a'&&x<='f')return x-'a'+10; if(x>='A'&&x<='F')return x-'A'+10; return -1; }
  static bool parseKey(const char* s,uint8_t* k) { if(strlen(s)!=64)return false; for(int i=0;i<32;i++){int a=hexDigit(s[2*i]),b=hexDigit(s[2*i+1]); if(a<0||b<0)return false; k[i]=(a<<4)|b;} return true; }
  bool valid(int c,const Record& r) { return r.seq && !memcmp(r.key,cfg.ch[c].key,16) && r.text[MAX_TEXT_LEN]==0 && checksum(r)==r.checksum; }
  void scan(int c) {
    if(scanned[c])return;
    scanned[c]=true; latest[c]=0; char p[16]; fileName(c,p); File f=SPIFFS.open(p,"r");
    if(!f)return;
    Record r; for(int i=0;i<CAP && f.read((uint8_t*)&r,sizeof(r))==sizeof(r);i++) if(valid(c,r)&&r.seq>latest[c])latest[c]=r.seq;
    f.close();
  }
  uint32_t oldest(int c) { scan(c); return latest[c]>=CAP?latest[c]-CAP+1:1; }
  bool read(int c,uint32_t seq,Record& r) {
    if(!seq)return false; char p[16]; fileName(c,p); File f=SPIFFS.open(p,"r");
    if(!f)return false; bool ok=f.seek(((seq-1)%CAP)*sizeof(r),SeekSet)&&f.read((uint8_t*)&r,sizeof(r))==sizeof(r)&&valid(c,r)&&r.seq==seq; f.close(); return ok;
  }
  bool append(int c,uint32_t sent,uint32_t received,const char* text) {
    scan(c); if(latest[c]==UINT32_MAX)return false;
    // Suppress recent identical timestamp/text pairs (including alternate paths).
    Record old; for(uint32_t n=latest[c],i=0;n&&i<4;n--,i++) if(read(c,n,old)&&old.sent==sent&&!strcmp(old.text,text))return true;
    Record r{}; r.seq=latest[c]+1; r.sent=sent; r.received=received; memcpy(r.key,cfg.ch[c].key,16); strncpy(r.text,text,MAX_TEXT_LEN); r.checksum=checksum(r);
    char p[16]; fileName(c,p); File f=SPIFFS.open(p,SPIFFS.exists(p)?"r+":"w");
    if(!f)return false; size_t off=((r.seq-1)%CAP)*sizeof(r);
    bool ok=off<=f.size() && f.seek(off,SeekSet) && f.write((const uint8_t*)&r,sizeof(r))==sizeof(r);
    f.flush(); f.close(); if(ok)latest[c]=r.seq; return ok;
  }
  void resetUser(int u){state[u]=State{}; if(job.active&&job.user==u)job.active=false;}
  void resetSlot(int c){ for(int u=0;u<USERS;u++){state[u].base[c]=0;state[u].from[c]=0;state[u].to[c]=0;} if(job.active&&job.slot==c)job.active=false; }
  void start(int u,int c,bool notice=false){job=Job{};job.active=true;job.user=u;job.slot=c;job.notice=notice;job.next=millis()+5000;}
  void one(int u,const char* s,int c=-1,bool notice=false){if(job.active)return;start(u,c,notice);strncpy(job.text[0],s,MAX_TEXT_LEN);job.count=1;}
  void addRecord(int c,const Record& r,bool catchup){
    if(job.count>=PAGE*2-1)return;
    char head[48]; char tm[16]="time?"; time_t t=r.sent; struct tm b;
    if(r.sent>=1577836800UL && gmtime_r(&t,&b)) strftime(tm,sizeof(tm),"%m-%d %H:%MZ",&b);
    snprintf(head,sizeof(head),"[%d/%lu %s] ",c,(unsigned long)r.seq,tm);
    size_t h=strlen(head), n=strlen(r.text), take=MAX_TEXT_LEN-h;
    if(take>n)take=n; while(take<n && take && (((unsigned char)r.text[take]&0xc0)==0x80))take--;
    memcpy(job.text[job.count],head,h);memcpy(job.text[job.count]+h,r.text,take);job.text[job.count][h+take]=0;job.count++;
    if(take<n){snprintf(job.text[job.count],MAX_TEXT_LEN+1,"[cont %lu] %s",(unsigned long)r.seq,r.text+take);job.count++;}
    if(catchup)job.delivered[job.count-1]=r.seq;
  }
  void history(MyMesh& m,int u,int c,int n,bool catchup){
    if(!access(m,u,c)||job.active)return;
    scan(c); State& s=state[u]; uint32_t lo=oldest(c), hi=latest[c];
    if(catchup){ if(!s.from[c]||s.from[c]>s.to[c]){one(u,"No estimated backlog. Use LAST <slot> 5.",c);return;} if(s.from[c]>lo)lo=s.from[c]; if(s.to[c]<hi)hi=s.to[c]; }
    else if(hi>=(uint32_t)n && hi-(uint32_t)n+1>lo)lo=hi-(uint32_t)n+1;
    start(u,c); Record r; int count=0;
    for(uint32_t q=lo;q<=hi && q && count<n;q++)if(read(c,q,r)){addRecord(c,r,catchup);count++;}
    if(!job.count){job.active=false;one(u,"No retained messages in this range.",c);}
  }
  void snapshot(MyMesh& m,int u){for(int c=0;c<CH;c++)if(access(m,u,c)){scan(c);state[u].base[c]=latest[c];}}
  void activity(MyMesh& m,int u){
    if(u<0||!cfg.users[u].notify)return; State& s=state[u];uint32_t now=millis();
    if(s.seen && now-s.last>=IDLE){
      for(int c=0;c<CH;c++)if(access(m,u,c)&&(cfg.users[u].notify&bit(c))){scan(c); if(latest[c]>s.base[c]){uint32_t lo=s.base[c]+1;if(lo<oldest(c))lo=oldest(c);if(!s.from[c]||lo<s.from[c])s.from[c]=lo;s.to[c]=latest[c];s.pendingNotice=true;}}
    }
    s.seen=true;s.last=now;snapshot(m,u);
  }
public:
  void heard(MyMesh& m,const ContactInfo& contact){if(init()&&cfg.enabled)activity(m,userFor(contact.id.pub_key));}
  void channel(MyMesh& m,int c,uint32_t sent,uint32_t received,const char* text){
    if(!init()||!cfg.enabled||!allowedChannel(m,c))return;
    // Optional heuristic only; never grants access. Match one authorized known name.
    if(cfg.names){const char* sep=strstr(text,": "); if(sep){int match=-1;size_t len=sep-text;for(int u=0;u<USERS;u++)if(access(m,u,c)&&(cfg.users[u].notify&bit(c))){ContactInfo* p=m.lookupContactByPubKey(cfg.users[u].key,32);if(p&&strlen(p->name)==len&&!memcmp(p->name,text,len)){if(match!=-1){match=-2;break;}match=u;}}if(match>=0)activity(m,match);}}
    if(!append(c,sent,received,text))errors++;
  }
  // Return true only for commands consumed by the bot. Unknown DMs retain normal handling.
  bool dm(MyMesh& m,const ContactInfo& from,const char* text){
    if(!init()||!cfg.enabled)return false; int u=userFor(from.id.pub_key); if(u<0)return false; activity(m,u);
    char cmd[16]{}, channelToken[32]{};int n=5;char tail;int fields=sscanf(text,"%15s %31s %d %c",cmd,channelToken,&n,&tail);int c=resolveSlot(m,channelToken);
    if(fields<1)return false;
    if(strcasecmp(cmd,"HELP")&&strcasecmp(cmd,"PING")&&strcasecmp(cmd,"STATUS")&&strcasecmp(cmd,"LAST")&&strcasecmp(cmd,"CATCHUP")&&strcasecmp(cmd,"SUBSCRIBE")&&strcasecmp(cmd,"UNSUBSCRIBE"))return false;
    if(job.active)return true; // bounded, no busy reply storm; retry later
    uint32_t now=millis(); if(state[u].lastRequest && now-state[u].lastRequest<15000)return true; state[u].lastRequest=now;
    if(!strcasecmp(cmd,"HELP")){one(u,"HELP PING STATUS; LAST <channel> [1-5]; CATCHUP <channel>; SUBSCRIBE <channel>; UNSUBSCRIBE <channel>");return true;}
    if(!strcasecmp(cmd,"PING")){one(u,"MeshBot online.");return true;}
    if(!strcasecmp(cmd,"STATUS")){char b[MAX_TEXT_LEN+1]="Authorized archive slots:";size_t used=strlen(b);for(int i=0;i<CH;i++)if(access(m,u,i)&&used+4<sizeof(b)){ChannelDetails d;m.getChannel(i,d);used+=snprintf(b+used,sizeof(b)-used," %d:%.31s",i,d.name);if(used>=sizeof(b))break;}one(u,b);return true;}
    if(fields<2||fields>3||!access(m,u,c)){one(u,"Archive unavailable or not authorized.");return true;}
    if(!strcasecmp(cmd,"SUBSCRIBE")||!strcasecmp(cmd,"UNSUBSCRIBE")){
      bool on=!strcasecmp(cmd,"SUBSCRIBE"); if(on)cfg.users[u].notify|=bit(c);else cfg.users[u].notify&=~bit(c);
      state[u].from[c]=state[u].to[c]=0; snapshot(m,u);state[u].seen=true;state[u].last=millis(); if(save())one(u,on?"Activity notifications enabled.":"Activity notifications disabled.",c);return true;
    }
    if(n<1)n=1;if(n>PAGE)n=PAGE;history(m,u,c,n,!strcasecmp(cmd,"CATCHUP"));return true;
  }
  ContactInfo* ack(MyMesh& m,const uint8_t* data){
    if(!job.active||!job.waiting||!job.ack||memcmp(data,&job.ack,4))return nullptr;
    ContactInfo* p=m.lookupContactByPubKey(cfg.users[job.user].key,32);if(!p)return nullptr;
    State& s=state[job.user]; if(job.notice){s.pendingNotice=false;s.lastNotice=millis();}
    if(job.slot>=0&&job.delivered[job.pos]){uint32_t q=job.delivered[job.pos];s.from[job.slot]=q+1;if(s.from[job.slot]>s.to[job.slot])s.from[job.slot]=s.to[job.slot]=0;}
    job.waiting=false;job.ack=0;job.pos++;job.next=millis()+5000;if(job.pos>=job.count)job.active=false;return p;
  }
  template<class Clock> void loop(MyMesh& m,Clock timestamp,bool busy){
    if(!init()||!cfg.enabled)return;uint32_t now=millis();
    if(job.active&&job.waiting){if(due(now,job.deadline)){if(job.notice)state[job.user].lastNotice=now;job.active=false;errors++;}return;}
    if(busy)return; // don't compete with a connected companion app or queued RF traffic
    if(!job.active){for(int u=0;u<USERS;u++){State& s=state[u];if(!s.pendingNotice||!cfg.users[u].notify||!s.seen||now-s.last>=IDLE||(s.lastNotice&&now-s.lastNotice<COOLDOWN))continue;
      char b[MAX_TEXT_LEN+1]="Possibly missed:";size_t used=strlen(b);int total=0;for(int c=0;c<CH;c++)if(access(m,u,c)&&(cfg.users[u].notify&bit(c))&&s.from[c]&&s.to[c]>=s.from[c]){uint32_t lo=s.from[c]>oldest(c)?s.from[c]:oldest(c);if(s.to[c]>=lo){int count=s.to[c]-lo+1;total+=count;if(used+16<sizeof(b)-28)used+=snprintf(b+used,sizeof(b)-used," %d:%d",c,count);}}
      if(total){snprintf(b+used,sizeof(b)-used,". CATCHUP <slot>");one(u,b,-1,true);break;}s.pendingNotice=false;}}
    if(!job.active||!due(now,job.next)||!due(now,nextTx))return;
    if(!cfg.users[job.user].access||(job.slot>=0&&!access(m,job.user,job.slot))){job.active=false;return;}
    ContactInfo* p=m.lookupContactByPubKey(cfg.users[job.user].key,32);if(!p){job.active=false;return;}
    uint32_t timeout=0,a=0;int result=m.sendMessage(*p,timestamp(),0,job.text[job.pos],a,timeout);nextTx=now+10000;
    if(result==MSG_SEND_FAILED||!a){if(job.notice)state[job.user].lastNotice=now;job.active=false;errors++;return;}
    job.ack=a;job.waiting=true;job.deadline=now+timeout+2000;
  }
  bool cli(MyMesh& m,const char* command,char* reply){
    if(strncmp(command,"bot",3)|| (command[3] && command[3]!=' '))return false;
    if(!init()){strcpy(reply,"MeshBot config unavailable; disabled");return true;}
    char verb[16]{}, arg[65]{}, extra; int c=-1;
    if(!strcmp(command,"bot")||!strcmp(command,"bot status")){int ch=0,u=0;for(int i=0;i<CH;i++)ch+=allowedChannel(m,i);for(int i=0;i<USERS;i++)u+=cfg.users[i].access!=0;snprintf(reply,150,"MeshBot %s; %d/40 archives; %d/32 users; errors %lu; cap 100/slot",cfg.enabled?"ON":"OFF",ch,u,(unsigned long)errors);return true;}
    if(!strcmp(command,"bot on")||!strcmp(command,"bot off")||!strcmp(command,"bot names on")||!strcmp(command,"bot names off")){
      if(!strcmp(command,"bot on"))cfg.enabled=1;else if(!strcmp(command,"bot off")){cfg.enabled=0;job.active=false;for(int i=0;i<USERS;i++)resetUser(i);}else cfg.names=!strcmp(command,"bot names on");strcpy(reply,save()?"OK":"Save failed; disabled");return true;}
    int fields=sscanf(command,"bot %15s %d %64s %c",verb,&c,arg,&extra);
    if(fields>=2&&slotOK(c)){
      if(!strcmp(verb,"slot")){ChannelDetails d;m.getChannel(c,d);scan(c);snprintf(reply,150,"Slot %d %s; archive %s; last ID %lu",c,d.name,allowedChannel(m,c)?"ON":"OFF",(unsigned long)latest[c]);return true;}
      if(fields==2&&!strcmp(verb,"erase")){
        char p[16];fileName(c,p);if(SPIFFS.exists(p)&&!SPIFFS.remove(p)){strcpy(reply,"Erase failed");return true;}scanned[c]=false;latest[c]=0;resetSlot(c);job.active=false;strcpy(reply,"Archive erased");return true;}
      if(fields==3&&!strcmp(verb,"archive")&&(!strcmp(arg,"on")||!strcmp(arg,"off"))){
        if(!strcmp(arg,"off")){cfg.ch[c].enabled=0;resetSlot(c);job.active=false;strcpy(reply,save()?"OK":"Save failed; disabled");return true;}
        uint8_t k[16];if(!fingerprint(m,c,k)){strcpy(reply,"Configure channel first");return true;}
        if(memcmp(k,cfg.ch[c].key,16)){char p[16];fileName(c,p);if(SPIFFS.exists(p)&&!SPIFFS.remove(p)){strcpy(reply,"Cannot erase old archive");return true;}for(int u=0;u<USERS;u++){cfg.users[u].access&=~bit(c);cfg.users[u].notify&=~bit(c);}memcpy(cfg.ch[c].key,k,16);scanned[c]=false;latest[c]=0;resetSlot(c);}
        cfg.ch[c].enabled=1;job.active=false;strcpy(reply,save()?"OK":"Save failed; disabled");return true;}
      if(fields==3&&(!strcmp(verb,"grant")||!strcmp(verb,"revoke"))){uint8_t k[32];if(!parseKey(arg,k)){strcpy(reply,"Need 64 hex public key");return true;}int u=userFor(k);bool grant=!strcmp(verb,"grant");if(grant&&!allowedChannel(m,c)){strcpy(reply,"Enable archive first");return true;}if(u<0&&grant){for(int i=0;i<USERS;i++)if(!cfg.users[i].access){u=i;cfg.users[i]=User{};memcpy(cfg.users[i].key,k,32);break;}}if(u<0){strcpy(reply,"User missing or table full");return true;}if(grant)cfg.users[u].access|=bit(c);else{cfg.users[u].access&=~bit(c);cfg.users[u].notify&=~bit(c);}resetUser(u);strcpy(reply,save()?"OK":"Save failed; disabled");return true;}
    }
    strcpy(reply,"bot status/on/off; bot slot N; bot archive N on/off; bot grant/revoke N PUBKEY; bot erase N; bot names on/off");return true;
  }
};
