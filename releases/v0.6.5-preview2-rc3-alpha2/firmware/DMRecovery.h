#pragma once
// Experimental opaque DM recovery. No plaintext, no inferred ACK, no flood replay.
// Included by MeshBot.h after Arduino/MyMesh definitions.
class DMRecovery {
  static constexpr int N=32, RESERVED=8, QUOTA=10, COMMUNITY=5, POOL=64, PRIORITY_POOL=16;
  static constexpr uint32_t MAGIC=0x4d443033;
  struct User { uint8_t key[32]; uint32_t request; uint8_t role; }; // 0 empty, 1 pending, 2 community, 3 priority
  struct Config { uint32_t magic, next; uint8_t policy, capture, replay; uint8_t admin[32]; User u[N]; } cfg{};
  struct Entry { uint32_t seq, at, utc, burst; uint16_t len; uint8_t header, attempts, owner; uint8_t payload[MAX_PACKET_PAYLOAD]; };
  struct Runtime { bool seen, pending, announced, approvedNotice, summary, localSeen, manual61, floodRequest61, notify61, noRoute61; uint32_t last, next, lastBurst, firstUTC, lastUTC, lastLocal, lastNotice61; uint8_t budget, batchCount; } rt[N]{};
  Entry pool[POOL]{};
  // Staging shares existing slots: no second ciphertext pool or disk schema change.
  bool staged[POOL]{}, flooded[POOL]{};
  struct Presence {uint32_t heardAt, reachableAt, lastProbe; bool confirmed, requested, opted, probed, heard, failed;};
  Presence presence[N]{};

  uint8_t route61=1,pushHops61=2;bool flood61=false;
  uint8_t pullKeys61[N][32]{};
  unsigned routeLocal61=0,routeDirect61=0,routeFlood61=0,routeWait61=0;
  bool pullOnly61(const uint8_t* k)const{for(auto& a:pullKeys61)if(!memcmp(a,k,32))return true;return false;}
  bool setPull61(const uint8_t* k,bool pull){uint8_t copy[N][32];memcpy(copy,pullKeys61,sizeof(copy));int found=-1,slot=-1;for(int i=0;i<N;i++){if(!memcmp(copy[i],k,32))found=i;if(emptyKey(copy[i])&&slot<0)slot=i;}if(pull){if(found>=0)return true;if(slot<0)return false;memcpy(copy[slot],k,32);}else{if(found<0)return true;memset(copy[found],0,32);}if(store.putBytes("pull61",copy,sizeof(copy))!=sizeof(copy))return false;memcpy(pullKeys61,copy,sizeof(copy));return true;}
  static int pathHops61(const ContactInfo& c){uint8_t n=c.out_path_len;if(n==OUT_PATH_UNKNOWN||!mesh::Packet::isValidPathLen(n))return -1;return n&63;}
  int usableHops61(int i,const ContactInfo* c,uint32_t now){auto& r=rt[i];if(r.localSeen&&now-r.lastLocal<120000)return 0;if(route61==0||!c||!r.seen||now-r.last>=180000)return -1;return pathHops61(*c);}
  bool autoAllowed61(int i,int hops){return route61!=2&&!pullOnly61(cfg.u[i].key)&&hops>=0&&hops<=(route61==0?0:pushHops61);}
  void cancelRoutes61(){for(auto& r:rt){r.pending=false;r.summary=false;r.notify61=false;r.noRoute61=false;}}
  bool adaptive=true, probes=true;
  bool retainFavorites60=false;
  uint32_t observation=120000, freshness=180000, probeGap=900000, dmIdle=1800000;
  uint8_t batch=2;
  int pendingProbe=-1; uint32_t probeTag=0,probeDeadline=0,probeTimes[10]{}; uint8_t probeCount=0,probeHead=0;
  unsigned stagedCount=0,promoted=0,lowDiscard=0,probeSent=0,probeOK=0,probeTimeout=0;
  bool saveOptions(){uint32_t v[6]={adaptive,probes,observation,freshness,probeGap,dmIdle};return store.putBytes("adaptive38",v,sizeof(v))==sizeof(v)&&store.putBytes("batch38",&batch,1)==1;}
  void loadOptions(){uint8_t routeOpts[3];if(store.getBytesLength("route61")==3&&store.getBytes("route61",routeOpts,3)==3&&routeOpts[0]<=2&&routeOpts[1]<=4&&routeOpts[2]<=1){route61=routeOpts[0];pushHops61=routeOpts[1];flood61=routeOpts[2];}if(store.getBytesLength("pull61")==sizeof(pullKeys61))store.getBytes("pull61",pullKeys61,sizeof(pullKeys61));uint8_t keep=0;if(store.getBytesLength("retain60")==1&&store.getBytes("retain60",&keep,1)==1)retainFavorites60=keep==1;uint32_t v[6];if(store.getBytesLength("adaptive38")==sizeof(v)&&store.getBytes("adaptive38",v,sizeof(v))==sizeof(v)){adaptive=v[0];probes=v[1];if(v[2]>=30000&&v[2]<=300000)observation=v[2];if(v[3]>=60000&&v[3]<=1800000)freshness=v[3];if(v[4]>=60000&&v[4]<=3600000)probeGap=v[4];if(v[5]>=60000&&v[5]<=86400000)dmIdle=v[5];}uint8_t b=0;if(store.getBytesLength("batch38")==1&&store.getBytes("batch38",&b,1)==1&&b>=1&&b<=3)batch=b;}
  bool fresh(int i,uint32_t now){return presence[i].confirmed&&now-presence[i].reachableAt<freshness;}
  int stagedFor(int i){int n=0;for(int j=0;j<POOL;j++)n+=staged[j]&&pool[j].seq&&pool[j].owner==i;return n;}
  bool hasFlood(int i){for(int j=0;j<POOL;j++)if(staged[j]&&pool[j].seq&&pool[j].owner==i&&flooded[j])return true;return false;}
  void settle(int i,uint32_t now){int n=stagedFor(i);bool high=n>1||hasFlood(i);for(int j=0;j<POOL;j++)if(staged[j]&&pool[j].seq&&pool[j].owner==i&&now-pool[j].at>=observation){
    if(!(retainFavorites60&&role(i)==3)&&!high&&fresh(i,now)&&!presence[i].failed){discard(j);lowDiscard++;}else{staged[j]=false;if(persist(j)){promoted++;}else pool[j].seq=0;}}}

