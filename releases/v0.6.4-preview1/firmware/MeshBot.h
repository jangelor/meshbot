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

// Render a fixed UTC offset only; never modify stored epochs or the RTC.
static void meshbotOffsetLabel(int minutes,char* out,size_t size){
  unsigned n=minutes<0?-minutes:minutes;
  if(!minutes)snprintf(out,size,"Z");else snprintf(out,size,"%c%02u%02u",minutes<0?'-':'+',n/60,n%60);
}
static bool meshbotFormatTime(uint32_t epoch,int minutes,char* out,size_t size){
  if(epoch<1577836800UL||epoch>=4102444800UL)return false;
  int64_t shifted=(int64_t)epoch+(int64_t)minutes*60;time_t t=(time_t)shifted;struct tm b;
  if((int64_t)t!=shifted||!gmtime_r(&t,&b))return false;
  char date[16],zone[8];if(!strftime(date,sizeof(date),"%m-%d %H:%M",&b))return false;
  meshbotOffsetLabel(minutes,zone,sizeof(zone));snprintf(out,size,"%s%s",date,zone);return true;
}
#include "DMRecovery.h"
#include "Conversation.h"
#include "Pager.h"

static bool meshbotGatewayRemote(const char* cmd,char* reply);


static int maintenanceNetAccess(const char* cmd){
  const char* reads[]={"bot net wifi status","bot net wifi list","bot net url","bot net listener","bot net token"};
  for(auto s:reads)if(!strcmp(cmd,s))return 1;
  if(!strncmp(cmd,"bot net wifi list ",18)&&strlen(cmd)==19&&cmd[18]>='0'&&cmd[18]<='7')return 1;
  const char* writes[]={"bot net wifi scan","bot net wifi refresh","bot net save","bot net cancel","bot net wifi connect","bot net wifi disconnect","bot net wifi open"};
  for(auto s:writes)if(!strcmp(cmd,s))return 2;
  // Credentials can be replaced via encrypted CLI; never return them. Destination URL/listener remain local-only.
  if(!strncmp(cmd,"bot net wifi ssid ",18)&&cmd[18])return 2;
  if(!strncmp(cmd,"bot net wifi pass ",18)&&cmd[18])return 2;
  if(!strncmp(cmd,"bot net token ",14)&&cmd[14])return 2;
  return 0;
}

class MeshBot {
  DMRecovery recovery;
  BotPager pager60;
  static constexpr int CH = 40, USERS = 32, CAP = 100, PAGE = 10;
  uint32_t idleMs=30UL*60*1000, cooldownMs=30UL*60*1000; bool allowBLE=true;
  uint8_t historyDefault=5, historyMax=10; bool autoChannel=true;
  int16_t tzMinutes=0;
  static bool parseZone(const char* v,int16_t& out){
    if(!strcmp(v,"UTC")||!strcmp(v,"Z")){out=0;return true;}
    if(strlen(v)!=6||(v[0]!='+'&&v[0]!='-')||v[3]!=':')return false;
    for(int i=1;i<6;i++)if(i!=3&&(v[i]<'0'||v[i]>'9'))return false;
    int h=(v[1]-'0')*10+v[2]-'0',m=(v[4]-'0')*10+v[5]-'0';if(m>=60)return false;
    int n=h*60+m;if(v[0]=='-')n=-n;if(n< -720||n>840)return false;out=(int16_t)n;return true;
  }
  bool rfBlocked=false, bleBlocked=false, remoteEnabled=false;
  struct RemoteStamp { uint8_t key[32]; uint32_t timestamp; } remoteStamp{};
  bool remoteStampGood=true;

  // Independent persistent secondary CLI authorizations and replay watermarks.
  struct Delegate { uint8_t key[32]; uint32_t stamp; };
  struct Delegates { uint32_t magic; uint8_t owner[32]; Delegate slots[3]; } delegates{};
  bool delegatesGood=true;
  static bool zeroKey(const uint8_t* k){uint8_t n=0;for(int i=0;i<32;i++)n|=k[i];return !n;}
  int delegateSlot(const uint8_t* k){
    if(!delegatesGood||delegates.magic!=0x4d424137||!recovery.isAdmin(delegates.owner))return -1;
    for(int i=0;i<3;i++)if(!zeroKey(delegates.slots[i].key)&&!memcmp(k,delegates.slots[i].key,32))return i;
    return -1;
  }
  bool saveDelegates(const Delegates& next){
    if(prefs.putBytes("delegates57",&next,sizeof(next))!=sizeof(next)){delegatesGood=false;return false;}
    delegates=next;delegatesGood=true;return true;
  }
  bool advanceRemote(const uint8_t* k,int slot,uint32_t sent,char* reply){
    if(slot>=0){
      if(!delegatesGood||sent<=delegates.slots[slot].stamp){strcpy(reply,"Error: duplicate or older remote write");return false;}
      Delegates next=delegates;next.slots[slot].stamp=sent;
      if(!saveDelegates(next)){strcpy(reply,"Error: delegate write guard save failed");return false;}return true;
    }
    if(!remoteStampGood){strcpy(reply,"Error: remote write guard unavailable");return false;}
    if(!memcmp(remoteStamp.key,k,32)&&sent<=remoteStamp.timestamp){strcpy(reply,"Error: duplicate or older remote write");return false;}
    RemoteStamp next{};memcpy(next.key,k,32);next.timestamp=sent;
    if(prefs.putBytes("remoteStamp",&next,sizeof(next))!=sizeof(next)){strcpy(reply,"Error: remote write guard save failed");return false;}
    remoteStamp=next;return true;
  }
  bool adminCLI(MyMesh& m,const char* cmd,char* out,const uint8_t* owner,uint32_t sent){
    if(!strcmp(cmd,"bot admins")){
      if(!delegatesGood){strcpy(out,"Delegates storage error; local recovery required");return true;}
      int n=0;if(delegates.magic==0x4d424137&&recovery.isAdmin(delegates.owner))for(auto& d:delegates.slots)if(!zeroKey(d.key))n++;
      snprintf(out,150,"Primary retained; %d/3 delegates. bot admins 0..2; bot admin add/revoke FULL_KEY confirm",n);return true;
    }
    if(!strncmp(cmd,"bot admins ",11)){
      if(strlen(cmd)!=12||cmd[11]<'0'||cmd[11]>'2'){strcpy(out,"Use bot admins 0..2");return true;}
      int i=cmd[11]-'0';if(!delegatesGood||delegates.magic!=0x4d424137||!recovery.isAdmin(delegates.owner)||zeroKey(delegates.slots[i].key)){strcpy(out,"Empty or unavailable");return true;}
      char hex[65];for(int j=0;j<32;j++)snprintf(hex+j*2,3,"%02x",delegates.slots[i].key[j]);snprintf(out,150,"Delegate %d %s",i,hex);return true;
    }
    if(strncmp(cmd,"bot admin ",10))return false;
    if(!owner||!recovery.isAdmin(owner)){strcpy(out,"Error: primary administrator only");return true;}
    char verb[8]{},hex[65]{},confirm[8]{},extra;uint8_t k[32];
    if(sscanf(cmd+10,"%7s %64s %7s %c",verb,hex,confirm,&extra)!=3||strcmp(confirm,"confirm")||!parseKey(hex,k)||zeroKey(k)||(strcmp(verb,"add")&&strcmp(verb,"revoke"))){strcpy(out,"Use bot admin add/revoke FULL_KEY confirm");return true;}
    if(recovery.isAdmin(k)){strcpy(out,"Cannot change primary here");return true;}
    if(!delegatesGood){strcpy(out,"Delegate storage unavailable");return true;}
    Delegates next=delegates;
    if(next.magic!=0x4d424137||memcmp(next.owner,owner,32)){next=Delegates{};next.magic=0x4d424137;memcpy(next.owner,owner,32);}
    int slot=-1,freeSlot=-1;for(int i=0;i<3;i++){if(zeroKey(next.slots[i].key)){if(freeSlot<0)freeSlot=i;}else if(!memcmp(next.slots[i].key,k,32))slot=i;}
    if(!strcmp(verb,"revoke")){if(slot<0){strcpy(out,"Not a delegate");return true;}next.slots[slot]=Delegate{};strcpy(out,saveDelegates(next)?"Delegate revoked":"Save failed");return true;}
    if(slot>=0){strcpy(out,"Already a delegate");return true;}
    auto* c=m.lookupContactByPubKey(k,32);if(!c||c->type!=ADV_TYPE_CHAT){strcpy(out,"Add companion contact first; full key required");return true;}
    if(freeSlot<0){strcpy(out,"Delegate slots full");return true;}
    uint32_t now=m.meshbotUTC();if(!plausibleUTC(now)||!plausibleUTC(sent)){strcpy(out,"Sync clocks first");return true;}
    memcpy(next.slots[freeSlot].key,k,32);next.slots[freeSlot].stamp=(now>sent?now:sent)+30;
    strcpy(out,saveDelegates(next)?"Delegate added; bot CLI only; wait 31s before first write":"Save failed");return true;
  }

