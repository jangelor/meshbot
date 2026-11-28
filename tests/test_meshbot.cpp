// Native test double: verifies service logic, not ESP32 filesystem or radio behavior.
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <cstdio>
#include <vector>
#define MAX_TEXT_LEN 160
#define MAX_PACKET_PAYLOAD 184
#define PAYLOAD_TYPE_TXT_MSG 2
#define PAYLOAD_VER_1 0
#define MSG_SEND_FAILED 0
#define ADV_TYPE_CHAT 1
uint32_t clock_ms=1000; uint32_t millis(){return clock_ms;}
namespace mesh { struct Packet { uint8_t header=8; uint16_t payload_len=20; uint8_t payload[MAX_PACKET_PAYLOAD]{}; int getPayloadType()const{return 2;} int getPayloadVer()const{return 0;} bool flood=false; bool isRouteFlood()const{return flood;} bool hasTransportCodes()const{return false;} }; struct Utils {static void sha256(uint8_t* out,int n,const uint8_t* in,int size){for(int i=0;i<n;i++)out[i]=in[i%size]^0xa5;}}; }
struct ContactInfo {struct {uint8_t pub_key[32];} id{};char name[32]{};uint8_t type=ADV_TYPE_CHAT,flags=0;bool isFav()const{return flags&1;} bool isRemoteCLIAllowed()const{return flags&16;}};
struct ChannelDetails {struct {uint8_t secret[32];} channel{};char name[32]{};};
class MyMesh {public:
 ChannelDetails channels[40]{}; ContactInfo users[2]{};std::vector<std::string> sent;uint32_t seq=100;
 uint32_t testUTC=1790001000u; uint8_t nonceSeq=0;
 uint32_t meshbotUTC(){return testUTC;}
 void meshbotSetUTC(uint32_t t){testUTC=t;}
 void meshbotRandom(uint8_t* b,size_t n){for(size_t i=0;i<n;i++)b[i]=++nonceSeq;}
 void meshbotSaveChannels(){}
 void meshbotSaveContacts(){}
 uint32_t lastProbeTag=0; int probes=0; bool meshbotProbe(ContactInfo&,uint32_t& tag,uint32_t& timeout){tag=++seq;lastProbeTag=tag;timeout=30000;probes++;return true;}
 bool setChannel(int c,const ChannelDetails& d){if(c<0||c>=40)return false;channels[c]=d;return true;}
 bool getChannel(int c,ChannelDetails& d){if(c<0||c>=40)return false;d=channels[c];return true;}
 struct Iterator {int i=0;bool hasNext(const MyMesh* m,ContactInfo& c){if(i>=2)return false;c=m->users[i++];return true;}};
 Iterator startContactsIterator(){return Iterator{};}
 ContactInfo* lookupContactByPubKey(const uint8_t* key,int n){for(auto& p:users)if(!memcmp(key,p.id.pub_key,n))return &p;return nullptr;}
 int sendMessage(const ContactInfo&,uint32_t,uint8_t,const char* s,uint32_t& ack,uint32_t& timeout){sent.push_back(s);ack=++seq;timeout=1000;return 2;}
};
#define cli() do {} while(0)
#define bit(b) (1UL << (b))
#include "../MeshBot.h"
int main(){
 MyMesh m;strcpy(m.channels[2].name,"Family");m.channels[2].channel.secret[0]=5;
 memset(m.users[0].id.pub_key,0x12,32);strcpy(m.users[0].name,"Alice");memset(m.users[1].id.pub_key,0x34,32);strcpy(m.users[1].name,"Bob");
 MeshBot b;char reply[166]; auto runCLI=[&](const char* cmd){assert(b.handleBotCLI(m,cmd,reply));};
 auto key=std::string(64,'0');for(int i=0;i<64;i+=2){key[i]='1';key[i+1]='2';}
 runCLI("bot dm mode legacy");assert(!strcmp(reply,"OK"));
 runCLI("bot archive 2 on");assert(!strcmp(reply,"OK"));runCLI(("bot grant 2 "+key).c_str());assert(!strcmp(reply,"OK"));runCLI("bot on");assert(!strcmp(reply,"OK"));
 auto tick=[&](MeshBot& bot){clock_ms+=10000;bot.loop(m,[]{return 1790000000u;},false);};
 auto ack=[&](MeshBot& bot){uint32_t a=m.seq;assert(bot.ack(m,(uint8_t*)&a)==&m.users[0]);};
 for(int i=0;i<105;i++){std::string s="Bob: msg "+std::to_string(i);b.channel(m,2,1790000000+i,1790000000+i,s.c_str());}
 assert(b.dm(m,m.users[1],"LAST Family 5"));tick(b);assert(m.sent.back().find("access denied")!=std::string::npos);{uint32_t a=m.seq;assert(b.ack(m,(uint8_t*)&a)==&m.users[1]);}
 assert(b.dm(m,m.users[0],"LAST Family 2"));tick(b);assert(m.sent.back().find("msg 104")!=std::string::npos);ack(b);tick(b);assert(m.sent.back().find("msg 103")!=std::string::npos);ack(b);
 // A fresh instance loads persistent config and scans the bounded ring.
 assert(b.handleBotCLI(m,"bot timezone +08:00",reply)&&!strcmp(reply,"OK"));
 assert(b.handleBotCLI(m,"bot timezone +14:01",reply)&&strstr(reply,"Usage"));
 assert(b.handleBotCLI(m,"bot timezone -12:01",reply)&&strstr(reply,"Usage"));
 assert(b.handleBotCLI(m,"bot timezone +05:60",reply)&&strstr(reply,"Usage"));
 char tztest[24]{};assert(meshbotFormatTime(1790000000u,480,tztest,sizeof(tztest))&&strstr(tztest,"+0800"));
 MeshBot c;assert(c.handleBotCLI(m,"bot timezone",reply)&&strstr(reply,"+0800"));clock_ms+=20000;assert(c.dm(m,m.users[0],"LAST 2 1"));tick(c);assert(m.sent.back().find("msg 104")!=std::string::npos&&m.sent.back().find("+0800")!=std::string::npos);ack(c);
 clock_ms+=20000;assert(c.dm(m,m.users[0],"SUBSCRIBE Family"));tick(c);assert(m.sent.back().find("Subscribed to Family [2]. Use CATCHUP Family")!=std::string::npos);ack(c);
 clock_ms+=31*60*1000; c.channel(m,2,1790000150,1790000150,"Bob: new msg");c.heard(m,m.users[0]);tick(c);tick(c);assert(m.sent.back()=="Possibly missed: Family [2]: 1. CATCHUP Family");ack(c);
 clock_ms+=20000;assert(c.dm(m,m.users[0],"CATCHUP Family"));tick(c);assert(m.sent.back().find("new msg")!=std::string::npos);ack(c);
 // Ambiguous names still display their name and provide a numeric retrieval token.
 strcpy(m.channels[3].name,"Family");clock_ms+=20000;assert(c.dm(m,m.users[0],"SUBSCRIBE 2"));tick(c);assert(m.sent.back().find("CATCHUP 2")!=std::string::npos);ack(c);
 m.channels[3].name[0]=0;clock_ms+=20000;assert(c.dm(m,m.users[0],"UNSUBSCRIBE Family"));tick(c);assert(m.sent.back()=="Unsubscribed from Family [2]. History access unchanged.");ack(c);
 // Key change disables retrieval until explicitly re-enabled and authorized again.
 m.channels[2].channel.secret[0]=7;clock_ms+=20000;assert(c.dm(m,m.users[0],"LAST Family 1"));tick(c);assert(m.sent.back().find("not authorized")!=std::string::npos);ack(c);
 // v0.2 diagnostics and open PING (only, no archive disclosure).
 clock_ms+=31000;assert(c.dm(m,m.users[1],"PING"));tick(c);assert(m.sent.back()=="MeshBot v0.4.1 online.");uint32_t probe=m.seq;assert(c.ack(m,(uint8_t*)&probe)==&m.users[1]);
 assert(c.dm(m,m.users[1],"LAST Family 1"));clock_ms+=31000;tick(c);tick(c);assert(m.sent.back().find("access denied")!=std::string::npos);probe=m.seq;assert(c.ack(m,(uint8_t*)&probe)==&m.users[1]);
 clock_ms+=31000;assert(c.dm(m,m.users[1],"HELP CHECK"));tick(c);assert(m.sent.back().find("basic telemetry")!=std::string::npos);probe=m.seq;assert(c.ack(m,(uint8_t*)&probe)==&m.users[1]);
 clock_ms+=31000;assert(c.dm(m,m.users[0],"HELP CATCHUP"));tick(c);assert(m.sent.back().find("newest first")!=std::string::npos);ack(c);
 assert(c.handleBotCLI(m,"bot debug",reply));assert(strstr(reply,"adv 1")&&strstr(reply,"known 1"));
 assert(c.handleBotCLI(m,"bot channels",reply));assert(strstr(reply,"2:off Family"));
 assert(c.handleBotCLI(m,"bot idle 60",reply)&&!strcmp(reply,"OK"));
 assert(c.handleBotCLI(m,"bot ble off",reply)&&!strcmp(reply,"OK"));
 MeshBot d;assert(d.handleBotCLI(m,"bot idle",reply)&&strstr(reply,"60 seconds"));assert(d.handleBotCLI(m,"bot queue",reply)&&strstr(reply,"BLE TX OFF"));
 clock_ms+=31000;assert(d.dm(m,m.users[1],"PING"));clock_ms+=10000;size_t prev=m.sent.size();d.loop(m,[]{return 1790000000u;},false,true);assert(m.sent.size()==prev);
 assert(d.handleBotCLI(m,"bot ble on",reply));d.loop(m,[]{return 1790000000u;},false,true);assert(m.sent.size()==prev+1);probe=m.seq;assert(d.ack(m,(uint8_t*)&probe)==&m.users[1]);
 assert(d.handleBotCLI(m,"bot archive Family on",reply)&&!strcmp(reply,"OK"));assert(d.handleBotCLI(m,("bot grant Family "+key).c_str(),reply)&&!strcmp(reply,"OK"));
 clock_ms+=20000;assert(d.dm(m,m.users[0],"SUBSCRIBE Family"));tick(d);ack(d);clock_ms+=61000;d.channel(m,2,1790000200,1790000200,"Bob: short idle test");d.heard(m,m.users[0]);tick(d);tick(d);assert(m.sent.back().find("Possibly missed:")!=std::string::npos);ack(d);
 assert(d.handleBotCLI(m,"bot seen 0",reply)&&strstr(reply,"backlog 1"));
 // Independent DM service with no channel configured for Bob.
 clock_ms+=31000;assert(d.dm(m,m.users[1],"JOIN",true));tick(d);assert(m.sent.back().find("registered")!=std::string::npos);probe=m.seq;assert(d.ack(m,(uint8_t*)&probe)==&m.users[1]);
 mesh::Packet pkt;pkt.payload[0]=0x34;pkt.payload[1]=0x12;pkt.payload[4]=7;d.capture(pkt,0x99,1790000300);d.capture(pkt,0x99,1790000300);pkt.payload[4]=8;d.capture(pkt,0x99,1790000301);
 assert(d.handleBotCLI(m,"bot dm debug",reply)&&strstr(reply,"capture 2 dup 1"));
 assert(d.handleBotCLI(m,"bot dm replay on",reply)&&!strcmp(reply,"OK"));clock_ms+=61000;d.heard(m,m.users[1],true);clock_ms+=6000;
 int replays=0;std::vector<int> contents;auto send=[&](uint8_t h,const uint8_t* p,uint16_t n){assert(h==8&&n==20&&p[0]==0x34&&p[1]==0x12);contents.push_back(p[4]);replays++;return true;};
 d.replayTick(false,false,send);assert(replays==1);clock_ms+=11000;d.replayTick(false,false,send);assert(replays==2&&contents[0]==7&&contents[1]==8);clock_ms+=11000;d.replayTick(false,false,send);assert(replays==2);
 MeshBot e;assert(e.handleBotCLI(m,"bot dm status",reply)&&strstr(reply,"users 1")&&strstr(reply,"packets 2"));
 // Approval mode and reserved priority users, using independent DM registry.
 assert(e.handleBotCLI(m,"bot dm policy approval",reply)&&!strcmp(reply,"OK"));
 assert(e.handleBotCLI(m,("bot dm admin "+key).c_str(),reply)&&!strcmp(reply,"OK"));
 clock_ms+=31000;assert(e.dm(m,m.users[1],"LEAVE",true));tick(e);probe=m.seq;assert(e.ack(m,(uint8_t*)&probe)==&m.users[1]);
 clock_ms+=31000;assert(e.dm(m,m.users[1],"JOIN",true));tick(e);assert(m.sent.back().find("pending approval")!=std::string::npos);probe=m.seq;assert(e.ack(m,(uint8_t*)&probe)==&m.users[1]);
 tick(e);tick(e);assert(m.sent.back().find("DM JOIN 1: Bob")!=std::string::npos);ack(e);
 clock_ms+=31000;assert(e.dm(m,m.users[0],"YES 1",true));tick(e);assert(m.sent.back()=="Request processed.");ack(e);
 e.heard(m,m.users[1],true);tick(e);tick(e);assert(m.sent.back().find("approved")!=std::string::npos);probe=m.seq;assert(e.ack(m,(uint8_t*)&probe)==&m.users[1]);
 assert(e.handleBotCLI(m,("bot dm grant "+key).c_str(),reply)&&!strcmp(reply,"OK"));assert(e.handleBotCLI(m,"bot dm users",reply)&&strstr(reply,"0:1212 r3"));
 // Favorites are an overlay on existing grants, and don't confer admin or channel ACL.
 DMRecovery fav; char out[166];m.users[1].flags=1;fav.sync(m,true);
 assert(fav.local(m,"bot dm users",out)&&strstr(out,"r3F"));
 m.users[1].flags=0;fav.sync(m,true);assert(fav.local(m,"bot dm users",out)&&strstr(out,"r2")&&!strstr(out,"r3F"));
 // Remove community registration, then favorite-only admission even in closed policy.
 assert(fav.command(m.users[1],"LEAVE",out,true));assert(fav.local(m,"bot dm policy closed",out));
 m.users[1].flags=1;fav.sync(m,true);assert(fav.local(m,"bot dm status",out)&&strstr(out,"users 2"));
 fav.capture(pkt,0x99,1790000300);assert(fav.local(m,"bot dm status",out)&&strstr(out,"packets 1"));
 assert(!fav.command(m.users[1],"YES 1",out,true));
 DMRecovery restart;restart.sync(m,true);assert(restart.local(m,"bot dm users",out)&&strstr(out,"r3F"));
 m.users[1].flags=0;restart.sync(m,true);assert(restart.local(m,"bot dm status",out)&&strstr(out,"users 1"));
 m.users[1].flags=1;fav.sync(m,true);assert(fav.local(m,"bot dm favorites off",out));assert(fav.local(m,"bot dm status",out)&&strstr(out,"users 1")&&strstr(out,"packets 0"));
 DMRecovery off;off.sync(m,true);assert(off.local(m,"bot dm favorites",out)&&strstr(out,"OFF"));
 assert(off.local(m,"bot dm favorites on",out));assert(off.local(m,"bot dm status",out)&&strstr(out,"users 2"));
 m.users[1].type=2;off.sync(m,true);assert(off.local(m,"bot dm status",out)&&strstr(out,"users 1"));
 // Fill shared cache with community traffic and ensure reserved priority capacity.
 assert(off.local(m,"bot dm policy open",out));
 for(int j=0;j<12;j++){ContactInfo contact;memset(contact.id.pub_key,0x40+j,32);assert(off.command(contact,"JOIN",out,true));assert(strstr(out,"registered"));pkt.payload[0]=0x40+j;for(int k=0;k<5;k++){pkt.payload[4]=k;off.capture(pkt,0x99,1790000400);}}
 assert(off.local(m,"bot dm pool",out)&&strstr(out,"Pool 48/64")&&strstr(out,"community 48/48"));
 pkt.payload[0]=0x12;pkt.payload[1]=0x34;for(int k=0;k<11;k++){pkt.payload[4]=k;off.capture(pkt,0x99,1790000400);}
 assert(off.local(m,"bot dm pool",out)&&strstr(out,"Pool 58/64")&&strstr(out,"community 48/48"));
 // New community traffic may evict community only, not priority records.
 pkt.payload[0]=0x4B;pkt.payload[4]=99;off.capture(pkt,0x99,1790000400);
 assert(off.local(m,"bot dm pool",out)&&strstr(out,"Pool 58/64"));
 assert(off.local(m,"bot dm capture off",out));assert(off.local(m,"bot dm pool",out)&&strstr(out,"Pool 0/64"));
 // Remote admin is separate from Favorite, native CLI permission required, no fallback.
 MeshBot remote;const uint32_t utc=1790000500; m.users[0].flags=0;m.users[1].flags=17;
 assert(remote.handleBotCLI(m,"bot remote",reply)&&strstr(reply,"OFF"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot status",utc,utc,reply)&&!reply[0]);
 m.users[0].flags=16;
 assert(remote.handleRemoteCLI(m,m.users[0],"bot status",utc,utc,reply)&&strstr(reply,"locally"));
 assert(remote.handleBotCLI(m,"bot remote on",reply)&&!strcmp(reply,"OK"));
 assert(remote.handleRemoteCLI(m,m.users[1],"bot status",utc,utc,reply)&&!reply[0]);
 assert(remote.handleRemoteCLI(m,m.users[0],"  AB| bot status",utc,utc,reply)&&!strncmp(reply,"AB|MeshBot v0.4.1",16));
 assert(!remote.handleRemoteCLI(m,m.users[0],"get name",utc,utc,reply));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot dm replay on",utc,utc,reply)&&strstr(reply,"local bot CLI only"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot dm capture off",utc,utc,reply)&&strstr(reply,"local bot CLI only"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot erase 2",utc,utc,reply)&&strstr(reply,"local bot CLI only"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot remote off",utc,utc,reply)&&strstr(reply,"local bot CLI only"));
 assert(remote.handleRemoteCLI(m,m.users[0],("bot dm admin "+key).c_str(),utc,utc,reply)&&strstr(reply,"local bot CLI only"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot idle 90",0,utc,reply)&&strstr(reply,"timestamp stale"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot idle 90",utc-121,utc,reply)&&strstr(reply,"timestamp stale"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot idle 90",utc+31,utc,reply)&&strstr(reply,"timestamp stale"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot idle 90",utc,utc,reply)&&!strcmp(reply,"OK"));
 assert(remote.handleRemoteCLI(m,m.users[0],"bot idle 30",utc,utc,reply)&&strstr(reply,"duplicate"));
 MeshBot remoteRestart;assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot idle 30",utc,utc+1,reply)&&strstr(reply,"duplicate"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot idle",utc,utc,reply)&&strstr(reply,"90 seconds"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot dm policy closed",utc+1,utc+1,reply)&&!strcmp(reply,"OK"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot dm status",utc+1,utc+1,reply)&&strstr(reply,"closed"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot dm users 0",utc,utc,reply)&&!strstr(reply,"local bot CLI only"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot dm users 0 garbage",utc,utc,reply)&&strstr(reply,"local bot CLI only"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[1],"bot timezone -05:30",utc+2,utc+2,reply)&&!reply[0]);
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot timezone -05:30",utc+2,utc+2,reply)&&!strcmp(reply,"OK"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot timezone",utc+2,utc+2,reply)&&strstr(reply,"-0530"));
 assert(remoteRestart.handleBotCLI(m,"bot timezone UTC",reply)&&!strcmp(reply,"OK"));
 // Clock bootstrap with bad RTC: require both admin permissions and fresh challenge.
 m.testUTC=10;
 assert(remoteRestart.handleBotCLI(m,"bot clock status",reply)&&strstr(reply,"not set"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[1],"bot clock sync",utc+10,10,reply)&&!reply[0]);
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot clock sync",utc+10,10,reply)&&strstr(reply,"0102030405060708"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot clock sync bad",utc+11,10,reply)&&strstr(reply,"new"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot clock sync 0102030405060708",utc+11,10,reply)&&strstr(reply,"plausible"));assert(m.testUTC==utc+11);
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot clock sync 0102030405060708",utc+12,m.testUTC,reply)&&strstr(reply,"new"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot time 1790002000",utc+12,m.testUTC,reply)&&strstr(reply,"local bot CLI only"));
 assert(remoteRestart.handleBotCLI(m,"bot time 99999999999999999999",reply)&&strstr(reply,"Usage"));
 assert(remoteRestart.handleBotCLI(m,"bot time 1790000000",reply)&&strstr(reply,"backwards"));
 assert(remoteRestart.handleBotCLI(m,"bot time 1790001000",reply)&&m.testUTC==1790001000u);
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot clock sync",1790001001,m.testUTC,reply)&&strstr(reply,"090a0b0c0d0e0f10"));
 clock_ms+=120001;
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot clock sync 090a0b0c0d0e0f10",1790001002,m.testUTC,reply)&&strstr(reply,"new"));
 assert(remoteRestart.handleBotCLI(m,"bot remote off",reply)&&!strcmp(reply,"OK"));
 assert(remoteRestart.handleRemoteCLI(m,m.users[0],"bot status",utc,utc,reply)&&strstr(reply,"locally"));
 // Multiple named channels, spaces in a name, and paginated status under long labels.
 MeshBot named; assert(named.handleBotCLI(m,"bot idle 60",reply));
 for(int ch=3;ch<=8;ch++){
   snprintf(m.channels[ch].name,sizeof(m.channels[ch].name),"Test channel %d with long name",ch);
   m.channels[ch].channel.secret[0]=ch+20;
   assert(named.handleBotCLI(m,("bot archive "+std::to_string(ch)+" on").c_str(),reply)&&!strcmp(reply,"OK"));
   assert(named.handleBotCLI(m,("bot grant "+std::to_string(ch)+" "+key).c_str(),reply)&&!strcmp(reply,"OK"));
   clock_ms+=20000;assert(named.dm(m,m.users[0],("SUBSCRIBE "+std::to_string(ch)).c_str()));tick(named);
   assert(m.sent.back().find("CATCHUP "+std::to_string(ch))!=std::string::npos);ack(named);
 }
 clock_ms+=61000;for(int ch=3;ch<=8;ch++)named.channel(m,ch,1790000600,1790000600,"Bob: queued");
 named.heard(m,m.users[0]);tick(named);tick(named);
 assert(m.sent.back().find("Test channel 3 with long name [3]:1")!=std::string::npos);
 assert(m.sent.back().find("more. STATUS")!=std::string::npos);assert(m.sent.back().size()<=MAX_TEXT_LEN);ack(named);
 clock_ms+=20000;assert(named.dm(m,m.users[0],"STATUS"));tick(named);assert(m.sent.back().find("More: STATUS")!=std::string::npos);assert(m.sent.back().size()<=MAX_TEXT_LEN);ack(named);
 clock_ms+=20000;assert(named.dm(m,m.users[0],"STATUS 8"));tick(named);assert(m.sent.back().find("Test channel 8 with long name [8]:1")!=std::string::npos);ack(named);
 // v0.3.5: new hashtag works without an existing channel, and preserves ordinary private channels.
 MeshBot dyn; assert(dyn.handleBotCLI(m,"bot autochannel on",reply));assert(dyn.handleBotCLI(m,"bot history",reply)&&strstr(reply,"default 5; max 10"));
 m.users[0].flags=1; m.users[0].type=ADV_TYPE_CHAT;
 strcpy(m.channels[10].name,"Protected");m.channels[10].channel.secret[0]=0x88;
 strcpy(m.channels[9].name,"#private");m.channels[9].channel.secret[0]=0x99;
 clock_ms+=31000;assert(dyn.dm(m,m.users[0],"SUBSCRIBE #private"));tick(dyn);assert(m.sent.back().find("restricted")!=std::string::npos);ack(dyn);
 clock_ms+=31000;assert(dyn.dm(m,m.users[0],"SUBSCRIBE #fresh"));tick(dyn);assert(m.sent.back().find("Subscribed to #fresh [11]")!=std::string::npos);ack(dyn);
 assert(!strcmp(m.channels[10].name,"Protected")&&m.channels[10].channel.secret[0]==0x88);
 uint8_t derived[32]{};mesh::Utils::sha256(derived,16,(const uint8_t*)"#fresh",6);assert(!memcmp(derived,m.channels[11].channel.secret,32));
 clock_ms+=61000;for(int i=0;i<12;i++)dyn.channel(m,11,1790000700+i,1790000700+i,("Bob: fresh "+std::to_string(i)).c_str());dyn.heard(m,m.users[0]);tick(dyn);tick(dyn);assert(m.sent.back().find("Possibly missed:")!=std::string::npos);ack(dyn);clock_ms+=31000;assert(dyn.dm(m,m.users[0],"STATUS 11"));tick(dyn);assert(m.sent.back().find("#fresh [11]:12")!=std::string::npos);ack(dyn);
 clock_ms+=31000;assert(dyn.dm(m,m.users[0],"CATCHUP #fresh 10"));tick(dyn);assert(m.sent.back().find("fresh 11")!=std::string::npos);ack(dyn);assert(dyn.dm(m,m.users[0],"STOP"));
 MeshBot continuing;clock_ms+=31000;assert(continuing.dm(m,m.users[0],"CATCHUP #fresh 9"));for(int i=10;i>=2;i--){tick(continuing);assert(m.sent.back().find("fresh "+std::to_string(i))!=std::string::npos);ack(continuing);}tick(continuing);assert(m.sent.back().find("2 more possibly missed in #fresh")!=std::string::npos);ack(continuing);
 MeshBot resumed;clock_ms+=31000;assert(resumed.dm(m,m.users[0],"CATCHUP #fresh 10"));for(int i=1;i>=0;i--){tick(resumed);assert(m.sent.back().find("fresh "+std::to_string(i))!=std::string::npos);ack(resumed);}
 clock_ms+=31000;assert(resumed.dm(m,m.users[0],"LAST #fresh 10"));for(int i=11;i>=2;i--){tick(resumed);assert(m.sent.back().find("fresh "+std::to_string(i))!=std::string::npos);ack(resumed);}
 // Remote/local retrieval limits survive restart; STOP cancels only the requester's active job.
 assert(resumed.handleBotCLI(m,"bot history max 8",reply)&&!strcmp(reply,"OK"));assert(resumed.handleBotCLI(m,"bot history default 6",reply)&&!strcmp(reply,"OK"));
 MeshBot limited;assert(limited.handleBotCLI(m,"bot history",reply)&&strstr(reply,"default 6; max 8"));clock_ms+=31000;assert(limited.dm(m,m.users[0],"LAST #fresh 10"));tick(limited);ack(limited);assert(limited.dm(m,m.users[0],"STOP"));assert(limited.handleBotCLI(m,"bot queue",reply)&&strstr(reply,"job idle"));
 // Flash cache reload and corruption isolation. Capture must be enabled and clock synced.
 DMRecovery persistent;assert(persistent.local(m,"bot dm capture on",out));persistent.sync(m,true);pkt.payload[0]=0x12;pkt.payload[1]=0x34;pkt.payload[4]=42;persistent.capture(pkt,0x99,1790000990);pkt.payload[4]=43;persistent.capture(pkt,0x99,1790000991);
 DMRecovery reload;reload.sync(m,true);assert(reload.local(m,"bot dm pool",out)&&strstr(out,"Pool 2/64"));assert(SPIFFS.exists("/mbdm00.dat")&&SPIFFS.exists("/mbdm01.dat"));SPIFFS.files["/mbdm00.dat"][0]^=0xff;
 DMRecovery corrupt;corrupt.sync(m,true);assert(corrupt.local(m,"bot dm pool",out)&&strstr(out,"Pool 1/64"));assert(corrupt.storageStatus(out)&&strstr(out,"storage errors 1"));assert(!SPIFFS.exists("/mbdm00.dat"));
 assert(corrupt.local(m,"bot dm replay on",out));int attempts=0;auto transmit=[&](uint8_t,const uint8_t*,uint16_t){attempts++;return true;};
 for(int i=0;i<4;i++){DMRecovery again;again.sync(m,true);again.heard(m.users[0].id.pub_key,true,1000);clock_ms+=6000;again.tick(false,transmit);}assert(attempts==3);
 // v0.3.7 private policy overlay, authenticated remote writes and key isolation.
 MeshBot family; m.users[0].flags=16; m.users[1].type=ADV_TYPE_CHAT; m.users[1].flags=1;
 strcpy(m.channels[1].name,"PrivateFamily");m.channels[1].channel.secret[0]=0xA7;
 assert(family.handleBotCLI(m,"bot remote on",reply)&&!strcmp(reply,"OK"));
 const uint32_t t=1790002000;
 assert(family.handleRemoteCLI(m,m.users[1],"bot archive PrivateFamily on",t,t,reply)&&!reply[0]);
 assert(family.handleRemoteCLI(m,m.users[0],"bot archive PrivateFamily on",t,t,reply)&&!strcmp(reply,"OK"));
 assert(family.handleRemoteCLI(m,m.users[0],"bot channel PrivateFamily favorites",t+1,t+1,reply)&&!strcmp(reply,"OK"));
 assert(family.handleRemoteCLI(m,m.users[0],"bot channel PrivateFamily whitelist",t+1,t+1,reply)&&strstr(reply,"duplicate"));
 assert(family.handleRemoteCLI(m,m.users[0],"bot channel PrivateFamily",t,t,reply)&&strstr(reply,"policy favorites"));
 family.channel(m,1,t,t,"Alice: private message");
 clock_ms+=31000;assert(family.dm(m,m.users[1],"SUBSCRIBE PrivateFamily"));tick(family);assert(m.sent.back().find("Subscribed to PrivateFamily")!=std::string::npos);probe=m.seq;assert(family.ack(m,(uint8_t*)&probe)==&m.users[1]);
 MeshBot familyRestart;assert(familyRestart.handleBotCLI(m,"bot channel PrivateFamily",reply)&&strstr(reply,"policy favorites"));
 clock_ms+=31000;assert(familyRestart.dm(m,m.users[1],"LAST PrivateFamily 1"));tick(familyRestart);assert(m.sent.back().find("private message")!=std::string::npos);probe=m.seq;assert(familyRestart.ack(m,(uint8_t*)&probe)==&m.users[1]);
 // Cancel pending private delivery when a Favorite is unstarred, even before the sync interval.
 clock_ms+=31000;assert(familyRestart.dm(m,m.users[1],"LAST PrivateFamily 1"));size_t sentBefore=m.sent.size();m.users[1].flags=0;tick(familyRestart);assert(m.sent.size()==sentBefore);
 // Unstarred administrator lacks private access until explicitly granted, despite admin authority.
 clock_ms+=31000;assert(familyRestart.dm(m,m.users[0],"LAST PrivateFamily 1"));tick(familyRestart);assert(m.sent.back().find("not authorized")!=std::string::npos);ack(familyRestart);
 assert(familyRestart.handleRemoteCLI(m,m.users[0],("bot grant PrivateFamily "+key).c_str(),t+2,t+2,reply)&&!strcmp(reply,"OK"));
 assert(familyRestart.handleRemoteCLI(m,m.users[0],"bot channel PrivateFamily explicit",t+3,t+3,reply)&&!strcmp(reply,"OK"));
 clock_ms+=31000;assert(familyRestart.dm(m,m.users[0],"LAST PrivateFamily 1"));tick(familyRestart);assert(m.sent.back().find("private message")!=std::string::npos);ack(familyRestart);
 // Restore Bob's exact key for explicit DM priority grant (0x34 repeated).
 std::string bobKey;for(int j=0;j<32;j++)bobKey+="34";
 assert(familyRestart.handleRemoteCLI(m,m.users[0],("bot dm grant "+bobKey).c_str(),t+5,t+5,reply)&&!strcmp(reply,"OK"));
 assert(familyRestart.handleRemoteCLI(m,m.users[0],"bot channel PrivateFamily whitelist",t+6,t+6,reply)&&!strcmp(reply,"OK"));
 clock_ms+=31000;assert(familyRestart.dm(m,m.users[1],"LAST PrivateFamily 1"));tick(familyRestart);assert(m.sent.back().find("private message")!=std::string::npos);probe=m.seq;assert(familyRestart.ack(m,(uint8_t*)&probe)==&m.users[1]);
 assert(familyRestart.handleRemoteCLI(m,m.users[0],("bot dm revoke "+bobKey).c_str(),t+7,t+7,reply)&&!strcmp(reply,"OK"));
 m.channels[1].channel.secret[0]=0xA8;
 assert(familyRestart.handleRemoteCLI(m,m.users[0],"bot archive PrivateFamily on",t+8,t+8,reply)&&strstr(reply,"locally"));assert(SPIFFS.exists("/mb01.dat"));
 assert(familyRestart.handleBotCLI(m,"bot archive PrivateFamily on",reply)&&!strcmp(reply,"OK"));
 assert(familyRestart.handleBotCLI(m,"bot channel PrivateFamily",reply)&&strstr(reply,"policy explicit"));assert(!SPIFFS.exists("/mb01.dat"));
 assert(familyRestart.handleRemoteCLI(m,m.users[0],"bot erase PrivateFamily",t+9,t+9,reply)&&strstr(reply,"local bot CLI only"));
 // Adaptive mode: stage without flash, lower priority after positive reachability; retain floods.
 DMRecovery adaptive;adaptive.sync(m,true);assert(adaptive.local(m,"bot dm mode adaptive",out));assert(adaptive.local(m,"bot dm capture off",out));assert(adaptive.local(m,"bot dm capture on",out));
 assert(adaptive.local(m,("bot dm grant "+key).c_str(),out));assert(adaptive.local(m,"bot dm observe 30",out));assert(adaptive.local(m,"bot dm fresh 60",out));assert(adaptive.local(m,"bot dm probegap 60",out));
 assert(adaptive.command(m.users[0],"CHECK",out,true));assert(adaptive.presenceTick(m,false));uint32_t tag=m.lastProbeTag;assert(!adaptive.probeResponse(m.users[1].id.pub_key,(uint8_t*)&tag,4));assert(adaptive.probeResponse(m.users[0].id.pub_key,(uint8_t*)&tag,4));
 pkt.payload[0]=0x12;pkt.payload[1]=0x34;pkt.payload[4]=88;pkt.flood=false;adaptive.capture(pkt,0x99,m.testUTC);assert(!SPIFFS.exists("/mbdm00.dat"));clock_ms+=31000;adaptive.presenceTick(m,false);assert(adaptive.local(m,"bot dm presence",out)&&strstr(out,"low-drop 1"));
 pkt.flood=true;adaptive.capture(pkt,0x99,m.testUTC);clock_ms+=31000;adaptive.presenceTick(m,false);assert(m.probes==2);tag=m.lastProbeTag;assert(adaptive.probeResponse(m.users[0].id.pub_key,(uint8_t*)&tag,4));adaptive.presenceTick(m,false);assert(SPIFFS.exists("/mbdm00.dat"));
 assert(adaptive.local(m,"bot dm presence",out)&&strstr(out,"flash 1"));
 assert(familyRestart.handleBotCLI(m,"bot favorite Bob on",reply)&&!strcmp(reply,"Favorite updated")&&m.users[1].isFav());assert(familyRestart.handleBotCLI(m,"bot favorite Bob off",reply)&&!m.users[1].isFav());
 // Confirm timeout is not a delivery assertion, and passive fallback persists candidate.
 clock_ms+=61000;pkt.payload[4]=89;pkt.flood=false;adaptive.capture(pkt,0x99,m.testUTC);clock_ms+=31000;assert(adaptive.presenceTick(m,false));clock_ms+=33000;adaptive.presenceTick(m,false);assert(adaptive.local(m,"bot dm presence",out)&&strstr(out,"timeout 1")&&strstr(out,"flash 2"));
 // A freshly restarted instance uses passive mode until explicit CHECK again.
 DMRecovery passive;passive.sync(m,true);int probeBefore=m.probes;pkt.payload[4]=90;passive.capture(pkt,0x99,m.testUTC);clock_ms+=31000;passive.presenceTick(m,false);assert(m.probes==probeBefore);assert(passive.local(m,"bot dm presence",out)&&strstr(out,"flash 1"));
 // First public hashtag subscription enrolls an unregistered known companion in open mode.
 MeshBot simple;assert(simple.handleBotCLI(m,"bot dm policy open",reply));assert(simple.handleBotCLI(m,"bot autochannel on",reply));clock_ms+=31000;assert(simple.dm(m,m.users[1],"SUBSCRIBE #newuser"));tick(simple);assert(m.sent.back().find("Subscribed to #newuser")!=std::string::npos);
 puts("PASS: display timezone persistence and remote authorization, topic help, newest-first history and STOP/resume across reboot");
 puts("PASS: timeout retention, passive restart fallback, one-command hashtag subscription");
 puts("PASS: adaptive staging, keyed tagged response, demand probe, low-suspicion discard, flood retention, Favorite mutation");
 puts("PASS: private channel policy persistence, Favorite revocation, priority whitelist, manual ACL preservation, remote grants, and key-change safety");
 puts("PASS: dynamic hashtag creation, protected private channel, vacant slot allocation, 10-message retrieval, catch-up cursor after reboot, STOP, persistent retrieval limits, flash packet corruption isolation");
 puts("PASS: named subscription replies, duplicate/space fallback, bounded multi-channel notice and paginated status");
 puts("PASS: remote CLI dual authentication, local enable gate, prefix, fail-closed allowlist, clock freshness, persistent anti-replay watermark");
 puts("PASS: shared cache capacity, priority reservation, per-user quota, clearing cache");
 puts("PASS: Favorites overlay, closed registration, persistence, demotion, no admin escalation, non-chat filtering");
 puts("PASS: approval request, admin notification, approval, subscriber confirmation, reserved priority slot");
 puts("PASS: DM registration independent of channel, dedup, local replay, unique packet per burst, persistent registration / persistent cache");
 puts("PASS: ring rollover, restart, ACL, last, subscribe, activity notice, catchup, key-change isolation");
 return 0;
}