  unsigned evicted=0, cacheFull=0;
  // Individually checksummed flash records; never persist the ephemeral owner index as identity.
  struct DiskEntry { uint32_t magic; uint8_t key[32]; Entry entry; uint32_t crc; };
  bool restored=false; unsigned storageErrors=0;
  static uint32_t diskCRC(const DiskEntry& d){uint32_t h=2166136261UL;auto b=(const uint8_t*)&d;for(size_t i=0;i<offsetof(DiskEntry,crc);i++)h=(h^b[i])*16777619UL;return h;}
  static void diskPath(int j,char* path){snprintf(path,18,"/mbdm%02d.dat",j);}
  bool persist(int j){char path[18];diskPath(j,path);auto& e=pool[j];if(!e.seq){if(!SPIFFS.exists(path)||SPIFFS.remove(path))return true;storageErrors++;return false;}
    DiskEntry d{};d.magic=0x4d424435;memcpy(d.key,cfg.u[e.owner].key,32);d.entry=e;d.entry.burst=0;d.crc=diskCRC(d);
    File f=SPIFFS.open(path,"w");if(!f){storageErrors++;return false;}bool ok=f.write((const uint8_t*)&d,sizeof(d))==sizeof(d);f.flush();f.close();if(!ok)storageErrors++;return ok;}
  void discard(int j){pool[j].seq=0;staged[j]=flooded[j]=false;persist(j);}
  void clearUser(int i){for(int j=0;j<POOL;j++)if(pool[j].seq&&pool[j].owner==i)discard(j);rt[i]=Runtime{};presence[i]=Presence{};if(pendingProbe==i)pendingProbe=-1;}
  void restore(uint32_t utc){if(restored||utc<1577836800UL||!SPIFFS.totalBytes())return;
    // A backward RTC is not a reason to delete cached packets. Wait for time sync.
    for(int j=0;j<POOL;j++){char path[18];diskPath(j,path);if(!SPIFFS.exists(path))continue;File f=SPIFFS.open(path,"r");DiskEntry d{};bool ok=f&&f.read((uint8_t*)&d,sizeof(d))==sizeof(d)&&f.size()==sizeof(d);if(f)f.close();if(ok&&d.magic==0x4d424435&&diskCRC(d)==d.crc&&d.entry.utc>utc)return;}
    restored=true;uint32_t now=millis();for(int j=0;j<POOL;j++){char path[18];diskPath(j,path);if(!SPIFFS.exists(path))continue;File f=SPIFFS.open(path,"r");DiskEntry d{};bool ok=f&&f.read((uint8_t*)&d,sizeof(d))==sizeof(d)&&f.size()==sizeof(d);if(f)f.close();
      auto& e=d.entry;int i=find(d.key);if(!ok||d.magic!=0x4d424435||diskCRC(d)!=d.crc||!e.seq||e.len<20||e.len>MAX_PACKET_PAYLOAD||(e.len-4)%16||e.payload[0]!=d.key[0]||e.utc<1577836800UL){storageErrors++;discard(j);continue;}
      if(!cfg.capture||!active(i)||utc-e.utc>=ttl(i)/1000){discard(j);continue;}
      e.owner=i;e.at=now-(utc-e.utc)*1000UL;e.burst=0;pool[j]=e;if(e.seq>seq)seq=e.seq;
    }}
  Preferences store;
  // Favorite membership is derived from the local contact DB, never a durable grant.
  bool favorite[N]{}, favoritesEnabled=true, synced=false;
  uint32_t lastSync=0; unsigned favoriteOverflow=0;
  int role(int i) const {return favorite[i]?3:cfg.u[i].role;}
  bool isFavorite(const ContactInfo& c) const {return c.type==ADV_TYPE_CHAT && c.isFav() && !emptyKey(c.id.pub_key);}
  void removeFavorite(int i){favorite[i]=false;if(cfg.u[i].role!=3){clearUser(i);if(!cfg.u[i].role)cfg.u[i]=User{};}}