  uint8_t clockNonce[8]{}, clockAdmin[32]{};
  uint32_t clockChallengeUntil=0;
  bool clockChallenge=false;
  static bool plausibleUTC(uint32_t t){return t>=1577836800UL && t<4102444800UL;}
  static bool parseUTC(const char* p,uint32_t& t){
    uint64_t n=0; if(!*p)return false;
    for(;*p;p++){if(*p<'0'||*p>'9')return false;n=n*10+(*p-'0');if(n>=4102444800ULL)return false;}
    t=(uint32_t)n;return plausibleUTC(t);
  }
  static void clockHex(const uint8_t* b,char* out){for(int i=0;i<8;i++)snprintf(out+i*2,3,"%02x",(unsigned)b[i]);}
  static void clockReport(MyMesh& m,char* reply){
    uint32_t n=m.meshbotUTC();time_t t=(time_t)n;struct tm b;char date[32]="unavailable";
    if(plausibleUTC(n)&&gmtime_r(&t,&b))strftime(date,sizeof(date),"%Y-%m-%d %H:%M:%SZ",&b);
    snprintf(reply,150,"Clock %s; epoch %lu; %s",date,(unsigned long)n,plausibleUTC(n)?"plausible UTC (check against phone)":"not set");
  }
  static void setClock(MyMesh& m,uint32_t t,char* reply){
    if(!plausibleUTC(t)){strcpy(reply,"Error: invalid UTC epoch (2020-2099)");return;}
    if(t<m.meshbotUTC()){strcpy(reply,"Error: clock cannot move backwards");return;}
    m.meshbotSetUTC(t);clockReport(m,reply);
  }
  static constexpr uint32_t MAGIC = 0x4d423031;
  struct Channel { uint8_t key[16]; uint8_t enabled; };
  struct User { uint8_t key[32]; uint64_t access, notify; };
  // Independent policy overlay; existing manual ACLs retain their original format.
  struct Policy { uint8_t mode, key[16]; }; // 0 explicit, 1 Favorites, 2 priority whitelist
  Policy policies[CH]{};
  uint64_t autoAccess[USERS]{};
  uint32_t lastPolicySync=0; bool policySynced=false;
  bool occupied(int u) const { return cfg.users[u].access || cfg.users[u].notify || autoAccess[u]; }
  uint64_t effective(int u) const {return cfg.users[u].access|autoAccess[u];}
  struct Config { uint32_t magic; uint8_t enabled, names; Channel ch[CH]; User users[USERS]; } cfg{};
  struct Record { uint32_t seq, sent, received; uint8_t key[16]; char text[MAX_TEXT_LEN+1]; uint32_t checksum; };
  struct State { bool seen, pendingNotice; uint32_t last, lastNotice, lastRequest; uint32_t base[CH], from[CH], to[CH]; } state[USERS]{};
  struct Job { bool active, waiting, notice, catchup; int user, slot, count, pos; uint32_t ack, deadline, next, pagerId; uint8_t probeKey[32]; char text[PAGE*2][MAX_TEXT_LEN+1]; uint32_t delivered[PAGE*2]; } job{};
  // Per-user flash checkpoint, separate from the existing ACL schema.
  struct CursorSlot { uint8_t key[16]; uint32_t base, from, to; };
  struct CursorDisk { uint32_t magic; uint8_t key[32]; CursorSlot slot[CH]; uint32_t crc; };
  bool cursorLoaded[USERS]{}, cursorRestored[USERS]{};
  uint32_t cursorErrors=0;
  static uint32_t cursorCRC(const CursorDisk& d){uint32_t h=2166136261UL;auto b=(const uint8_t*)&d;for(size_t i=0;i<offsetof(CursorDisk,crc);i++)h=(h^b[i])*16777619UL;return h;}
  static void cursorPath(int u,char* p){snprintf(p,18,"/mbcur%02d.dat",u);}
  void loadCursor(MyMesh& m,int u){if(cursorLoaded[u])return;cursorLoaded[u]=true;if(!effective(u))return;char p[18];cursorPath(u,p);if(!SPIFFS.exists(p))return;
    File f=SPIFFS.open(p,"r");CursorDisk d{};bool ok=f&&f.read((uint8_t*)&d,sizeof(d))==sizeof(d)&&f.size()==sizeof(d);if(f)f.close();if(!ok||d.magic!=0x4d424335||cursorCRC(d)!=d.crc||memcmp(d.key,cfg.users[u].key,32)){cursorErrors++;return;}
    State& st=state[u];for(int c=0;c<CH;c++)if(access(m,u,c)&&!memcmp(d.slot[c].key,cfg.ch[c].key,16)){scan(c);auto& q=d.slot[c];if(q.base>latest[c]||q.to>latest[c]||q.from>q.to)continue;st.base[c]=q.base;st.from[c]=q.from;st.to[c]=q.to;if(q.from)st.pendingNotice=true;cursorRestored[u]=true;}}
  bool saveCursor(MyMesh& m,int u){char p[18];cursorPath(u,p);if(!effective(u)){if(SPIFFS.exists(p)&&!SPIFFS.remove(p)){cursorErrors++;return false;}return true;}CursorDisk d{};d.magic=0x4d424335;memcpy(d.key,cfg.users[u].key,32);State& st=state[u];for(int c=0;c<CH;c++)if(access(m,u,c)){memcpy(d.slot[c].key,cfg.ch[c].key,16);d.slot[c].base=st.base[c];d.slot[c].from=st.from[c];d.slot[c].to=st.to[c];}d.crc=cursorCRC(d);
    // Avoid writes for unchanged state, including ordinary repeated adverts.
    File r=SPIFFS.open(p,"r");if(r){CursorDisk old{};bool same=r.read((uint8_t*)&old,sizeof(old))==sizeof(old)&&!memcmp(&d,&old,sizeof(d));r.close();if(same)return true;}
    File f=SPIFFS.open(p,"w");if(!f){cursorErrors++;return false;}bool ok=f.write((const uint8_t*)&d,sizeof(d))==sizeof(d);f.flush();f.close();if(!ok)cursorErrors++;return ok;}
  Preferences prefs;
  bool ready=false, attempted=false, scanned[CH]{};
  uint32_t latest[CH]{}, errors=0, nextTx=0;
  uint32_t adverts=0, recognized=0, dms=0, commands=0, denied=0, dropped=0, archived=0, notices=0, tx=0, acks=0, timeouts=0, noContact=0, sendFail=0, nameHits=0, lastProbe=0;
  bool probeUsed=false;
  static uint64_t channelBit(int c) { return 1ULL<<c; }
  static bool due(uint32_t now, uint32_t at) { return (int32_t)(now-at)>=0; }
  static bool slotOK(int c) { return c>=0 && c<CH; }
  static uint32_t checksum(const Record& r) { const uint8_t* p=(const uint8_t*)&r; uint32_t h=2166136261UL; for(size_t i=0;i<offsetof(Record,checksum);i++) h=(h^p[i])*16777619UL; return h; }
  static void fileName(int c, char* p) { snprintf(p,16,"/mb%02d.dat",c); }
  bool init() {
    if(attempted) return ready;
    attempted=true;
    if(!prefs.begin("meshbot01",false)) return false;
    size_t n=prefs.getBytesLength("cfg");
    uint8_t ac=1,hd=5,hm=10;
    int16_t tz=0;if(prefs.getBytesLength("tzMinutes")==sizeof(tz)&&prefs.getBytes("tzMinutes",&tz,sizeof(tz))==sizeof(tz)&&tz>=-720&&tz<=840)tzMinutes=tz;
    if(prefs.getBytesLength("chanPolicy")==sizeof(policies)&&prefs.getBytes("chanPolicy",policies,sizeof(policies))==sizeof(policies)){
      for(auto& p:policies)if(p.mode>2)p=Policy{};
    }else memset(policies,0,sizeof(policies));
    if(prefs.getBytesLength("autoChan")==1&&prefs.getBytes("autoChan",&ac,1)==1)autoChannel=ac!=0;
    if(prefs.getBytesLength("histMax")==1&&prefs.getBytes("histMax",&hm,1)==1&&hm>=1&&hm<=PAGE)historyMax=hm;
    if(prefs.getBytesLength("histDefault")==1&&prefs.getBytes("histDefault",&hd,1)==1&&hd>=1&&hd<=PAGE)historyDefault=hd;
    if(historyDefault>historyMax)historyDefault=historyMax;
    uint32_t idle=0; uint8_t ble=1;
    if(prefs.getBytesLength("idle")==sizeof(idle)&&prefs.getBytes("idle",&idle,sizeof(idle))==sizeof(idle)&&idle>=10&&idle<=86400)idleMs=idle*1000UL;
    uint32_t cd=0; if(prefs.getBytesLength("cooldown")==sizeof(cd)&&prefs.getBytes("cooldown",&cd,sizeof(cd))==sizeof(cd)&&cd>=10&&cd<=86400)cooldownMs=cd*1000UL;
    if(prefs.getBytesLength("ble")==sizeof(ble)&&prefs.getBytes("ble",&ble,sizeof(ble))==sizeof(ble))allowBLE=ble!=0;
    uint8_t re=0;
    if(prefs.getBytesLength("remote")==1 && prefs.getBytes("remote",&re,1)==1)remoteEnabled=(re==1);
    size_t rs=prefs.getBytesLength("remoteStamp");
    if(rs && (rs!=sizeof(remoteStamp)||prefs.getBytes("remoteStamp",&remoteStamp,sizeof(remoteStamp))!=sizeof(remoteStamp)))remoteStampGood=false;

    size_t ds=prefs.getBytesLength("delegates57");
    if(ds&&(ds!=sizeof(delegates)||prefs.getBytes("delegates57",&delegates,sizeof(delegates))!=sizeof(delegates)||delegates.magic!=0x4d424137))delegatesGood=false;
    if(n==0) { cfg.magic=MAGIC; cfg.enabled=1; ready=true; return true; }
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
  // Names are for display; a numeric slot always remains a valid command token.
  void channelLabel(MyMesh& m,int c,char* label,size_t cap) {
    ChannelDetails d{}; if(m.getChannel(c,d)&&d.name[0]) snprintf(label,cap,"%.31s [%d]",d.name,c);
    else snprintf(label,cap,"slot %d",c);
  }
  void channelArg(MyMesh& m,int c,char* arg,size_t cap) {
    ChannelDetails d{};
    if(m.getChannel(c,d)&&d.name[0]&&!strpbrk(d.name," \t\r\n")&&resolveSlot(m,d.name)==c)
      snprintf(arg,cap,"%.31s",d.name);
    else snprintf(arg,cap,"%d",c);
  }
  uint32_t backlog(MyMesh& m,int u,int c) {
    if(!access(m,u,c)||!(cfg.users[u].notify&channelBit(c)))return 0;
    State& s=state[u]; if(!s.from[c]||s.to[c]<s.from[c])return 0;
    uint32_t first=oldest(c); if(s.from[c]>first)first=s.from[c];
    return s.to[c]>=first?s.to[c]-first+1:0;
  }
  int userFor(const uint8_t* key) { for(int i=0;i<USERS;i++) if(occupied(i) && !memcmp(key,cfg.users[i].key,32)) return i; return -1; }
  bool access(MyMesh& m,int u,int c) { return u>=0 && u<USERS && allowedChannel(m,c) && (effective(u)&channelBit(c)); }
  bool policyBound(int c){return policies[c].mode && !memcmp(policies[c].key,cfg.ch[c].key,16);}
  uint64_t eligible(MyMesh& m,const uint8_t* key,uint64_t fav,uint64_t priority){
    if(!(fav|priority))return 0;
    auto* p=m.lookupContactByPubKey(key,32);if(!p||p->type!=ADV_TYPE_CHAT)return 0;
    return (p->isFav()?fav:0) | ((p->isFav()||recovery.manualPriority(key))?priority:0);
  }
  void policyMasks(MyMesh& m,uint64_t& fav,uint64_t& priority){fav=priority=0;
    for(int c=0;c<CH;c++)if(policyBound(c)&&allowedChannel(m,c)){if(policies[c].mode==1)fav|=channelBit(c);else if(policies[c].mode==2)priority|=channelBit(c);}}
  void syncPolicy(MyMesh& m,bool force=false){
    uint32_t now=millis();if(!force&&policySynced&&now-lastPolicySync<1000)return;policySynced=true;lastPolicySync=now;
    uint64_t fav,priority;policyMasks(m,fav,priority);bool changed=false;
    for(int u=0;u<USERS;u++)if(occupied(u)){
      uint64_t old=autoAccess[u],next=eligible(m,cfg.users[u].key,fav,priority);autoAccess[u]=next;
      uint64_t lost=(old|cfg.users[u].notify)&~effective(u);
      if(lost){if(job.active&&job.user==u)job.active=false;loadCursor(m,u);
        if(cfg.users[u].notify&lost){cfg.users[u].notify&=~lost;changed=true;}
        for(int c=0;c<CH;c++)if(lost&channelBit(c))state[u].base[c]=state[u].from[c]=state[u].to[c]=0;
        saveCursor(m,u);
      }
      if(!occupied(u)){state[u]=State{};cursorLoaded[u]=cursorRestored[u]=false;}
    }
    if(changed)save();
  }
  int policyUser(MyMesh& m,const uint8_t* key){int u=userFor(key);if(u>=0)return u;
    uint64_t fav,priority;policyMasks(m,fav,priority);uint64_t bits=eligible(m,key,fav,priority);if(!bits)return -1;
    for(int i=0;i<USERS;i++)if(!occupied(i)){cfg.users[i]=User{};memcpy(cfg.users[i].key,key,32);autoAccess[i]=bits;state[i]=State{};cursorLoaded[i]=true;cursorRestored[i]=false;return i;}return -1;
  }
  static bool hashtag(const char* name){size_t n=strlen(name);if(n<2||n>31||name[0]!='#')return false;for(size_t i=1;i<n;i++){char c=name[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;}return true;}
  static void hashtagKey(const char* name,uint8_t* key){memset(key,0,32);mesh::Utils::sha256(key,16,(const uint8_t*)name,strlen(name));}
  bool publicHashtag(MyMesh& m,int c){ChannelDetails d{};uint8_t k[32];if(!slotOK(c)||!m.getChannel(c,d)||!hashtag(d.name))return false;hashtagKey(d.name,k);return !memcmp(k,d.channel.secret,32);}
  // Never overwrite a configured channel, enable a disabled existing archive, or grant a private key.
  bool selfSubscribe(MyMesh& m,const ContactInfo& from,const char* token,int& u,int& c,char* error){
    if(!autoChannel||!hashtag(token))return false;int role=recovery.serviceRole(from.id.pub_key);if(role<2){char reg[150]{};recovery.command(from,"JOIN",reg,false);role=recovery.serviceRole(from.id.pub_key);if(role<2){snprintf(error,150,"%.95s Retry SUBSCRIBE after approval.",reg);return false;}}
    int found=-1;for(int i=0;i<CH;i++){ChannelDetails d{};if(m.getChannel(i,d)&&d.name[0]&&!strcasecmp(d.name,token)){if(found>=0||strcmp(d.name,token)){strcpy(error,"Ambiguous hashtag; ask admin.");return false;}found=i;}}
    if(found>=0&&(!publicHashtag(m,found)||!allowedChannel(m,found)||policyBound(found))){strcpy(error,"Existing archive restricted or disabled; ask admin.");return false;}
    if(u>=0){int count=0;for(int i=0;i<CH;i++)if((cfg.users[u].notify&channelBit(i))&&publicHashtag(m,i))count++;if((found<0||!(cfg.users[u].notify&channelBit(found)))&&count>=(role==3?10:3)){strcpy(error,"Hashtag subscription quota reached. UNSUBSCRIBE first.");return false;}}
    int newUser=u;if(newUser<0){for(int i=0;i<USERS;i++)if(!occupied(i)){newUser=i;break;}if(newUser<0){strcpy(error,"Channel user table full.");return false;}}
    if(found<0){for(int i=10;i<CH;i++){ChannelDetails d{};if(!m.getChannel(i,d)||d.name[0]||cfg.ch[i].enabled)continue;bool used=false;for(int j=0;j<USERS;j++)if(cfg.users[j].access&channelBit(i))used=true;char path[16];fileName(i,path);if(used||SPIFFS.exists(path))continue;found=i;break;}
      if(found<0){strcpy(error,"No vacant dynamic channel slots; ask admin.");return false;}
      ChannelDetails d{};strncpy(d.name,token,sizeof(d.name)-1);hashtagKey(token,d.channel.secret);if(!m.setChannel(found,d)){strcpy(error,"Channel creation failed.");return false;}m.meshbotSaveChannels();
      if(!fingerprint(m,found,cfg.ch[found].key)){strcpy(error,"Channel key setup failed.");return false;}cfg.ch[found].enabled=1;scanned[found]=false;latest[found]=0;
    }
    if(u<0){u=newUser;cfg.users[u]=User{};memcpy(cfg.users[u].key,from.id.pub_key,32);state[u]=State{};cursorLoaded[u]=true;cursorRestored[u]=false;}cfg.users[u].access|=channelBit(found);c=found;return true;
  }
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
  void resetUser(MyMesh& m,int u){state[u]=State{};cursorLoaded[u]=true;cursorRestored[u]=false;saveCursor(m,u);if(job.active&&job.user==u)job.active=false;}
  void resetSlot(MyMesh& m,int c){ for(int u=0;u<USERS;u++){if(!occupied(u))continue;loadCursor(m,u);state[u].base[c]=0;state[u].from[c]=0;state[u].to[c]=0;saveCursor(m,u);} if(job.active&&job.slot==c)job.active=false; }
  void start(int u,int c,bool notice=false){cvScope=0;job=Job{};job.active=true;job.user=u;job.slot=c;job.notice=notice;job.next=millis()+5000;}
  void one(int u,const char* s,int c=-1,bool notice=false){if(job.active)return;start(u,c,notice);strncpy(job.text[0],s,MAX_TEXT_LEN);job.count=1;}
  void addRecord(int c,const Record& r,bool catchup){
    if(job.count>=PAGE*2)return;
    char head[48]; char tm[24]="time?"; meshbotFormatTime(r.sent,tzMinutes,tm,sizeof(tm));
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
    if(catchup){ if(!s.from[c]||s.from[c]>s.to[c]){char b[MAX_TEXT_LEN+1],label[48],arg[32];channelLabel(m,c,label,sizeof(label));channelArg(m,c,arg,sizeof(arg));snprintf(b,sizeof(b),"No estimated backlog for %s. Use LAST %s 5.",label,arg);one(u,b,c);return;} if(s.from[c]>lo)lo=s.from[c]; if(s.to[c]<hi)hi=s.to[c]; }
    else if(hi>=(uint32_t)n && hi-(uint32_t)n+1>lo)lo=hi-(uint32_t)n+1;
    start(u,c); job.catchup=catchup; Record r; int count=0;
    for(uint32_t q=hi;q>=lo && q && count<n;q--)if(read(c,q,r)){addRecord(c,r,catchup);count++;}
    if(!job.count){job.active=false;char b[MAX_TEXT_LEN+1],label[48];channelLabel(m,c,label,sizeof(label));snprintf(b,sizeof(b),"No retained messages for %s in this range.",label);one(u,b,c);}
  }
  void snapshot(MyMesh& m,int u){for(int c=0;c<CH;c++)if(access(m,u,c)){scan(c);state[u].base[c]=latest[c];}}
  void activity(MyMesh& m,int u){
    if(u<0)return; loadCursor(m,u); State& s=state[u];uint32_t now=millis();
    if(!cfg.users[u].notify){s.seen=true;s.last=now;return;}
    if((s.seen && now-s.last>=idleMs)||(!s.seen&&cursorRestored[u])){
      for(int c=0;c<CH;c++)if(access(m,u,c)&&(cfg.users[u].notify&channelBit(c))){scan(c); if(latest[c]>s.base[c]){uint32_t lo=s.base[c]+1;if(lo<oldest(c))lo=oldest(c);if(!s.from[c]||lo<s.from[c])s.from[c]=lo;s.to[c]=latest[c];s.pendingNotice=true;}}
    }
    s.seen=true;s.last=now;cursorRestored[u]=false;snapshot(m,u);saveCursor(m,u);
  }
public:
  bool probeResponse(const ContactInfo& c,const uint8_t* data,size_t len){bool ok=init()&&cfg.enabled&&recovery.probeResponse(c.id.pub_key,data,len);if(ok){pager60.heard(c.id.pub_key);recovery.heard(c.id.pub_key,false,idleMs,DMRecovery::contactHops61(c));}return ok;}
  void capture(const mesh::Packet& p,uint8_t self,uint32_t utc){if(init()&&cfg.enabled)recovery.capture(p,self,utc);}
  template<class Send> void replayTick(MyMesh& m,bool busy,bool connected,Send send){if(init()&&cfg.enabled)recovery.tick(m,busy||job.active||(connected&&!allowBLE),send);}
  void heard(MyMesh& m,const ContactInfo& contact,bool local=false){if(init()&&cfg.enabled){recovery.sync(m);syncPolicy(m,true);recovery.heard(contact.id.pub_key,local,idleMs,local?0:DMRecovery::contactHops61(contact));pager60.heard(contact.id.pub_key);}adverts++;if(init()&&cfg.enabled){int u=userFor(contact.id.pub_key);if(u>=0){recognized++;activity(m,u);}}}
  void channel(MyMesh& m,int c,uint32_t sent,uint32_t received,const char* text){
    if(!init()||!cfg.enabled||!allowedChannel(m,c))return;
    // Optional heuristic only; never grants access. Match one authorized known name.
    if(cfg.names){syncPolicy(m,true);const char* sep=strstr(text,": "); if(sep){int match=-1;size_t len=sep-text;for(int u=0;u<USERS;u++)if(access(m,u,c)&&(cfg.users[u].notify&channelBit(c))){ContactInfo* p=m.lookupContactByPubKey(cfg.users[u].key,32);if(p&&strlen(p->name)==len&&!memcmp(p->name,text,len)){if(match!=-1){match=-2;break;}match=u;}}if(match>=0){nameHits++;activity(m,match);}}}
    if(!append(c,sent,received,text))errors++;else archived++;
  }
  static const char* helpTopic(const char* topic){
    if(!*topic)return "HELP LAST, HELP MAIL, HELP PAGER. JOIN BACKLOG MAIL GROUPS CHANNELS CHECK STATUS LAST CATCHUP (SYNC) MORE STOP SUBSCRIBE UNSUBSCRIBE LEAVE PING.";
    if(!strcasecmp(topic,"BACKLOG"))return "BACKLOG: cached DM candidates and estimated missed channel records. Counts are not delivery/read receipts.";
    if(!strcasecmp(topic,"GROUPS"))return "GROUPS: authorized archives. CHANNELS lists standard hashtags. SUBSCRIBE #hashtag for eligible archive enrollment.";
    if(!strcasecmp(topic,"MORE"))return "MORE: continue the last CATCHUP within 10 minutes. LAST repeats recent history, not a cursor.";
    if(!strcasecmp(topic,"INFO"))return "INFO: how MeshBot works. No language model or Internet required.";
    if(!strcasecmp(topic,"LAST"))return "LAST <channel> [count]: latest archive records, newest first. E.g. LAST Family 5. Does not clear backlog. STOP ends retrieval.";
    if(!strcasecmp(topic,"CATCHUP"))return "CATCHUP / CATCH UP / SYNC <channel> [count]: missed records, newest first. ACKs advance progress. STOP to pause; MORE to resume.";
    if(!strcasecmp(topic,"SUBSCRIBE"))return "SUBSCRIBE #hashtag or SUBSCRIBE Family: enable missed-message notices. Private channels need admin access. Approval may be needed.";
    if(!strcasecmp(topic,"UNSUBSCRIBE"))return "UNSUBSCRIBE <channel>: stop notices; keeps existing archive access. E.g. UNSUBSCRIBE Family.";
    if(!strcasecmp(topic,"CHECK"))return "Allow basic telemetry for MeshBot in your contact settings, then DM CHECK. No GPS or Remote CLI needed. Repeat after bot restart.";
    if(!strcasecmp(topic,"JOIN"))return "JOIN: register for DM recovery or request approval. Favorites are automatic. Raw replay is experimental; check MAIL for status.";
    if(!strcasecmp(topic,"MAIL"))return "MAIL: cached DM counts; MAIL RETRY / REPLAY / RESEND: routed recovery; MAIL PULL/AUTO. INBOX: stored pages. HELP PAGER.";
    if(!strcasecmp(topic,"STATUS"))return "STATUS: view authorized archives and estimated missed counts. STATUS <slot> continues a long list. E.g. STATUS 10.";
    if(!strcasecmp(topic,"CHANNELS"))return "CHANNELS: list standard hashtag archives after registration. CHANNELS <slot> continues. Private archives appear in STATUS if authorized.";
    if(!strcasecmp(topic,"STOP"))return "STOP: cancel your active retrieval. Already queued packets may arrive. CATCHUP keeps ACKed progress; LAST does not track progress.";
    if(!strcasecmp(topic,"LEAVE"))return "LEAVE: remove community DM registration. Private archive permissions are separate; priority users contact the admin.";
    if(!strcasecmp(topic,"PING"))return "PING: request a short reply to check connectivity. A missing reply may mean the bot is busy or unreachable.";
    return "Unknown help topic. Send HELP for the command list, then HELP <command>.";
  }
  // Return true only for commands consumed by the bot. Unknown DMs retain normal handling.
  // v0.4.1 transient request layer; existing archive and recovery records unchanged.
  static constexpr int CVQ=6, CVCTX=12, CVLOG=20;
  struct CVRequest { bool used=false,local=false; uint8_t key[32]{}; uint32_t at=0,order=0; char text[MAX_TEXT_LEN+1]{}; } cvRequests[CVQ]{};
  struct CVContext { bool used=false,requested=false; uint8_t key[32]{},channelKey[16]{}; uint32_t touched=0,last=0,channelAt=0; int slot=-1; bool catchup=false; } cvContexts[CVCTX]{};
  struct CVEvent { uint32_t at; uint8_t a,b; const char* reason; bool error; } cvEvents[CVLOG]{};
  unsigned cvHead=0,cvCount=0,cvOrder=0,cvStreak=0;
  uint32_t cvQueued=0,cvFull=0,cvExpired=0,cvUnknown=0;
  uint64_t cvScope=0;
  void cvEvent(const uint8_t* k,const char* reason,bool error=false){auto& e=cvEvents[cvHead];e.at=millis();e.a=k?k[0]:0;e.b=k?k[1]:0;e.reason=reason;e.error=error;cvHead=(cvHead+1)%CVLOG;if(cvCount<CVLOG)cvCount++;}
  const uint8_t* cvJobKey(){return job.user<0?job.probeKey:cfg.users[job.user].key;}
  int cvPending() const {int n=0;for(auto& r:cvRequests)n+=r.used;return n;}
  CVContext& cvContext(const uint8_t* k){int victim=0;uint32_t now=millis();for(int i=0;i<CVCTX;i++){auto& x=cvContexts[i];if(x.used&&!memcmp(x.key,k,32)){x.touched=now;return x;}if(!x.used){victim=i;continue;}if(cvContexts[victim].used&&now-x.touched>now-cvContexts[victim].touched)victim=i;}auto& x=cvContexts[victim];x=CVContext{};x.used=true;x.touched=now;memcpy(x.key,k,32);return x;}
  bool cvPriority(const uint8_t* k){return recovery.serviceRole(k)==3||recovery.isAdmin(k);}
  void cvReply(const uint8_t* k,const char* text){if(recovery.serviceRole(k)<2&&userFor(k)<0&&!recovery.isAdmin(k)){probeUsed=true;lastProbe=millis();}one(-1,text);memcpy(job.probeKey,k,32);cvEvent(k,"response queued");}
  void cvScopedReply(int u,const uint8_t* k,const char* text,uint64_t scope){if(u<0||!scope){cvReply(k,text);return;}one(u,text);memcpy(job.probeKey,k,32);cvScope=scope;cvEvent(k,"response queued");}
  bool cvContextValid(MyMesh& m,int u,CVContext& x){return x.slot>=0&&millis()-x.channelAt<600000&&access(m,u,x.slot)&&!memcmp(x.channelKey,cfg.ch[x.slot].key,16);}
  void cvRemember(CVContext& x,int c,bool catchup){x.slot=c;x.channelAt=millis();x.catchup=catchup;memcpy(x.channelKey,cfg.ch[c].key,16);}
  void cvEnqueue(const ContactInfo& from,const char* text,bool local){auto k=from.id.pub_key;int free=-1;for(int i=0;i<CVQ;i++){auto& r=cvRequests[i];if(r.used&&!memcmp(r.key,k,32)){cvEvent(k,"already queued; retry later",true);dropped++;return;}if(!r.used&&free<0)free=i;}if(free<0||(!cvPriority(k)&&cvPending()>=CVQ-2)){cvFull++;dropped++;cvEvent(k,"queue full; retry later",true);return;}auto& r=cvRequests[free];r=CVRequest{};r.used=true;r.local=local;r.at=millis();r.order=++cvOrder;memcpy(r.key,k,32);strncpy(r.text,text,MAX_TEXT_LEN);cvQueued++;cvEvent(k,"request queued");}
  bool cvNeedsProbe(const uint8_t* k,const char* text){char v[16]{},a[32]{};sscanf(text,"%15s %31s",v,a);auto p=BotLanguage::parse(text);return userFor(k)<0||!strcasecmp(v,"CHECK")||!strcasecmp(v,"JOIN")||!strcasecmp(v,"MAIL")||!strcasecmp(v,"LEAVE")||!strcasecmp(v,"YES")||!strcasecmp(v,"NO")||!strcasecmp(v,"PENDING")||!strcasecmp(v,"CHANNELS")||(!strcasecmp(v,"SUBSCRIBE")&&(!strcasecmp(a,"DM")||a[0]=='#'))||p.intent==BotLanguage::JOIN||p.intent==BotLanguage::MAIL||p.intent==BotLanguage::RETRY;}
  static bool cvExact(const char* cmd){for(auto s:{"PING","HELP","JOIN","MAIL","LEAVE","CHECK","YES","NO","PENDING","STATUS","LAST","CATCHUP","SUBSCRIBE","UNSUBSCRIBE","STOP","CHANNELS","BACKLOG","GROUPS","INFO","MORE"})if(!strcasecmp(cmd,s))return true;return false;}
  void cvStatus(MyMesh& m,const ContactInfo& from,int u,bool groups){char b[MAX_TEXT_LEN+1]{};auto k=from.id.pub_key;if(!groups){char dm[MAX_TEXT_LEN+1]{};if(recovery.serviceRole(k)>=2&&recovery.command(from,"MAIL",dm,false))snprintf(b,sizeof(b),"%.80s",dm);else snprintf(b,sizeof(b),"DM: %s.",recovery.serviceRole(k)==1?"approval pending":"JOIN to register");}else strcpy(b,"Authorized archives:");size_t used=strlen(b);uint64_t scope=0;bool any=false;for(int c=0;c<CH;c++)if(access(m,u,c)){char label[48],entry[72];channelLabel(m,c,label,sizeof(label));if(groups)snprintf(entry,sizeof(entry)," %s;",label);else if(cfg.users[u].notify&channelBit(c))snprintf(entry,sizeof(entry)," %s:%lu est;",label,(unsigned long)backlog(m,u,c));else snprintf(entry,sizeof(entry)," %s:not subscribed;",label);if(used+strlen(entry)+18>=sizeof(b)){strncat(b," More: STATUS",sizeof(b)-strlen(b)-1);break;}memcpy(b+used,entry,strlen(entry)+1);used+=strlen(entry);scope|=channelBit(c);any=true;}if(!any)strncat(b,groups?" none. CHANNELS lists hashtags.":" No channel estimates.",sizeof(b)-strlen(b)-1);cvScopedReply(u,k,b,scope);}
  // Wrapper handles rate limits, conversational translation and safe outcomes. The original dispatcher remains the authority for all existing operations.
  static const char* aliases60(const char* s,char* out){
    if(!strcasecmp(s,"MAIL REPLAY")||!strcasecmp(s,"MAIL RESEND")||!strcasecmp(s,"REPLAY MAIL")||!strcasecmp(s,"REPLAY")||!strcasecmp(s,"RESEND DMS"))return "MAIL RETRY";
    if(!strcasecmp(s,"CONTINUE")||!strcasecmp(s,"NEXT BATCH"))return "MORE";
    if(!strcasecmp(s,"CANCEL")||!strcasecmp(s,"ENOUGH"))return "STOP";
    const char* a=nullptr;if(!strncasecmp(s,"CATCH UP ",9))a=s+9;else if(!strncasecmp(s,"SYNC ",5))a=s+5;else if(!strncasecmp(s,"CATCH-UP ",9))a=s+9;
    if(a&&!strncasecmp(a,"on ",3))a+=3;
    if(a&&strlen(a)<=MAX_TEXT_LEN-8){snprintf(out,MAX_TEXT_LEN+1,"CATCHUP %s",a);return out;}
    if(!strcasecmp(s,"SYNC")||!strcasecmp(s,"CATCH UP")||!strcasecmp(s,"CATCH-UP"))return "MORE";
    if(!strcasecmp(s,"HELP SYNC")||!strcasecmp(s,"HELP CATCH UP"))return "HELP CATCHUP";
    if(!strcasecmp(s,"HELP REPLAY"))return "HELP MAIL";
    return s;
  }
  bool dm(MyMesh& m,const ContactInfo& from,const char* text,bool local=false){
    char alias60[MAX_TEXT_LEN+1]{};text=aliases60(text,alias60);
    if(!init()||!cfg.enabled)return false;recovery.sync(m);syncPolicy(m,true);if(!ready)return false;
    auto k=from.id.pub_key;recovery.heard(k,local,idleMs,local?0:DMRecovery::contactHops61(from));pager60.heard(k);dms++;int u=userFor(k);if(u>=0)activity(m,u);
    char verb[16]{},tail;if(sscanf(text,"%15s",verb)!=1)return false;
    if(!strcasecmp(verb,"STOP")&&sscanf(text,"%15s %c",verb,&tail)==1){for(auto& r:cvRequests)if(r.used&&!memcmp(r.key,k,32))r.used=false;if(job.active&&!memcmp(cvJobKey(),k,32)){job.active=false;cvEvent(k,"stopped by user");}return true;}
    auto parsed=BotLanguage::parse(text);bool exact=cvExact(verb)||BotPager::recognized(text);
    if(!exact&&parsed.intent==BotLanguage::UNKNOWN&&!strchr(text,'?')&&strncasecmp(text,"please ",7)&&strncasecmp(text,"can you ",8)){cvUnknown++;cvEvent(k,"ordinary text ignored");return false;}
    cvEvent(k,"request received");auto& x=cvContext(k);uint32_t now=millis();
    if(job.active||cvPending()||(x.requested&&now-x.last<15000)||(probeUsed&&now-lastProbe<30000&&cvNeedsProbe(k,text))||(u>=0&&state[u].lastRequest&&now-state[u].lastRequest<15000)){cvEnqueue(from,text,local);return true;}
    x.requested=true;x.last=now;cvDispatch(m,from,text,local);return true;
  }
  void cvDispatch(MyMesh& m,const ContactInfo& from,const char* text,bool local){
    const uint8_t* k=from.id.pub_key;
    if(BotPager::recognized(text)){char msg[MAX_TEXT_LEN+1]{};uint32_t id=0;if(pager60.command(m,recovery,from,text,msg,id)){cvReply(k,msg);job.pagerId=id;return;}}
    int u=userFor(k);if(u<0)u=policyUser(m,k);auto& x=cvContext(k);char verb[16]{},arg[32]{},extra[16]{},tail;int fields=sscanf(text,"%15s %31s %15s %c",verb,arg,extra,&tail);char normalized[MAX_TEXT_LEN+1]{};bool exact=cvExact(verb);auto p=BotLanguage::parse(text);using L=BotLanguage;
    if(!exact||(!strcasecmp(verb,"MORE")&&fields>1&&p.intent==L::MORE)){if(p.invalid||p.count>historyMax){cvReply(k,"Requested count exceeds history limit. Ask HELP.");cvEvent(k,"invalid count",true);return;}
      switch(p.intent){case L::PING:strcpy(normalized,"PING");break;case L::HELP:strcpy(normalized,"HELP");break;case L::JOIN:strcpy(normalized,"JOIN");break;case L::MAIL:strcpy(normalized,"MAIL");break;case L::RETRY:strcpy(normalized,"MAIL RETRY");break;case L::INFO:strcpy(normalized,"INFO");break;case L::GROUPS:strcpy(normalized,"GROUPS");break;case L::BACKLOG:
        if(p.channel[0]||p.relative){int c=p.channel[0]?resolveSlot(m,p.channel):(cvContextValid(m,u,x)?x.slot:-1);if(!access(m,u,c)){cvReply(k,p.channel[0]?"Archive unavailable or not authorized.":"Which group? Ask GROUPS or include its name.");cvEvent(k,"archive denied",true);return;}if(!(cfg.users[u].notify&channelBit(c))){cvReply(k,"No subscription estimate. Use SUBSCRIBE or LAST for authorized history.");return;}cvRemember(x,c,true);char b[100];snprintf(b,sizeof(b),"%lu potentially missed. Ask MORE for catch-up.",(unsigned long)backlog(m,u,c));cvScopedReply(u,k,b,channelBit(c));return;}strcpy(normalized,"BACKLOG");break;
      case L::MORE:strcpy(normalized,"MORE");break;case L::LAST:case L::CATCHUP:{int c=p.channel[0]?resolveSlot(m,p.channel):-1;if(!p.channel[0]&&cvContextValid(m,u,x))c=x.slot;if(!access(m,u,c)){cvReply(k,p.channel[0]?"Archive unavailable or not authorized.":"Which group? Ask GROUPS or include its name.");cvEvent(k,"archive unavailable",true);return;}snprintf(normalized,sizeof(normalized),"%s %d %d",p.intent==L::LAST?"LAST":"CATCHUP",c,p.count?p.count:historyDefault);break;}
      default:cvUnknown++;cvReply(k,"I didn't understand. Ask HELP, Did I miss anything?, or GROUPS.");cvEvent(k,"unknown intent",true);return;}
      text=normalized;fields=sscanf(text,"%15s %31s %15s %c",verb,arg,extra,&tail);
    }
    if(!strcasecmp(verb,"INFO")&&fields==1){cvReply(k,"I cache heard encrypted DMs for registered stations; replay is experimental; learned routes supported. Channel archives need access. Delivery not guaranteed.");return;}
    if(!strcasecmp(verb,"BACKLOG")&&fields==1){cvStatus(m,from,u,false);return;}
    if(!strcasecmp(verb,"GROUPS")&&fields==1){cvStatus(m,from,u,true);return;}
    
    if(!strcasecmp(verb,"MORE")&&fields==1){if(!cvContextValid(m,u,x)){cvReply(k,"Which group? Ask CATCHUP with a group name first.");return;}if(!x.catchup){cvReply(k,"LAST shows recent messages. Ask CATCHUP for missed messages.");return;}snprintf(normalized,sizeof(normalized),"CATCHUP %d %d",x.slot,historyDefault);text=normalized;fields=sscanf(text,"%15s %31s %15s %c",verb,arg,extra,&tail);}
    bool hist=!strcasecmp(verb,"LAST")||!strcasecmp(verb,"CATCHUP");if(hist){if(fields<2||fields>3){cvReply(k,"Use LAST or CATCHUP followed by a group and optional count.");cvEvent(k,"invalid history request",true);return;}if(fields==3){char* end;long n=strtol(extra,&end,10);if(*end||n<1||n>2147483647L){cvReply(k,"Invalid count; use a positive number.");cvEvent(k,"invalid count",true);return;}}int c=resolveSlot(m,arg);if(access(m,u,c))cvRemember(x,c,!strcasecmp(verb,"CATCHUP"));}
    if(!cvLegacyDM(m,from,text,local)){cvReply(k,"Invalid request, not registered, or access denied. Ask HELP or JOIN.");cvEvent(k,"request rejected",true);return;}
    if(job.active){const char* t=job.text[0];if(!strcasecmp(verb,"SUBSCRIBE")&&job.slot>=0&&job.user>=0&&access(m,job.user,job.slot)&&!strncmp(t,"Subscribed to ",14))cvRemember(x,job.slot,true);bool err=job.count==1&&(!strncmp(t,"Archive unavailable",19)||strstr(t,"disabled by the operator")||strstr(t,"capture is disabled")||strstr(t,"direct link")||strstr(t,"No eligible packets")||strstr(t,"Save failed")||strstr(t,"Registration closed")||strstr(t,"Send JOIN")||strstr(t,"quota reached")||strstr(t,"Unknown request"));cvEvent(k,err?"request denied or unavailable":"legacy response queued",err);}else{cvReply(k,"Request could not be completed. Try again later; operator can check logs.");cvEvent(k,"legacy request no response",true);}
  }
  void cvDispatchPending(MyMesh& m){if(job.active)return;uint32_t now=millis();int hi=-1,lo=-1;for(int i=0;i<CVQ;i++){auto& r=cvRequests[i];if(!r.used)continue;if(now-r.at>=180000){r.used=false;cvExpired++;cvEvent(r.key,"request expired",true);continue;}auto& x=cvContext(r.key);int u=userFor(r.key);if((x.requested&&now-x.last<15000)||(probeUsed&&now-lastProbe<30000&&cvNeedsProbe(r.key,r.text))||(u>=0&&state[u].lastRequest&&now-state[u].lastRequest<15000))continue;int& pos=cvPriority(r.key)?hi:lo;if(pos<0||(int32_t)(r.order-cvRequests[pos].order)<0)pos=i;}int i=hi>=0&&(lo<0||cvStreak<2)?hi:lo;if(i<0)return;auto r=cvRequests[i];cvRequests[i].used=false;auto* c=m.lookupContactByPubKey(r.key,32);if(!c){cvEvent(r.key,"queued contact missing",true);return;}if(i==hi)cvStreak++;else cvStreak=0;auto& x=cvContext(r.key);x.requested=true;x.last=now;cvDispatch(m,*c,r.text,r.local&&now-r.at<120000);}
  bool cvCLI(const char* cmd,char* reply){if(!strcmp(cmd,"bot stats")){snprintf(reply,150,"queued %lu full %lu expired %lu unknown %lu pending %d/%d tx %lu ack %lu timeout %lu",(unsigned long)cvQueued,(unsigned long)cvFull,(unsigned long)cvExpired,(unsigned long)cvUnknown,cvPending(),CVQ,(unsigned long)tx,(unsigned long)acks,(unsigned long)timeouts);return true;}
    bool err=!strncmp(cmd,"bot errors",10);bool log=!strncmp(cmd,"bot log",7);if(strcmp(cmd,"bot last")&&!err&&!log)return false;const char* a=err?cmd+10:log?cmd+7:"";int idx=0;char tail;if(*a&&(*a!=' '||sscanf(a," %d %c",&idx,&tail)!=1||idx<0||idx>=CVLOG)){strcpy(reply,"Use bot log/errors [0-19]");return true;}int seen=0;for(unsigned i=0;i<cvCount;i++){auto& e=cvEvents[(cvHead+CVLOG-1-i)%CVLOG];if(err&&!e.error)continue;if(seen++==idx){snprintf(reply,150,"%d: %lus ago [%02X%02X] %s",idx,(unsigned long)((millis()-e.at)/1000),e.a,e.b,e.reason);return true;}}strcpy(reply,"No matching event");return true;}

  bool cvLegacyDM(MyMesh& m,const ContactInfo& from,const char* text,bool local){
    int u=userFor(from.id.pub_key);
    char cmd[16]{}, channelToken[32]{};int n=historyDefault;char tail;int fields=sscanf(text,"%15s %31s %d %c",cmd,channelToken,&n,&tail);int c=resolveSlot(m,channelToken);
    if(fields<1)return false;
    bool dmService=!strcasecmp(cmd,"CHECK")||!strcasecmp(cmd,"JOIN")||!strcasecmp(cmd,"LEAVE")||!strcasecmp(cmd,"MAIL")||!strcasecmp(cmd,"YES")||!strcasecmp(cmd,"NO")||!strcasecmp(cmd,"PENDING")||(!strcasecmp(cmd,"SUBSCRIBE")&&!strcasecmp(channelToken,"DM"));
    if(dmService){if(job.active||(probeUsed&&millis()-lastProbe<15000)){dropped++;return true;}char b[MAX_TEXT_LEN+1]{};if(!recovery.command(from,text,b,local))return false;if(!strcmp(b,"DM recovery registered. Allow basic telemetry for MeshBot and send CHECK for enhanced recovery. MAIL; LEAVE."))strcpy(b,"Welcome! registered. I cache heard encrypted DMs; replay experimental. INFO, BACKLOG, GROUPS, CHECK (basic telemetry), LEAVE. No guarantee.");probeUsed=true;lastProbe=millis();one(-1,b);memcpy(job.probeKey,from.id.pub_key,32);return true;}

    if(!strcasecmp(cmd,"STOP")&&fields==1){if(job.active&&((job.user>=0&&job.user==u)||(job.user<0&&!memcmp(job.probeKey,from.id.pub_key,32)))){job.active=false;}return true;}
    if(!strcasecmp(cmd,"CHANNELS")&&(fields==1||fields==2)&&recovery.serviceRole(from.id.pub_key)>=2){if(job.active||(probeUsed&&millis()-lastProbe<15000)){dropped++;return true;}int first=0;if(fields==2){char* end;long q=strtol(channelToken,&end,10);if(*end||q<0||q>=CH)return true;first=q;}char b[MAX_TEXT_LEN+1]="Hashtag archives:";size_t used=strlen(b);for(int i=first;i<CH;i++)if(publicHashtag(m,i)&&allowedChannel(m,i)){char label[48];channelLabel(m,i,label,sizeof(label));if(used+strlen(label)+25>=sizeof(b)){snprintf(b+used,sizeof(b)-used," More: CHANNELS %d",i);break;}used+=snprintf(b+used,sizeof(b)-used," %s;",label);}probeUsed=true;lastProbe=millis();one(-1,b);memcpy(job.probeKey,from.id.pub_key,32);return true;}
    if(strcasecmp(cmd,"HELP")&&strcasecmp(cmd,"PING")&&strcasecmp(cmd,"STATUS")&&strcasecmp(cmd,"LAST")&&strcasecmp(cmd,"CATCHUP")&&strcasecmp(cmd,"SUBSCRIBE")&&strcasecmp(cmd,"UNSUBSCRIBE"))return false;
    commands++;
    if(u<0&&(!strcasecmp(cmd,"STATUS")||!strcasecmp(cmd,"SUBSCRIBE")||!strcasecmp(cmd,"UNSUBSCRIBE")||!strcasecmp(cmd,"LAST")||!strcasecmp(cmd,"CATCHUP")))u=policyUser(m,from.id.pub_key);
    bool selfAdded=false, newlyCreated=false;
    if(!strcasecmp(cmd,"SUBSCRIBE")&&fields==2&&hashtag(channelToken)&&!access(m,u,c)&&autoChannel){if(job.active||(probeUsed&&millis()-lastProbe<15000)||(u>=0&&state[u].lastRequest&&millis()-state[u].lastRequest<15000)){dropped++;return true;}char error[MAX_TEXT_LEN+1]="Archive unavailable or not authorized.";newlyCreated=c<0;if(!selfSubscribe(m,from,channelToken,u,c,error)){probeUsed=true;lastProbe=millis();one(-1,error);memcpy(job.probeKey,from.id.pub_key,32);return true;}selfAdded=true;}
    if(u<0){
      if(!strcasecmp(cmd,"STATUS")&&fields==1&&recovery.serviceRole(from.id.pub_key)>=2){if(job.active||(probeUsed&&millis()-lastProbe<15000)){dropped++;return true;}probeUsed=true;lastProbe=millis();one(-1,"DM recovery registered. No channel archives yet. CHANNELS; SUBSCRIBE #hashtag; MAIL.");memcpy(job.probeKey,from.id.pub_key,32);return true;}
      if((!strcasecmp(cmd,"PING")&&fields==1)||(!strcasecmp(cmd,"HELP")&&(fields==1||fields==2))){
        if(job.active||(probeUsed&&millis()-lastProbe<30000)){dropped++;return true;}
        probeUsed=true;lastProbe=millis();one(-1,!strcasecmp(cmd,"PING")?"MeshBot v0.4.1 online.":helpTopic(channelToken));memcpy(job.probeKey,from.id.pub_key,32);return true;
      }
      denied++;return false; // no disclosure or RF response for unregistered history requests
    }
    if(job.active){dropped++;return true;} // bounded, no busy reply storm; retry later
    uint32_t now=millis(); if(!selfAdded&&state[u].lastRequest && now-state[u].lastRequest<15000){dropped++;return true;} state[u].lastRequest=now;
    if(!strcasecmp(cmd,"HELP")){one(u,fields<=2?helpTopic(channelToken):"Use HELP or HELP <command>.");return true;}
    if(!strcasecmp(cmd,"PING")){one(u,"MeshBot online.");return true;}
    if(!strcasecmp(cmd,"STATUS")){
      int first=0; if(fields!=1){char* end=nullptr;long v=strtol(channelToken,&end,10);if(fields!=2||!end||*end||v<0||v>=CH){one(u,"Use STATUS or STATUS <slot 0-39>.");return true;}first=(int)v;}
      char b[MAX_TEXT_LEN+1]="Archives (missed):";size_t used=strlen(b);int next=-1;
      for(int i=first;i<CH;i++)if(access(m,u,i)){char label[48],entry[72];channelLabel(m,i,label,sizeof(label));
        snprintf(entry,sizeof(entry)," %s:%lu;",label,(unsigned long)backlog(m,u,i));size_t len=strlen(entry);
        if(used+len+22>=sizeof(b)){next=i;break;}memcpy(b+used,entry,len+1);used+=len;}
      if(next>=0)snprintf(b+used,sizeof(b)-used," More: STATUS %d",next);
      else if(used==strlen("Archives (missed):"))snprintf(b+used,sizeof(b)-used," none");
      one(u,b);return true;}
    if(fields<2||fields>3||!access(m,u,c)){denied++;one(u,"Archive unavailable or not authorized.");return true;}
    if(!strcasecmp(cmd,"SUBSCRIBE")||!strcasecmp(cmd,"UNSUBSCRIBE")){
      if(fields!=2){one(u,"Use SUBSCRIBE or UNSUBSCRIBE <channel>.");return true;}
      bool on=!strcasecmp(cmd,"SUBSCRIBE"); if(on&&publicHashtag(m,c)&&!(cfg.users[u].notify&channelBit(c))&&recovery.serviceRole(from.id.pub_key)>=2){int quota=0;for(int i=0;i<CH;i++)if((cfg.users[u].notify&channelBit(i))&&publicHashtag(m,i))quota++;if(quota>=(recovery.serviceRole(from.id.pub_key)==3?10:3)){one(u,"Hashtag subscription quota reached. UNSUBSCRIBE first.");return true;}}if(on)cfg.users[u].notify|=channelBit(c);else cfg.users[u].notify&=~channelBit(c);
      state[u].from[c]=state[u].to[c]=0; snapshot(m,u);state[u].seen=true;state[u].last=millis(); if(save()){saveCursor(m,u);char b[MAX_TEXT_LEN+1],label[48],arg[32];channelLabel(m,c,label,sizeof(label));channelArg(m,c,arg,sizeof(arg));
        if(on&&newlyCreated)snprintf(b,sizeof(b),"Subscribed to %s. Archive starts now. CATCHUP %s or LAST %s.",label,arg,arg);
        else if(on)snprintf(b,sizeof(b),"Subscribed to %s. Use CATCHUP %s or LAST %s %u.",label,arg,arg,historyDefault);
        else snprintf(b,sizeof(b),"Unsubscribed from %s. History access unchanged.",label);
        one(u,b,c);}return true;
    }
    if(n<1)n=1;if(n>historyMax)n=historyMax;history(m,u,c,n,!strcasecmp(cmd,"CATCHUP"));return true;
  }
  ContactInfo* ack(MyMesh& m,const uint8_t* data){
    if(!init()||!cfg.enabled)return nullptr;syncPolicy(m,true);
    if(!job.active||!job.waiting||!job.ack||memcmp(data,&job.ack,4))return nullptr;
    ContactInfo* p=m.lookupContactByPubKey(job.user<0?job.probeKey:cfg.users[job.user].key,32);if(!p)return nullptr;
    acks++;cvEvent(p->id.pub_key,"response ACK received"); recovery.confirmed(p->id.pub_key);if(job.pagerId)pager60.ack(job.pagerId,p->id.pub_key);
    if(job.user>=0){State& s=state[job.user]; if(job.notice){s.pendingNotice=false;s.lastNotice=millis();}
    if(job.slot>=0&&job.delivered[job.pos]){
      int c=job.slot;uint32_t q=job.delivered[job.pos];
      // Acknowledge the newest end only. If activity extended the range during
      // delivery, preserve the new records; a later catch-up may repeat some.
      if(s.from[c]&&q>=s.from[c]&&q<=s.to[c]){
        bool contiguous=true;Record r;uint32_t top=s.to[c];
        for(uint32_t k=top;k>q;k--)if(k>=oldest(c)&&read(c,k,r)){contiguous=false;break;}
        if(contiguous){s.to[c]=q-1;if(s.to[c]<s.from[c]||s.to[c]<oldest(c))s.from[c]=s.to[c]=0;saveCursor(m,job.user);}
      }
    }}
    job.waiting=false;job.ack=0;job.pos++;job.next=millis()+5000;if(job.pos>=job.count){int u=job.user,c=job.slot;bool summary=job.catchup;job.active=false;if(summary&&u>=0&&c>=0&&backlog(m,u,c)){char b[MAX_TEXT_LEN+1],arg[32];channelArg(m,c,arg,sizeof(arg));snprintf(b,sizeof(b),"%lu more possibly missed in %s. CATCHUP %s",(unsigned long)backlog(m,u,c),arg,arg);one(u,b,c);}}return p;
  }
  template<class Clock> void loop(MyMesh& m,Clock timestamp,bool busy,bool connected=false){
    if(!init()||!cfg.enabled)return;recovery.sync(m);syncPolicy(m);if(!ready)return;uint32_t now=millis();
    rfBlocked=busy;bleBlocked=connected&&!allowBLE;
    if(job.active&&job.waiting){recovery.presenceTick(m,true);if(due(now,job.deadline)){cvEvent(cvJobKey(),"ACK timeout; delivery unconfirmed",true);if(job.notice)state[job.user].lastNotice=now;job.active=false;errors++;timeouts++;}return;}
    if(recovery.presenceTick(m,rfBlocked||bleBlocked||job.active))return;
    if(rfBlocked||bleBlocked)return; // respect RF queue; BLE pause optional
    cvDispatchPending(m);
    if(!job.active){char msg[MAX_TEXT_LEN+1]{};uint8_t k[32];uint32_t id=0;if(pager60.nextPage(m,recovery,k,msg,id)){one(-1,msg);memcpy(job.probeKey,k,32);job.pagerId=id;}}
    if(!job.active){char notice[MAX_TEXT_LEN+1]{};uint8_t key[32];if(recovery.notice(m,key,notice,tzMinutes)){one(-1,notice);memcpy(job.probeKey,key,32);}}
    if(!job.active){for(int u=0;u<USERS;u++){State& s=state[u];if(!s.pendingNotice||!cfg.users[u].notify||!s.seen||now-s.last>=idleMs||(s.lastNotice&&now-s.lastNotice<cooldownMs))continue;
      int channels=0,last=-1;for(int c=0;c<CH;c++)if(backlog(m,u,c)){channels++;last=c;}
      if(channels){char b[MAX_TEXT_LEN+1]="Possibly missed:";size_t used=strlen(b);
        if(channels==1){char label[48],arg[32];channelLabel(m,last,label,sizeof(label));channelArg(m,last,arg,sizeof(arg));
          snprintf(b,sizeof(b),"Possibly missed: %s: %lu. CATCHUP %s",label,(unsigned long)backlog(m,u,last),arg);
        }else{int omitted=0;for(int c=0;c<CH;c++){uint32_t count=backlog(m,u,c);if(!count)continue;char label[48],entry[72];channelLabel(m,c,label,sizeof(label));snprintf(entry,sizeof(entry)," %s:%lu;",label,(unsigned long)count);size_t len=strlen(entry);
          if(used+len+48>=sizeof(b)){omitted++;continue;}memcpy(b+used,entry,len+1);used+=len;}
          if(omitted)snprintf(b+used,sizeof(b)-used," +%d more. STATUS; CATCHUP <slot>",omitted);
          else snprintf(b+used,sizeof(b)-used," CATCHUP <name or slot>");}
        one(u,b,-1,true);notices++;break;}s.pendingNotice=false;}}
    if(!job.active||!due(now,job.next)||!due(now,nextTx))return;
    syncPolicy(m,true);if(!ready||!job.active)return;
    if(job.user>=0&&(!effective(job.user)||(job.slot>=0&&!access(m,job.user,job.slot)))){cvEvent(cvJobKey(),"archive access changed",true);job.active=false;denied++;return;}
    if(job.pagerId&&!pager60.validDelivery(m,recovery,job.pagerId,job.probeKey)){job.active=false;return;}
    if(cvScope){bool ok=job.user>=0&&!memcmp(job.probeKey,cfg.users[job.user].key,32);for(int i=0;ok&&i<CH;i++)if((cvScope&channelBit(i))&&!access(m,job.user,i))ok=false;if(!ok){cvEvent(job.probeKey,"listing access changed",true);job.active=false;denied++;return;}}
    ContactInfo* p=m.lookupContactByPubKey(job.user<0?job.probeKey:cfg.users[job.user].key,32);if(!p){cvEvent(cvJobKey(),"recipient contact missing",true);job.active=false;noContact++;return;}
    uint32_t timeout=0,a=0;int result=m.sendMessage(*p,timestamp(),0,job.text[job.pos],a,timeout);nextTx=now+10000;
    if(result==MSG_SEND_FAILED||!a){cvEvent(cvJobKey(),"send initiation failed",true);if(job.notice)state[job.user].lastNotice=now;job.active=false;errors++;sendFail++;return;}
    tx++;cvEvent(cvJobKey(),"response transmitted; awaiting ACK");job.ack=a;job.waiting=true;job.deadline=now+timeout+2000;
  }
  // Classify exact commands before dispatch. Unknown and destructive commands fail closed.
  static bool remoteIndexed(const char* cmd,const char* base,int max){
    size_t n=strlen(base); if(strncmp(cmd,base,n)||cmd[n]!=' '||!cmd[n+1])return false;
    const char* p=cmd+n+1; unsigned x=0; for(;*p;p++){if(*p<'0'||*p>'9')return false;x=x*10+(*p-'0');if(x>=(unsigned)max)return false;}return true;
  }
  static ContactInfo* contactByName(MyMesh& m,const char* token){uint8_t key[32];if(parseKey(token,key))return m.lookupContactByPubKey(key,32);auto it=m.startContactsIterator();ContactInfo c;int count=0;while(it.hasNext(&m,c))if(c.type==ADV_TYPE_CHAT&&!strcasecmp(c.name,token)){memcpy(key,c.id.pub_key,32);count++;}return count==1?m.lookupContactByPubKey(key,32):nullptr;}
  bool contactCLI(MyMesh& m,const char* command,char* out){
    if(!strcmp(command,"bot contacts")||!strcmp(command,"bot favorites")||!strncmp(command,"bot contacts ",13)||!strncmp(command,"bot favorites ",14)){bool fav=!strncmp(command,"bot favorites",13);const char* arg=command+(fav?13:12);int start=0;if(*arg){char x;if(sscanf(arg," %d %c",&start,&x)!=1||start<0){strcpy(out,"Use nonnegative list offset");return true;}}auto it=m.startContactsIterator();ContactInfo c;int i=0;size_t used=0;out[0]=0;while(it.hasNext(&m,c)){if(c.type!=ADV_TYPE_CHAT||(fav&&!c.isFav()))continue;if(i++<start)continue;char item[52];snprintf(item,sizeof(item),"%.25s [%02X%02X]%s; ",c.name,c.id.pub_key[0],c.id.pub_key[1],c.isFav()?"*":"");if(used+strlen(item)>112){snprintf(out+used,150-used,"next %d",i-1);return true;}strcpy(out+used,item);used+=strlen(item);}if(!used)strcpy(out,"No contacts in range");return true;}
    if(!strncmp(command,"bot favorite ",13)){char token[65]{},mode[8]{};const char* startName=command+13;const char* sep=strrchr(startName,' ');if(!sep||sep==startName||sep-startName>64||strlen(sep+1)>7||(strcmp(sep+1,"on")&&strcmp(sep+1,"off"))){strcpy(out,"Use bot favorite <name/full key> on/off");return true;}memcpy(token,startName,sep-startName);strcpy(mode,sep+1);auto* c=contactByName(m,token);if(!c||c->type!=ADV_TYPE_CHAT){strcpy(out,"Unknown/ambiguous companion; use full key");return true;}if(!strcmp(mode,"on"))c->flags|=1;else c->flags&=~1;m.meshbotSaveContacts();recovery.sync(m,true);syncPolicy(m,true);strcpy(out,"Favorite updated");return true;}
    return false;
  }
  // v0.5.8: exact confirmation required for sensitive remote DM writes.
  static const char* confirmedRemoteDM58(const char* cmd){
    if(!strcmp(cmd,"bot dm replay on confirm"))return "bot dm replay on";
    if(!strcmp(cmd,"bot dm capture off confirm"))return "bot dm capture off";
    return nullptr;
  }
  static int remoteAccess(const char* cmd){
    if(!strcmp(cmd,"bot dm route"))return 1;
    if(!strcmp(cmd,"bot dm route local")||!strcmp(cmd,"bot dm route auto")||!strcmp(cmd,"bot dm route pull")||!strcmp(cmd,"bot dm flood on confirm")||!strcmp(cmd,"bot dm flood off"))return 2;
    if(!strncmp(cmd,"bot dm pushhops ",16)){unsigned h;char tail;if(sscanf(cmd+16,"%u %c",&h,&tail)==1&&h<=4)return 2;}
    if(!strcmp(cmd,"bot pager status")||!strcmp(cmd,"bot dm retain"))return 1;
    if(!strcmp(cmd,"bot dm retain on")||!strcmp(cmd,"bot dm retain off"))return 2;
    if(confirmedRemoteDM58(cmd))return 2;

    if(!strcmp(cmd,"bot admins")||remoteIndexed(cmd,"bot admins",3)||!strcmp(cmd,"bot remote help"))return 1;
    if(!strncmp(cmd,"bot admin add ",14)||!strncmp(cmd,"bot admin revoke ",17))return 2;
    if(!strcmp(cmd,"bot dm favorites on")||!strcmp(cmd,"bot dm favorites off")||!strcmp(cmd,"bot dm mode legacy"))return 2;
    if(!strcmp(cmd,"bot timezone"))return 1;
    if(int net=maintenanceNetAccess(cmd))return net;

    if(int purge=DMRecovery::purgeAccess(cmd))return purge;
    if(!strcmp(cmd,"bot mode") || !strcmp(cmd,"bot net") || !strcmp(cmd,"bot net status") || !strcmp(cmd,"bot net diag") || !strcmp(cmd,"bot net mem") || !strcmp(cmd,"bot net wifi") || !strcmp(cmd,"bot net health") || !strcmp(cmd,"bot net autostart"))return 1;
    if(!strcmp(cmd,"bot mode gateway") || !strcmp(cmd,"bot mode maintenance") || !strcmp(cmd,"bot net on") || !strcmp(cmd,"bot net off") || !strcmp(cmd,"bot net sync") || !strcmp(cmd,"bot net start") || !strcmp(cmd,"bot net restart") || !strcmp(cmd,"bot net autostart on") || !strcmp(cmd,"bot net autostart off"))return 2;
    const char* reads[]={"bot","bot status","bot debug","bot queue","bot memory","bot remote","bot idle","bot cooldown","bot channels","bot users","bot dm","bot dm status","bot dm debug","bot dm pool","bot dm users","bot dm favorites","bot storage","bot history","bot autochannel","bot time","bot clock status","bot contacts","bot favorites","bot dm presence","bot dm mode","bot dm probe","bot timezone","bot stats","bot log","bot errors","bot last"};
    for(auto s:reads)if(!strcmp(cmd,s))return 1;
    if(remoteIndexed(cmd,"bot log",20)||remoteIndexed(cmd,"bot errors",20)||remoteIndexed(cmd,"bot contacts",1000)||remoteIndexed(cmd,"bot favorites",1000)||remoteIndexed(cmd,"bot channels",40)||remoteIndexed(cmd,"bot users",32)||remoteIndexed(cmd,"bot dm users",32)||remoteIndexed(cmd,"bot seen",32)||remoteIndexed(cmd,"bot slot",40))return 1;
    const char* writes[]={"bot on","bot off","bot dm sync","bot dm policy open","bot dm policy approval","bot dm policy closed","bot dm capture on","bot dm replay off","bot names on","bot names off","bot ble on","bot ble off","bot autochannel on","bot autochannel off","bot dm probe on","bot dm probe off","bot dm mode adaptive"};
    for(auto s:writes)if(!strcmp(cmd,s))return 2;
    if(remoteIndexed(cmd,"bot dm observe",301)||remoteIndexed(cmd,"bot dm fresh",1801)||remoteIndexed(cmd,"bot dm probegap",3601)||remoteIndexed(cmd,"bot dm idle",86401)||remoteIndexed(cmd,"bot dm batch",4)||remoteIndexed(cmd,"bot idle",86401)||remoteIndexed(cmd,"bot cooldown",86401)||remoteIndexed(cmd,"bot history default",11)||remoteIndexed(cmd,"bot history max",11))return 2;
    int16_t tz;if(!strncmp(cmd,"bot timezone ",13)&&parseZone(cmd+13,tz))return 2;
    char verb[16]{},channel[32]{},arg[65]{},extra;uint8_t key[32];
    int fields=sscanf(cmd,"bot %15s %31s %64s %c",verb,channel,arg,&extra);
    if(fields==2&&(!strcmp(verb,"slot")||!strcmp(verb,"channel")))return 1;
    if(!strncmp(cmd,"bot favorite ",13)){const char* a=cmd+13;const char* z=strrchr(a,' ');if(z&&z>a&&z-a<=64&&(!strcmp(z+1,"on")||!strcmp(z+1,"off")))return 2;}
    if(fields==3){
      if(!strcmp(verb,"favorite")&&(!strcmp(arg,"on")||!strcmp(arg,"off")))return 2;
      if(!strcmp(verb,"archive")&&(!strcmp(arg,"on")||!strcmp(arg,"off")))return 2;
      if(!strcmp(verb,"channel")&&(!strcmp(arg,"favorites")||!strcmp(arg,"whitelist")||!strcmp(arg,"explicit")))return 2;
      if((!strcmp(verb,"grant")||!strcmp(verb,"revoke")))return 2;
    }
    if(!strncmp(cmd,"bot dm grant ",13)&&cmd[13]&&!strchr(cmd+13,' '))return 2;
    if(!strncmp(cmd,"bot dm revoke ",14)&&cmd[14]&&!strchr(cmd+14,' '))return 2;
    return 0;
  }
  // Called only from the authenticated onCLICommandRecv callback, never from ordinary DMs.
  bool handleRemoteCLI(MyMesh& m,const ContactInfo& from,const char* text,uint32_t sent,uint32_t utc,char* reply){
    const char* cmd=text;while(*cmd==' ')cmd++;
    const char* prefix=nullptr;if(strlen(cmd)>4&&cmd[2]=='|'){prefix=cmd;cmd+=3;}
    while(*cmd==' ')cmd++;
    if(strncmp(cmd,"bot",3)||(cmd[3]&&cmd[3]!=' '))return false;
    reply[0]=0;
    if(!init())return true;
    bool primary=from.isRemoteCLIAllowed()&&recovery.isAdmin(from.id.pub_key);
    int slot=primary?-1:delegateSlot(from.id.pub_key);
    if(!primary&&slot<0)return true;
    if(prefix){memcpy(reply,prefix,3);reply+=3;reply[0]=0;}
    if(!remoteEnabled){strcpy(reply,"Error: enable bot remote on locally");return true;}
    if(!primary&&(!strncmp(cmd,"bot admin ",10))){strcpy(reply,"Error: primary administrator only");return true;}
    // Challenge-response bootstraps the clock without trusting its current value.
    // The reply must be authenticated, recent in uptime, and bound to the admin key.
    if(!strcmp(cmd,"bot clock sync")){
      m.meshbotRandom(clockNonce,sizeof(clockNonce));memcpy(clockAdmin,from.id.pub_key,32);
      clockChallenge=true;clockChallengeUntil=millis()+120000UL;
      char hex[17];clockHex(clockNonce,hex);snprintf(reply,150,"Within 120s send: bot clock sync %s",hex);return true;
    }
    if(!strncmp(cmd,"bot clock sync ",15)){
      char hex[17];clockHex(clockNonce,hex);
      if(!clockChallenge||due(millis(),clockChallengeUntil)||memcmp(clockAdmin,from.id.pub_key,32)||strcmp(cmd+15,hex)){
        strcpy(reply,"Error: request a new bot clock sync challenge");return true;
      }
      clockChallenge=false;
      if(!plausibleUTC(sent)||sent<utc||sent<m.meshbotUTC()){strcpy(reply,"Error: admin time invalid or behind bot clock");return true;}
      if(!advanceRemote(from.id.pub_key,slot,sent,reply))return true;setClock(m,sent,reply);return true;
    }
    int access=remoteAccess(cmd);
    if(!access){strcpy(reply,"Error: local bot CLI only");return true;}
    if(access==2){
      // Sender and receiver RTC must be set; bound replays and persist a per-admin high-water mark.
      if(utc<1577836800UL||sent<1577836800UL||(int64_t)sent-(int64_t)utc>30||(int64_t)utc-(int64_t)sent>120){strcpy(reply,"Error: sync clocks; remote write timestamp stale");return true;}
      if(!advanceRemote(from.id.pub_key,slot,sent,reply))return true;
    }

    if(plausibleUTC(sent)&&plausibleUTC(utc)&&(int64_t)sent-(int64_t)utc<=30&&(int64_t)utc-(int64_t)sent<=120){pager60.heard(from.id.pub_key);if(cfg.enabled)recovery.heard(from.id.pub_key,false,idleMs,DMRecovery::contactHops61(from));}
    if(!strcmp(cmd,"bot remote help")){strcpy(reply,"DM: route auto/local/pull; pushhops 0-4; retain; replay on confirm; purge. Pager: bot pager status. Also net, mode, admins, ACL.");return true;}
    if(adminCLI(m,cmd,reply,primary?from.id.pub_key:nullptr,sent))return true;
    if(const char* confirmed=confirmedRemoteDM58(cmd))cmd=confirmed;
    // 'me' must resolve to the authenticated caller, not the configured primary.
    char selfPurge[90];if(!strcmp(cmd,"bot dm purge me confirm")){
      char hex[65];for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",from.id.pub_key[i]);
      snprintf(selfPurge,sizeof(selfPurge),"bot dm purge %s confirm",hex);cmd=selfPurge;
    }
    if(meshbotGatewayRemote(cmd,reply))return true;
    return handleBotCLI(m,cmd,reply,true);
  }
  bool handleBotCLI(MyMesh& m,const char* command,char* reply,bool remote=false){
    if(strncmp(command,"bot",3)|| (command[3] && command[3]!=' '))return false;
    if(!init()){strcpy(reply,"MeshBot config unavailable; disabled");return true;}
    recovery.sync(m);syncPolicy(m,true);if(!ready){strcpy(reply,"MeshBot config unavailable; disabled");return true;}
    if(!strcmp(command,"bot timezone")){char zone[8];meshbotOffsetLabel(tzMinutes,zone,sizeof(zone));snprintf(reply,150,"Display timezone %s; RTC and stored epochs UTC",zone);return true;}
    if(!strncmp(command,"bot timezone ",13)){int16_t tz;if(!parseZone(command+13,tz)){strcpy(reply,"Usage: bot timezone UTC or +/-HH:MM (-12:00 to +14:00)");return true;}if(prefs.putBytes("tzMinutes",&tz,sizeof(tz))!=sizeof(tz)){strcpy(reply,"Save failed");return true;}tzMinutes=tz;strcpy(reply,"OK");return true;}
    if(!strcmp(command,"bot time")||!strcmp(command,"bot clock status")){clockReport(m,reply);return true;}
    if(!strncmp(command,"bot time ",9)){uint32_t t=0;if(!parseUTC(command+9,t)){strcpy(reply,"Usage: bot time UNIX_EPOCH (UTC, 2020-2099)");return true;}setClock(m,t,reply);return true;}
    if(!strcmp(command,"bot clock sync")){strcpy(reply,"Local: bot time UNIX_EPOCH; remote: bot clock sync");return true;}
    if(!strcmp(command,"bot remote")){snprintf(reply,150,"Remote bot CLI %s; write guard %s; requires admin key + native Remote CLI",remoteEnabled?"ON":"OFF",remoteStampGood?"OK":"ERROR");return true;}
    if(!strcmp(command,"bot remote on")||!strcmp(command,"bot remote off")){uint8_t n=!strcmp(command,"bot remote on");if(prefs.putBytes("remote",&n,1)!=1){remoteEnabled=false;strcpy(reply,"Save failed; remote disabled");return true;}remoteEnabled=n;strcpy(reply,"OK");return true;}
    if(!strcmp(command,"bot memory")){
#if defined(ARDUINO_ARCH_ESP32)
      snprintf(reply,150,"Heap free %lu; min %lu; max block %lu; PSRAM free %lu bytes",(unsigned long)ESP.getFreeHeap(),(unsigned long)ESP.getMinFreeHeap(),(unsigned long)ESP.getMaxAllocHeap(),(unsigned long)ESP.getFreePsram());
#else
      strcpy(reply,"Heap diagnostics unavailable on this target");
#endif
      return true;
    }
    if(!strcmp(command,"bot storage")){char d[150];recovery.sync(m,true);recovery.storageStatus(d);snprintf(reply,150,"%.72s; FS %lu/%lu KiB; cursor errors %lu",d,(unsigned long)(SPIFFS.usedBytes()/1024),(unsigned long)(SPIFFS.totalBytes()/1024),(unsigned long)cursorErrors);return true;}
    if(!strcmp(command,"bot autochannel")){snprintf(reply,150,"Auto hashtag %s; vacant slots 10-39; quotas 3/10; no auto expiry",autoChannel?"ON":"OFF");return true;}
    if(!strcmp(command,"bot autochannel on")||!strcmp(command,"bot autochannel off")){uint8_t x=!strcmp(command,"bot autochannel on");if(prefs.putBytes("autoChan",&x,1)!=1){strcpy(reply,"Save failed");return true;}autoChannel=x;strcpy(reply,"OK");return true;}
    if(!strcmp(command,"bot history")){snprintf(reply,150,"History default %u; max %u; hard max 10",historyDefault,historyMax);return true;}
    if(!strncmp(command,"bot history ",12)){char kind[16],tail;int n=0;if(sscanf(command+12,"%15s %d %c",kind,&n,&tail)!=2||n<1||n>PAGE||(strcmp(kind,"default")&&strcmp(kind,"max"))){strcpy(reply,"Use bot history default/max 1-10");return true;}uint8_t x=n;if(!strcmp(kind,"default")){if(n>historyMax){strcpy(reply,"Default exceeds max");return true;}if(prefs.putBytes("histDefault",&x,1)!=1){strcpy(reply,"Save failed");return true;}historyDefault=x;}else{if(prefs.putBytes("histMax",&x,1)!=1){strcpy(reply,"Save failed");return true;}historyMax=x;if(historyDefault>historyMax)historyDefault=historyMax;}strcpy(reply,"OK");return true;}
    if(!strcmp(command,"bot pager status")){pager60.status(reply);return true;}
    if(contactCLI(m,command,reply))return true;
    char normalized[100];if(!strncmp(command,"bot dm grant ",13)||!strncmp(command,"bot dm revoke ",14)){bool grant=command[7]=='g';const char* arg=command+(grant?13:14);uint8_t k[32];if(!parseKey(arg,k)){auto* c=contactByName(m,arg);if(!c){strcpy(reply,"Unknown/ambiguous contact; use full key");return true;}char hex[65];for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",c->id.pub_key[i]);snprintf(normalized,sizeof(normalized),"bot dm %s %s",grant?"grant":"revoke",hex);command=normalized;}}
    if(!remote&&!strcmp(command,"bot admin reset confirm")){
      Delegates next{};next.magic=0x4d424137;strcpy(reply,saveDelegates(next)?"Delegates cleared":"Save failed");return true;
    }
    if(!remote&&!strncmp(command,"bot dm admin ",13)){
      uint8_t newOwner[32];if(parseKey(command+13,newOwner)&&!recovery.isAdmin(newOwner)){
        Delegates next{};next.magic=0x4d424137;
        if(!saveDelegates(next)){strcpy(reply,"Delegate reset failed; retry locally");return true;}
      }
    }
    if(recovery.local(m,command,reply)){syncPolicy(m,true);return true;}
    char verb[16]{}, arg[65]{}, extra; int c=-1;
    if(!strcmp(command,"bot debug")){snprintf(reply,150,"adv %lu known %lu name %lu dm %lu cmd %lu deny %lu drop %lu stored %lu notice %lu tx %lu ack %lu timeout %lu missing %lu fail %lu",(unsigned long)adverts,(unsigned long)recognized,(unsigned long)nameHits,(unsigned long)dms,(unsigned long)commands,(unsigned long)denied,(unsigned long)dropped,(unsigned long)archived,(unsigned long)notices,(unsigned long)tx,(unsigned long)acks,(unsigned long)timeouts,(unsigned long)noContact,(unsigned long)sendFail);return true;}
    if(cvCLI(command,reply))return true;
    if(!strcmp(command,"bot queue")){snprintf(reply,150,"pending %d/%d; job %s; %s; pos %d/%d; user %d; BLE TX %s; gate RF %d BLE %d; idle %lus; names %s",cvPending(),CVQ,job.active?"active":"idle",job.waiting?"ACK wait":"not waiting",job.pos,job.count,job.user,allowBLE?"ON":"OFF",rfBlocked,bleBlocked,(unsigned long)(idleMs/1000),cfg.names?"ON":"OFF");return true;}
    if(!strcmp(command,"bot idle")){snprintf(reply,150,"Idle threshold %lu seconds",(unsigned long)(idleMs/1000));return true;}
    if(!strncmp(command,"bot idle ",9)){char* e=nullptr;unsigned long v=strtoul(command+9,&e,10);if(!e||*e||v<10||v>86400){strcpy(reply,"Usage: bot idle 10-86400 (seconds)");return true;}uint32_t n=(uint32_t)v;if(prefs.putBytes("idle",&n,sizeof(n))!=sizeof(n)){strcpy(reply,"Save failed");return true;}idleMs=n*1000UL;strcpy(reply,"OK");return true;}
    if(!strcmp(command,"bot cooldown")){snprintf(reply,150,"Notice cooldown %lu seconds",(unsigned long)(cooldownMs/1000));return true;}
    if(!strncmp(command,"bot cooldown ",13)){char* e=nullptr;unsigned long v=strtoul(command+13,&e,10);if(!e||*e||v<10||v>86400){strcpy(reply,"Usage: bot cooldown 10-86400 (seconds)");return true;}uint32_t n=(uint32_t)v;if(prefs.putBytes("cooldown",&n,sizeof(n))!=sizeof(n)){strcpy(reply,"Save failed");return true;}cooldownMs=n*1000UL;strcpy(reply,"OK");return true;}
    if(!strcmp(command,"bot ble on")||!strcmp(command,"bot ble off")){uint8_t n=!strcmp(command,"bot ble on");if(prefs.putBytes("ble",&n,sizeof(n))!=sizeof(n)){strcpy(reply,"Save failed");return true;}allowBLE=n;strcpy(reply,"OK");return true;}
    if(!strcmp(command,"bot channels")||!strncmp(command,"bot channels ",13)){
      int start=0;if(command[12]&&(sscanf(command+13,"%d %c",&start,&extra)!=1||!slotOK(start))){strcpy(reply,"Usage: bot channels [start slot 0-39]");return true;}
      size_t used=0;reply[0]=0;int i=start;for(;i<CH;i++){ChannelDetails d;if(!m.getChannel(i,d)||!d.name[0])continue;char item[48];snprintf(item,sizeof(item),"%d:%s %.31s; ",i,allowedChannel(m,i)?"ON":"off",d.name);size_t n=strlen(item);if(used+n>120)break;memcpy(reply+used,item,n+1);used+=n;}if(!used){strcpy(reply,"No configured channels in range");used=strlen(reply);}if(i<CH)snprintf(reply+used,150-used,"next: bot channels %d",i);return true;
    }
    if(!strcmp(command,"bot users")||!strncmp(command,"bot users ",10)){
      int start=0;if(command[9]&&(sscanf(command+10,"%d %c",&start,&extra)!=1||start<0||start>=USERS)){strcpy(reply,"Usage: bot users [start user 0-31]");return true;}
      size_t used=0;reply[0]=0;int i=start;for(;i<USERS;i++){if(!effective(i))continue;ContactInfo* p=m.lookupContactByPubKey(cfg.users[i].key,32);char item[48];snprintf(item,sizeof(item),"%d:%.22s %s; ",i,p?p->name:"not in contacts",cfg.users[i].notify?"sub":"grant");size_t n=strlen(item);if(used+n>120)break;memcpy(reply+used,item,n+1);used+=n;}if(!used){strcpy(reply,"No granted users in range");used=strlen(reply);}if(i<USERS)snprintf(reply+used,150-used,"next: bot users %d",i);return true;
    }
    if(!strncmp(command,"bot seen ",9)){int u=-1;if(sscanf(command+9,"%d %c",&u,&extra)!=1||u<0||u>=USERS||!effective(u)){strcpy(reply,"Unknown user; use bot users");return true;}loadCursor(m,u);State& st=state[u];uint32_t pending=0;for(int i=0;i<CH;i++)if(access(m,u,i)&&st.from[i]&&st.to[i]>=st.from[i]){uint32_t lo=st.from[i]>oldest(i)?st.from[i]:oldest(i);if(st.to[i]>=lo)pending+=st.to[i]-lo+1;}if(st.seen)snprintf(reply,150,"User %d seen %lus ago; sub %s; backlog %lu; notice %s",u,(unsigned long)((millis()-st.last)/1000),cfg.users[u].notify?"ON":"OFF",(unsigned long)pending,st.pendingNotice?"pending":"none");else snprintf(reply,150,"User %d not seen since boot; sub %s",u,cfg.users[u].notify?"ON":"OFF");return true;}
    if(!strcmp(command,"bot")||!strcmp(command,"bot status")){int ch=0,u=0;for(int i=0;i<CH;i++)ch+=allowedChannel(m,i);for(int i=0;i<USERS;i++)u+=effective(i)!=0;snprintf(reply,150,"MeshBot v0.4.1 %s; %d/40 archives; %d/32 users; errors %lu; cap 100/slot",cfg.enabled?"ON":"OFF",ch,u,(unsigned long)errors);return true;}
    if(!strcmp(command,"bot on")||!strcmp(command,"bot off")||!strcmp(command,"bot names on")||!strcmp(command,"bot names off")){
      if(!strcmp(command,"bot on"))cfg.enabled=1;else if(!strcmp(command,"bot off")){cfg.enabled=0;job.active=false;cvScope=0;for(auto& r:cvRequests)r=CVRequest{};for(auto& x:cvContexts)x=CVContext{};for(int i=0;i<USERS;i++){state[i]=State{};cursorLoaded[i]=cursorRestored[i]=false;}}else cfg.names=!strcmp(command,"bot names on");strcpy(reply,save()?"OK":"Save failed; disabled");return true;}
    char token[32]{}; int fields=sscanf(command,"bot %15s %31s %64s %c",verb,token,arg,&extra);c=resolveSlot(m,token);
    if(fields>=2&&slotOK(c)){
      if(!strcmp(verb,"channel")){
        const char* mode=policyBound(c)?(policies[c].mode==1?"favorites":"whitelist"):"explicit";
        if(fields==2){snprintf(reply,150,"Slot %d policy %s; archive %s; individual grants retained",c,mode,allowedChannel(m,c)?"ON":"OFF");return true;}
        if(fields!=3||(strcmp(arg,"explicit")&&strcmp(arg,"favorites")&&strcmp(arg,"whitelist"))){strcpy(reply,"Use bot channel <name/slot> explicit/favorites/whitelist");return true;}
        if(strcmp(arg,"explicit")&&!allowedChannel(m,c)){strcpy(reply,"Enable archive first");return true;}
        Policy old=policies[c];policies[c]=Policy{};if(strcmp(arg,"explicit")){policies[c].mode=!strcmp(arg,"favorites")?1:2;memcpy(policies[c].key,cfg.ch[c].key,16);}
        if(prefs.putBytes("chanPolicy",policies,sizeof(policies))!=sizeof(policies)){policies[c]=old;strcpy(reply,"Save failed; policy unchanged");return true;}
        job.active=false;syncPolicy(m,true);strcpy(reply,ready?"OK":"Policy saved; ACL save failed; disabled");return true;
      }
      if(!strcmp(verb,"slot")){ChannelDetails d;m.getChannel(c,d);scan(c);snprintf(reply,150,"Slot %d %s; archive %s; last ID %lu",c,d.name,allowedChannel(m,c)?"ON":"OFF",(unsigned long)latest[c]);return true;}
      if(fields==2&&!strcmp(verb,"erase")){
        char p[16];fileName(c,p);if(SPIFFS.exists(p)&&!SPIFFS.remove(p)){strcpy(reply,"Erase failed");return true;}scanned[c]=false;latest[c]=0;resetSlot(m,c);job.active=false;strcpy(reply,"Archive erased");return true;}
      if(fields==3&&!strcmp(verb,"archive")&&(!strcmp(arg,"on")||!strcmp(arg,"off"))){
        if(!strcmp(arg,"off")){cfg.ch[c].enabled=0;resetSlot(m,c);job.active=false;bool ok=save();if(ok)syncPolicy(m,true);strcpy(reply,ok&&ready?"OK":"Save failed; disabled");return true;}
        uint8_t k[16];if(!fingerprint(m,c,k)){strcpy(reply,"Configure channel first");return true;}
        if(memcmp(k,cfg.ch[c].key,16)){char p[16];fileName(c,p);uint8_t blank[16]{};
          if(remote&&(memcmp(cfg.ch[c].key,blank,16)||SPIFFS.exists(p)||policies[c].mode)){strcpy(reply,"Key changed; re-enable locally");return true;}
          if(policies[c].mode){Policy old=policies[c];policies[c]=Policy{};if(prefs.putBytes("chanPolicy",policies,sizeof(policies))!=sizeof(policies)){policies[c]=old;strcpy(reply,"Cannot clear old policy");return true;}}
          if(SPIFFS.exists(p)&&!SPIFFS.remove(p)){strcpy(reply,"Cannot erase old archive");return true;}for(int u=0;u<USERS;u++){cfg.users[u].access&=~channelBit(c);cfg.users[u].notify&=~channelBit(c);}memcpy(cfg.ch[c].key,k,16);scanned[c]=false;latest[c]=0;resetSlot(m,c);}
        cfg.ch[c].enabled=1;job.active=false;bool ok=save();if(ok)syncPolicy(m,true);strcpy(reply,ok&&ready?"OK":"Save failed; disabled");return true;}
      if(fields==3&&(!strcmp(verb,"grant")||!strcmp(verb,"revoke"))){uint8_t k[32];if(!parseKey(arg,k)){auto* p=contactByName(m,arg);if(!p){strcpy(reply,"Unknown/ambiguous contact; use full key");return true;}memcpy(k,p->id.pub_key,32);}int u=userFor(k);bool grant=!strcmp(verb,"grant");if(grant&&!allowedChannel(m,c)){strcpy(reply,"Enable archive first");return true;}if(u<0&&grant){for(int i=0;i<USERS;i++)if(!occupied(i)){u=i;cfg.users[i]=User{};state[i]=State{};cursorLoaded[i]=true;cursorRestored[i]=false;memcpy(cfg.users[i].key,k,32);break;}}if(u<0){strcpy(reply,"User missing or table full");return true;}loadCursor(m,u);if(grant)cfg.users[u].access|=channelBit(c);else{cfg.users[u].access&=~channelBit(c);if(!(autoAccess[u]&channelBit(c))){cfg.users[u].notify&=~channelBit(c);state[u].base[c]=state[u].from[c]=state[u].to[c]=0;}}if(job.active&&job.user==u)job.active=false;bool ok=save();if(ok)saveCursor(m,u);strcpy(reply,ok?(!grant&&(autoAccess[u]&channelBit(c))?"Manual grant removed; channel policy still permits access":"OK"):"Save failed; disabled");return true;}
    }
    strcpy(reply,"bot status/debug/queue/channels/users/seen/idle/cooldown/ble; slot/ archive/grant/revoke/erase <channel>; bot names on/off");return true;
  }
};