  bool initialized=false, good=false; uint32_t seq=0, lastTx=0; bool sentAny=false;
  uint32_t captured=0, duplicates=0, ambiguous=0, replayed=0, poolFail=0, triggers=0, expired=0;
  static bool emptyKey(const uint8_t* k){for(int i=0;i<32;i++)if(k[i])return false;return true;}
  static bool due(uint32_t now,uint32_t target){return (int32_t)(now-target)>=0;}
  static int digit(char x){if(x>='0'&&x<='9')return x-'0';if(x>='a'&&x<='f')return x-'a'+10;if(x>='A'&&x<='F')return x-'A'+10;return -1;}
  static bool keyParse(const char* s,uint8_t* k){if(strlen(s)!=64)return false;for(int i=0;i<32;i++){int a=digit(s[2*i]),b=digit(s[2*i+1]);if(a<0||b<0)return false;k[i]=(a<<4)|b;}return !emptyKey(k);}
  bool init(){if(initialized)return good;initialized=true;if(!store.begin("meshbotdm03",false))return false;size_t n=store.getBytesLength("dm03");uint8_t f=1;if(store.getBytesLength("favorites")==1)store.getBytes("favorites",&f,1);favoritesEnabled=f!=0;loadOptions();if(!n){cfg.magic=MAGIC;cfg.next=1;cfg.capture=1;cfg.policy=0;good=true;return true;}good=n==sizeof(cfg)&&store.getBytes("dm03",&cfg,sizeof(cfg))==sizeof(cfg)&&cfg.magic==MAGIC;return good;}
  bool save(){Config durable=cfg;for(int i=0;i<N;i++)if(!durable.u[i].role)durable.u[i]=User{};if(store.putBytes("dm03",&durable,sizeof(durable))==sizeof(durable))return true;good=false;return false;}
  int find(const uint8_t* k){for(int i=0;i<N;i++)if(role(i)&&!memcmp(k,cfg.u[i].key,32))return i;return -1;}
  bool active(int i){return i>=0&&i<N&&role(i)>=2;}
  bool admin(const uint8_t* k){return !emptyKey(cfg.admin)&&!memcmp(k,cfg.admin,32);}
  int allocate(const uint8_t* k,bool priority){int i=find(k);if(i>=0)return i;for(int j=priority?0:RESERVED;j<N;j++)if(!role(j)){cfg.u[j]=User{};clearUser(j);memcpy(cfg.u[j].key,k,32);return j;}return -1;}
  int count(int i){int n=0;for(auto& e:pool)if(e.seq&&e.owner==i)n++;return n;}
  uint32_t ttl(int i){return role(i)==3?7UL*86400000:86400000UL;}
  int maxAttempts(int i){return role(i)==3?3:2;}
  void prune(int i,uint32_t now){for(int j=0;j<POOL;j++){auto& e=pool[j];if(e.seq&&e.owner==i&&now-e.at>=ttl(i)){discard(j);expired++;}}}
  bool eligible(int i){for(auto& e:pool)if(e.seq&&e.owner==i&&!staged[&e-pool]&&e.attempts<maxAttempts(i))return true;return false;}
  void schedule(int i,uint32_t now,bool manual=false,bool flood=false){if(!rt[i].pending&&!rt[i].summary&&eligible(i)){rt[i].pending=true;rt[i].manual61=manual;rt[i].floodRequest61=flood;rt[i].notify61=false;rt[i].noRoute61=false;rt[i].budget=adaptive?batch:3;rt[i].batchCount=0;rt[i].firstUTC=rt[i].lastUTC=0;rt[i].next=now+5000;rt[i].lastBurst=now;triggers++;}}
  int requestIndex(uint32_t id){for(int i=0;i<N;i++)if(cfg.u[i].role==1&&cfg.u[i].request==id)return i;return -1;}
public:
  static int contactHops61(const ContactInfo& c){return pathHops61(c);}

  // v0.5.6: maintenance grammar shared with the authenticated allowlist.
  // No radio replay enablement, permission changes, or credential disclosure.
  static int purgeAccess(const char* cmd){
    if(!strcmp(cmd,"bot dm purge"))return 1;
    if(strncmp(cmd,"bot dm purge ",13))return 0;
    char who[65]{},confirm[8]{},extra;uint8_t key[32];
    if(sscanf(cmd+13,"%64s %7s %c",who,confirm,&extra)!=2||strcmp(confirm,"confirm"))return 0;
    return (!strcmp(who,"all")||!strcmp(who,"me")||keyParse(who,key))?2:0;
  }
  bool enabled(){return init();}
  bool isAdmin(const uint8_t* k){return init()&&admin(k);}
  bool manualPriority(const uint8_t* k){if(!init())return false;int i=find(k);return i>=0&&cfg.u[i].role==3;}
  int serviceRole(const uint8_t* k){return init()? (find(k)<0?0:role(find(k))):0;}
  bool storageStatus(char* out){snprintf(out,150,"DM flash %s; storage errors %u",restored?"ready":"waiting for clock/contact sync",storageErrors);return true;}
  void sync(MyMesh& m,bool force=false){
    if(!init())return;uint32_t now=millis();if(!force&&synced&&now-lastSync<1000)return;
    synced=true;lastSync=now;favoriteOverflow=0;
    for(int i=0;i<N;i++)if(favorite[i]){auto* c=m.lookupContactByPubKey(cfg.u[i].key,32);if(!favoritesEnabled||!c||!isFavorite(*c))removeFavorite(i);}
    if(!favoritesEnabled){restore(m.meshbotUTC());return;}
    auto it=m.startContactsIterator();ContactInfo c;
    while(it.hasNext(&m,c)){if(!isFavorite(c))continue;int i=allocate(c.id.pub_key,true);if(i<0){favoriteOverflow++;continue;}favorite[i]=true;}
    restore(m.meshbotUTC());
  }
  // Full-key station identity for registration/trigger; packet destination only one byte.
  void heard(const uint8_t* k,bool local,uint32_t idle,int hops=-1){if(!init())return;int i=find(k);if(!active(i))return;uint32_t now=millis();if(adaptive)idle=dmIdle;presence[i].heard=true;presence[i].heardAt=now;auto& r=rt[i];prune(i,now);bool returning=r.seen?now-r.last>=idle:false;if(!r.seen){for(auto& e:pool)if(e.seq&&e.owner==i&&!staged[&e-pool]&&now-e.at>=idle)returning=true;}if(local){r.localSeen=true;r.lastLocal=now;hops=0;}else r.localSeen=false;r.seen=true;r.last=now;
      if(cfg.capture&&cfg.replay&&returning&&(!r.lastBurst||now-r.lastBurst>=idle)&&eligible(i)){if(autoAllowed61(i,hops))schedule(i,now);else if(!r.lastNotice61||now-r.lastNotice61>=idle)r.notify61=true;}}
  void capture(const mesh::Packet& p,uint8_t self,uint32_t utc){
    if(!init()||!restored||utc<1577836800UL||!cfg.capture||p.getPayloadType()!=PAYLOAD_TYPE_TXT_MSG||p.getPayloadVer()!=PAYLOAD_VER_1||p.hasTransportCodes()||p.payload_len<20||p.payload_len>MAX_PACKET_PAYLOAD||(p.payload_len-4)%16||p.payload[0]==self||p.payload[1]==self)return;
    int i=-1;for(int j=0;j<N;j++)if(active(j)&&cfg.u[j].key[0]==p.payload[0]){if(i>=0){ambiguous++;return;}i=j;}if(i<0)return;
    uint32_t now=millis();for(int j=0;j<N;j++)if(active(j))prune(j,now);
    int limit=role(i)==3?QUOTA:COMMUNITY, own=0, communityCount=0;
    int freeSlot=-1, oldestOwn=-1, oldestCommunity=-1, oldestAny=-1;
    auto older=[&](int a,int b){return b<0 || (int32_t)(pool[a].seq-pool[b].seq)<0;};
    for(int j=0;j<POOL;j++){auto& e=pool[j];if(!e.seq){if(freeSlot<0)freeSlot=j;continue;}
      if(older(j,oldestAny))oldestAny=j;
      if(role(e.owner)!=3){communityCount++;if(older(j,oldestCommunity))oldestCommunity=j;}
      if(e.owner==i){own++;if(e.len==p.payload_len&&!memcmp(e.payload,p.payload,e.len)){if(staged[j]&&p.isRouteFlood())flooded[j]=true;duplicates++;return;}if(older(j,oldestOwn))oldestOwn=j;}}
    int pos=-1;
    if(own>=limit)pos=oldestOwn;
    else if(role(i)!=3&&communityCount>=POOL-PRIORITY_POOL)pos=oldestCommunity;
    else if(freeSlot>=0)pos=freeSlot;
    else if(oldestCommunity>=0)pos=oldestCommunity;
    else if(role(i)==3)pos=oldestAny;
    if(pos<0){cacheFull++;return;}
    auto& e=pool[pos];if(e.seq){evicted++;discard(pos);}e=Entry{};e.owner=i;e.seq=++seq;if(!e.seq)e.seq=++seq;e.at=now;e.utc=utc;e.len=p.payload_len;e.header=p.header;memcpy(e.payload,p.payload,e.len);if(adaptive&&!(retainFavorites60&&role(i)==3)){staged[pos]=true;flooded[pos]=p.isRouteFlood();stagedCount++;}else if(!persist(pos)){e.seq=0;return;}captured++;
  }
  void confirmed(const uint8_t* key){int i=find(key);if(active(i)){auto& p=presence[i];p.confirmed=true;p.reachableAt=millis();p.failed=false;}}
  bool probeResponse(const uint8_t* key,const uint8_t* data,size_t len){if(!init()||pendingProbe<0||len<4)return false;uint32_t tag;memcpy(&tag,data,4);int i=pendingProbe;if(!active(i)||memcmp(key,cfg.u[i].key,32)||tag!=probeTag||due(millis(),probeDeadline))return false;pendingProbe=-1;confirmed(key);presence[i].opted=true;probeOK++;return true;}
  // CHECK grants per-boot probing consent. No periodic polling; one outstanding request.
  bool presenceTick(MyMesh& m,bool busy){if(!init()||!adaptive||!cfg.capture)return false;uint32_t now=millis();
    if(pendingProbe>=0&&due(now,probeDeadline)){presence[pendingProbe].failed=true;pendingProbe=-1;probeTimeout++;}
    bool can=probes&&!busy&&pendingProbe<0&&(!probeCount||now-probeTimes[(probeHead+9)%10]>=60000)&& (probeCount<10||now-probeTimes[probeHead]>=3600000);
    if(can)for(int pass=3;pass>=2;pass--)for(int i=0;i<N;i++)if(active(i)&&role(i)==pass){auto& p=presence[i];bool age=false;for(int j=0;j<POOL;j++)if(staged[j]&&pool[j].seq&&pool[j].owner==i&&now-pool[j].at>=observation)age=true;
      if(!(p.requested||(p.opted&&age&&!fresh(i,now)))||(p.probed&&now-p.lastProbe<probeGap))continue;
      auto* c=m.lookupContactByPubKey(cfg.u[i].key,32);if(!c){p.requested=false;continue;}
      uint32_t tag=0,timeout=0;p.requested=false;p.probed=true;p.lastProbe=now;probeTimes[probeHead]=now;probeHead=(probeHead+1)%10;if(probeCount<10)probeCount++;
      if(m.meshbotProbe(*c,tag,timeout)){pendingProbe=i;probeTag=tag;probeDeadline=now+(timeout>120000?120000:timeout)+2000;probeSent++;return true;}p.failed=true;break;
    }
    for(int i=0;i<N;i++)if(active(i)&&i!=pendingProbe)settle(i,now);return false;
  }
  // Called only with RF queue idle, never calls flood or rewrites ciphertext.
  template<class Send> void tick(MyMesh& m,bool busy,Send send){if(!init()||!cfg.capture||!cfg.replay||busy)return;uint32_t now=millis();if(sentAny&&now-lastTx<10000)return;
    for(int pass=3;pass>=2;pass--)for(int i=0;i<N;i++)if(role(i)==pass){auto& r=rt[i];prune(i,now);if(!r.pending||!due(now,r.next))continue;if(now-r.lastBurst>120000){r.pending=false;r.summary=r.batchCount!=0;if(!r.summary){r.notify61=true;r.noRoute61=r.manual61;}continue;}bool collision=false;for(int x=0;x<N;x++)if(x!=i&&active(x)&&cfg.u[x].key[0]==cfg.u[i].key[0])collision=true;if(collision){r.pending=false;ambiguous++;continue;}int j=-1;for(int k=0;k<POOL;k++){auto& e=pool[k];if(e.seq&&e.owner==i&&!staged[&e-pool]&&e.attempts<maxAttempts(i)&&e.burst!=r.lastBurst&&(j<0||(int32_t)(e.seq-pool[j].seq)<0))j=k;}if(j<0||!r.budget){r.pending=false;r.summary=r.batchCount!=0;continue;}auto& e=pool[j]; // avoid repeating same packet in a burst
      auto* dest=m.lookupContactByPubKey(cfg.u[i].key,32);int hops=usableHops61(i,dest,now);bool flood=r.floodRequest61&&flood61&&r.manual61&&role(i)==3&&route61!=0;
      if(!r.manual61&&!autoAllowed61(i,hops)){r.pending=false;r.notify61=true;continue;}
      if((hops<0&&!flood)||!dest){routeWait61++;r.next=now+10000;continue;}
      uint8_t route=flood?2:hops==0?0:1;
      e.attempts++;e.burst=r.lastBurst;if(!persist(j)){r.pending=false;return;}
      if(!send(e.header,e.payload,e.len,*dest,route)){poolFail++;r.next=now+5000;return;}if(route==0)routeLocal61++;else if(route==1)routeDirect61++;else routeFlood61++;
      r.batchCount++;if(e.utc>=1577836800UL){if(!r.firstUTC||e.utc<r.firstUTC)r.firstUTC=e.utc;if(e.utc>r.lastUTC)r.lastUTC=e.utc;}replayed++;sentAny=true;lastTx=now;r.next=now+10000;r.budget--;if(!r.budget){r.pending=false;r.summary=true;}return;}}
  bool command(const ContactInfo& from,const char* text,char* out,bool local){if(!init())return false;char verb[16]{},arg[24]{},tail;int n=sscanf(text,"%15s %23s %c",verb,arg,&tail);if(n<1)return false;const uint8_t* k=from.id.pub_key;int i=find(k);
    if((!strcasecmp(verb,"JOIN")&&n==1)||(!strcasecmp(verb,"SUBSCRIBE")&&n==2&&!strcasecmp(arg,"DM"))){if(active(i)){strcpy(out,"DM recovery already registered.");return true;}if(i>=0){snprintf(out,150,"Request %lu pending.",(unsigned long)cfg.u[i].request);return true;}if(cfg.policy==2){strcpy(out,"Registration closed.");return true;}i=allocate(k,false);if(i<0){strcpy(out,"Community registration full.");return true;}auto& u=cfg.u[i];u.role=cfg.policy==1?1:2;u.request=u.role==1?cfg.next++:0;if(!save()){strcpy(out,"Registration save failed.");return true;}rt[i].seen=true;rt[i].last=millis();if(u.role==1)snprintf(out,150,"Request %lu pending approval.",(unsigned long)u.request);else strcpy(out,"DM recovery registered. Allow basic telemetry for MeshBot and send CHECK for enhanced recovery. MAIL; LEAVE.");return true;}
    if(!strcasecmp(verb,"CHECK")&&n==1){if(!active(i)){strcpy(out,"Send JOIN first.");return true;}if(!adaptive||!probes){strcpy(out,"Probes disabled; passive recovery.");return true;}auto& p=presence[i];if(p.opted&&fresh(i,millis())){strcpy(out,"Recent reachability confirmed; enhanced recovery active.");return true;}p.requested=true;strcpy(out,"Basic telemetry only: check queued within probe budget. CHECK again later. Consent lasts until reboot.");return true;}
    if(!strcasecmp(verb,"LEAVE")&&n==1){if(i>=0&&role(i)!=3){cfg.u[i]=User{};clearUser(i);strcpy(out,save()?"DM registration removed.":"Save failed.");}else strcpy(out,"No community registration; priority users contact admin.");return true;}
    if(!strcasecmp(verb,"MAIL")&&n==2&&(!strcasecmp(arg,"PULL")||!strcasecmp(arg,"AUTO"))){if(!active(i)){strcpy(out,"Send JOIN first.");return true;}bool p=!strcasecmp(arg,"PULL");if(!setPull61(k,p)){strcpy(out,"Preference save failed.");return true;}if(p&&!rt[i].manual61){rt[i].pending=false;rt[i].summary=false;}strcpy(out,p?"Manual pull selected. Send MAIL RETRY to recover.":"Automatic nearby recovery enabled if permitted by operator.");return true;}
    if(!strcasecmp(verb,"MAIL")&&(n==1||(n==2&&(!strcasecmp(arg,"RETRY")||!strcasecmp(arg,"FLOOD"))))){if(!active(i)){strcpy(out,"Send JOIN to register for DM recovery.");return true;}prune(i,millis());bool nearby=local||(rt[i].localSeen&&millis()-rt[i].lastLocal<120000);if(n==2){if(!cfg.capture){strcpy(out,"DM capture is disabled.");return true;}if(!cfg.replay){strcpy(out,"DM replay is disabled by the operator.");return true;}bool flood=!strcasecmp(arg,"FLOOD");if(flood&&(!flood61||route61==0||role(i)!=3)){strcpy(out,"Experimental flood unavailable.");return true;}if(route61==0&&!nearby){strcpy(out,"Operator set local-only recovery; move within RF range.");return true;}if(!count(i)){strcpy(out,"No cached DM candidate packets.");return true;}if(rt[i].pending||rt[i].summary){strcpy(out,"Recovery already scheduled or awaiting summary.");return true;}if(!eligible(i)){strcpy(out,"No eligible packets: still observing or attempt limit reached.");return true;}schedule(i,millis(),true,flood);snprintf(out,150,"Recovery queued: up to %u; %s. Delivery unconfirmed.",adaptive?batch:3,flood?"test flood":nearby?"local":"learned route if available");return true;}int ready=0,observing=0,limited=0;for(int j=0;j<POOL;j++)if(pool[j].seq&&pool[j].owner==i){if(staged[j])observing++;else if(pool[j].attempts>=maxAttempts(i))limited++;else ready++;}snprintf(out,150,"%d cached candidate packets. Replay %s. Ready %d; observing %d; limited %d. Delivery unconfirmed.",count(i),cfg.replay?"ON":"OFF",ready,observing,limited);return true;}
    if((!strcasecmp(verb,"YES")||!strcasecmp(verb,"NO"))&&n==2){if(!admin(k))return false;char* end;unsigned long id=strtoul(arg,&end,10);int j=*end?-1:requestIndex(id);if(j<0){strcpy(out,"Unknown request.");return true;}if(!strcasecmp(verb,"YES")){cfg.u[j].role=2;rt[j].announced=false;rt[j].approvedNotice=true;rt[j].seen=false;}else{if(favorite[j]){cfg.u[j].role=0;cfg.u[j].request=0;}else{cfg.u[j]=User{};clearUser(j);}}strcpy(out,save()?"Request processed.":"Save failed.");return true;}
    if(!strcasecmp(verb,"PENDING")&&n==1&&admin(k)){for(int j=0;j<N;j++)if(cfg.u[j].role==1){snprintf(out,150,"Pending %lu; key %02X%02X%02X%02X. YES %lu or NO %lu",(unsigned long)cfg.u[j].request,cfg.u[j].key[0],cfg.u[j].key[1],cfg.u[j].key[2],cfg.u[j].key[3],(unsigned long)cfg.u[j].request,(unsigned long)cfg.u[j].request);return true;}strcpy(out,"No pending requests.");return true;}
    return false;}
  // Approval notifications use the existing authenticated DM scheduler; no private keys exposed.
  bool notice(MyMesh& m,uint8_t* key,char* out,int tzMinutes=0){if(!init())return false;for(int i=0;i<N;i++)if(cfg.u[i].role==1&&!favorite[i]&&!rt[i].announced&&!emptyKey(cfg.admin)&&m.lookupContactByPubKey(cfg.admin,32)){auto* p=m.lookupContactByPubKey(cfg.u[i].key,32);memcpy(key,cfg.admin,32);snprintf(out,150,"DM JOIN %lu: %.30s [%02X%02X%02X%02X]. YES %lu or NO %lu",(unsigned long)cfg.u[i].request,p?p->name:"Unknown",cfg.u[i].key[0],cfg.u[i].key[1],cfg.u[i].key[2],cfg.u[i].key[3],(unsigned long)cfg.u[i].request,(unsigned long)cfg.u[i].request);rt[i].announced=true;return true;}
    for(int i=0;i<N;i++)if(active(i)&&rt[i].seen&&m.lookupContactByPubKey(cfg.u[i].key,32)){
      auto& r=rt[i];if(r.approvedNotice){memcpy(key,cfg.u[i].key,32);strcpy(out,"Welcome! DM recovery approved. I cache heard encrypted DMs; replay experimental. INFO, BACKLOG, GROUPS, MAIL, CHECK, LEAVE.");r.approvedNotice=false;return true;}
      if(r.noRoute61&&!r.pending&&!r.summary&&cfg.capture&&cfg.replay){memcpy(key,cfg.u[i].key,32);strcpy(out,"Recovery window ended; no confirmed transmission. Retry when route available. Cached candidates retained.");r.noRoute61=false;r.notify61=false;r.lastNotice61=millis();return true;}
      if(r.notify61&&!r.pending&&!r.summary&&cfg.capture&&cfg.replay&&eligible(i)&&(!r.lastNotice61||millis()-r.lastNotice61>=dmIdle)){memcpy(key,cfg.u[i].key,32);snprintf(out,150,"%d cached DM candidates. Send MAIL RETRY for recovery via available route. Delivery unconfirmed.",count(i));r.notify61=false;r.lastNotice61=millis();return true;}
      if(r.summary&&!r.pending){memcpy(key,cfg.u[i].key,32);char first[24]="time unknown",last[24]="time unknown";meshbotFormatTime(r.firstUTC,tzMinutes,first,sizeof(first));meshbotFormatTime(r.lastUTC,tzMinutes,last,sizeof(last));snprintf(out,150,"Recovery: %u cached packets queued for replay; captured %s to %s. Delivery unconfirmed.",r.batchCount,first,last);r.summary=false;return true;}
    }return false;}
  bool local(MyMesh& m,const char* command,char* out){if(strncmp(command,"bot dm",6)||(command[6]&&command[6]!=' '))return false;if(!init()){strcpy(out,"DM config unavailable.");return true;}
    if(!strcmp(command,"bot dm purge")||!strncmp(command,"bot dm purge ",13)){
      if(purgeAccess(command)!=2){strcpy(out,"Use bot dm purge me|all|FULL_KEY confirm; all deletes every DM candidate");return true;}
      char who[65]{};sscanf(command+13,"%64s",who);
      bool all=!strcmp(who,"all");uint8_t key[32]{};int user=-1;
      if(!all){if(!strcmp(who,"me"))memcpy(key,cfg.admin,32);else keyParse(who,key);
        user=find(key);if(user<0){strcpy(out,"No registered user for key");return true;}}
      if(!restored||!SPIFFS.totalBytes()){strcpy(out,"DM storage not ready; sync clock/contacts first");return true;}
      unsigned removed=0,failed=0;
      // Cancel queued replay for selected users. Keep registrations and settings intact.
      for(int i=0;i<N;i++)if(all||i==user){rt[i].pending=false;rt[i].summary=false;rt[i].budget=0;rt[i].batchCount=0;}
      for(int j=0;j<POOL;j++){
        char path[18];diskPath(j,path);bool memory=pool[j].seq&&(all||pool[j].owner==user);
        bool disk=SPIFFS.exists(path);bool targetDisk=all&&disk;
        if(!all&&disk){File f=SPIFFS.open(path,"r");DiskEntry d{};bool valid=f&&f.read((uint8_t*)&d,sizeof(d))==sizeof(d)&&f.size()==sizeof(d);if(f)f.close();
          if(!valid||d.magic!=0x4d424435||diskCRC(d)!=d.crc){failed++;storageErrors++;continue;}
          targetDisk=!memcmp(d.key,key,32);
        }
        if(!memory&&!targetDisk)continue;
        if(targetDisk&&!SPIFFS.remove(path)){failed++;storageErrors++;continue;}
        if(memory){pool[j]=Entry{};staged[j]=flooded[j]=false;}removed++;
      }
      snprintf(out,150,"DM purge %s: %u slots cleared, %u storage errors; registrations unchanged",failed?"PARTIAL":"OK",removed,failed);return true;
    }

    if(!strcmp(command,"bot dm route")){snprintf(out,150,"Route %s; auto <=%u hops; test flood %s; tx local %u direct %u flood %u waits %u",route61==0?"local":route61==2?"pull":"auto",pushHops61,flood61?"ON":"OFF",routeLocal61,routeDirect61,routeFlood61,routeWait61);return true;}
    if(!strcmp(command,"bot dm route local")||!strcmp(command,"bot dm route auto")||!strcmp(command,"bot dm route pull")||!strcmp(command,"bot dm flood on confirm")||!strcmp(command,"bot dm flood off")||!strncmp(command,"bot dm pushhops ",16)){uint8_t v[3]={route61,pushHops61,(uint8_t)flood61};if(!strcmp(command,"bot dm route local"))v[0]=0;else if(!strcmp(command,"bot dm route auto"))v[0]=1;else if(!strcmp(command,"bot dm route pull"))v[0]=2;else if(!strcmp(command,"bot dm flood on confirm"))v[2]=1;else if(!strcmp(command,"bot dm flood off"))v[2]=0;else{char extra;unsigned h;if(sscanf(command+16,"%u %c",&h,&extra)!=1||h>4){strcpy(out,"Use bot dm pushhops 0-4");return true;}v[1]=h;}if(store.putBytes("route61",v,3)!=3){strcpy(out,"Save failed");return true;}route61=v[0];pushHops61=v[1];flood61=v[2];cancelRoutes61();strcpy(out,"OK");return true;}
    if(!strcmp(command,"bot dm retain")){snprintf(out,150,"Favorite immediate retention %s",retainFavorites60?"ON":"OFF");return true;}
    if(!strcmp(command,"bot dm retain on")||!strcmp(command,"bot dm retain off")){uint8_t x=!strcmp(command,"bot dm retain on");if(store.putBytes("retain60",&x,1)!=1){strcpy(out,"Save failed");return true;}retainFavorites60=x;strcpy(out,"OK");return true;}
    if(!strcmp(command,"bot dm presence")){int stagedNow=0;for(bool x:staged)stagedNow+=x;snprintf(out,150,"stage %d total %u flash %u low-drop %u probe %u ok %u timeout %u pending %d",stagedNow,stagedCount,promoted,lowDiscard,probeSent,probeOK,probeTimeout,pendingProbe);return true;}
    if(!strcmp(command,"bot dm mode")||!strcmp(command,"bot dm probe")){snprintf(out,150,"Mode %s probe %s; observe %lus fresh %lus gap %lus idle %lus batch %u",adaptive?"adaptive":"legacy",probes?"ON":"OFF",(unsigned long)observation/1000,(unsigned long)freshness/1000,(unsigned long)probeGap/1000,(unsigned long)dmIdle/1000,batch);return true;}
    if(!strcmp(command,"bot dm mode adaptive")||!strcmp(command,"bot dm mode legacy")||!strcmp(command,"bot dm probe on")||!strcmp(command,"bot dm probe off")){if(!strncmp(command,"bot dm mode ",12)){bool next=!strcmp(command,"bot dm mode adaptive");if(!next)for(int j=0;j<POOL;j++)if(staged[j]){staged[j]=false;if(!persist(j))pool[j].seq=0;}adaptive=next;}else probes=!strcmp(command,"bot dm probe on");if(!probes||!adaptive){pendingProbe=-1;for(auto& p:presence)p.requested=false;}strcpy(out,saveOptions()?"OK":"Save failed");return true;}
    {char name[16],extra;unsigned long n;if(sscanf(command,"bot dm %15s %lu %c",name,&n,&extra)==2){uint32_t* target=nullptr;unsigned lo=60,hi=3600;if(!strcmp(name,"observe")){target=&observation;lo=30;hi=300;}else if(!strcmp(name,"fresh")){target=&freshness;hi=1800;}else if(!strcmp(name,"probegap"))target=&probeGap;else if(!strcmp(name,"idle")){target=&dmIdle;hi=86400;}else if(!strcmp(name,"batch")){if(n<1||n>3){strcpy(out,"Use batch 1-3");return true;}batch=n;strcpy(out,saveOptions()?"OK":"Save failed");return true;}if(target){if(n<lo||n>hi){strcpy(out,"Value out of range");return true;}*target=n*1000UL;strcpy(out,saveOptions()?"OK":"Save failed");return true;}}}
    if(!strcmp(command,"bot dm favorites")||!strcmp(command,"bot dm sync")){sync(m,true);int n=0;for(bool f:favorite)n+=f;snprintf(out,150,"Favorites %s; %d synced; %u no slot",favoritesEnabled?"ON":"OFF",n,favoriteOverflow);return true;}
    if(!strcmp(command,"bot dm favorites on")||!strcmp(command,"bot dm favorites off")){uint8_t v=!strcmp(command,"bot dm favorites on");if(store.putBytes("favorites",&v,1)!=1){strcpy(out,"Save failed");return true;}favoritesEnabled=v;sync(m,true);snprintf(out,150,"OK; Favorites %s; %u no slot",v?"ON":"OFF",favoriteOverflow);return true;}
    sync(m,true);
    if(!strcmp(command,"bot dm")||!strcmp(command,"bot dm status")){int u=0,p=0,q=0;for(int i=0;i<N;i++){u+=active(i);p+=cfg.u[i].role==1;if(active(i)){prune(i,millis());q+=count(i);}}snprintf(out,150,"DM capture %s replay %s; policy %s; users %d pending %d packets %d/64 (flash)",cfg.capture?"ON":"OFF",cfg.replay?"ON":"OFF",cfg.policy==0?"open":cfg.policy==1?"approval":"closed",u,p,q);return true;}
    if(!strcmp(command,"bot dm pool")){int used=0,comm=0;for(auto& e:pool)if(e.seq){used++;comm+=role(e.owner)!=3;}snprintf(out,150,"Pool %d/%d; community %d/%d; evict %u full %u",used,POOL,comm,POOL-PRIORITY_POOL,evicted,cacheFull);return true;}
    if(!strcmp(command,"bot dm debug")){snprintf(out,150,"capture %lu dup %lu collision %lu trigger %lu replay %lu poolfail %lu expired %lu",(unsigned long)captured,(unsigned long)duplicates,(unsigned long)ambiguous,(unsigned long)triggers,(unsigned long)replayed,(unsigned long)poolFail,(unsigned long)expired);return true;}
    if(!strcmp(command,"bot dm users")||!strncmp(command,"bot dm users ",13)){int start=0;if(command[12]&&sscanf(command+13,"%d",&start)!=1){strcpy(out,"Use bot dm users [0-31]");return true;}if(start<0||start>=N){strcpy(out,"Invalid user index");return true;}size_t used=0;out[0]=0;int i=start;for(;i<N;i++)if(role(i)){char item[45];auto* c=m.lookupContactByPubKey(cfg.u[i].key,32);snprintf(item,sizeof(item),"%d:%02X%02X r%d%s q%d %.12s; ",i,cfg.u[i].key[0],cfg.u[i].key[1],role(i),favorite[i]?"F":"",count(i),c?c->name:"");if(used+strlen(item)>115)break;strcpy(out+used,item);used+=strlen(item);}if(!used)strcpy(out,"No users in range");else if(i<N)snprintf(out+used,150-used,"next %d",i);return true;}
    char verb[16]{},arg[65]{},extra;int fields=sscanf(command,"bot dm %15s %64s %c",verb,arg,&extra);if(fields!=2){strcpy(out,"bot dm status/debug/users; capture/replay on/off; policy open/approval/closed; admin/grant/revoke KEY");return true;}
    if(!strcmp(verb,"capture")||!strcmp(verb,"replay")){if(strcmp(arg,"on")&&strcmp(arg,"off")){strcpy(out,"Use on/off");return true;}bool on=!strcmp(arg,"on");if(!strcmp(verb,"capture")){cfg.capture=on;if(!on){unsigned errorsBefore=storageErrors;for(int i=0;i<N;i++)clearUser(i);for(int j=0;j<POOL;j++)discard(j);bool saved=save();if(!saved||storageErrors!=errorsBefore){snprintf(out,150,"Capture OFF in RAM; config %s; %u storage errors; check storage",saved?"saved":"SAVE FAILED",storageErrors-errorsBefore);return true;}strcpy(out,"OK: capture OFF; DM cache cleared");return true;}}else{cfg.replay=on;for(auto& r:rt){r.pending=false;r.summary=false;}}strcpy(out,save()?"OK":"Save failed");return true;}
    if(!strcmp(verb,"policy")){if(!strcmp(arg,"open"))cfg.policy=0;else if(!strcmp(arg,"approval"))cfg.policy=1;else if(!strcmp(arg,"closed"))cfg.policy=2;else{strcpy(out,"Use open/approval/closed");return true;}strcpy(out,save()?"OK":"Save failed");return true;}
    uint8_t k[32];if(!keyParse(arg,k)){strcpy(out,"Need full 64 hex public key");return true;}if(!strcmp(verb,"admin")){memcpy(cfg.admin,k,32);strcpy(out,save()?"OK":"Save failed");return true;}
    int i=find(k);if(!strcmp(verb,"grant")){i=allocate(k,true);if(i<0){strcpy(out,"Table full");return true;}cfg.u[i].role=3;strcpy(out,save()?"OK":"Save failed");return true;}if(!strcmp(verb,"revoke")&&i>=0){if(favorite[i]){cfg.u[i].role=0;cfg.u[i].request=0;clearUser(i);strcpy(out,save()?"Manual grant removed; unstar contact to stop Favorite service.":"Save failed");}else{cfg.u[i]=User{};clearUser(i);strcpy(out,save()?"OK":"Save failed");}return true;}strcpy(out,"Unknown command/user");return true;}
};
