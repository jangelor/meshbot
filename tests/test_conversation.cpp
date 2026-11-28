// Uses the same native test doubles as the v0.3.9 regression suite.
#define main v039_regression_main
#include "test_meshbot.cpp"
#undef main
int main(){
 using L=BotLanguage;
 auto p=L::parse("Can you send me the last five messages from Family?");assert(p.intent==L::LAST&&p.count==5&&!strcmp(p.channel,"family"));
 p=L::parse("Did I miss any messages?");assert(p.intent==L::BACKLOG);
 p=L::parse("Do I have any private messages?");assert(p.intent==L::MAIL);
 p=L::parse("Please resend my missed DMs");assert(p.intent==L::RETRY);
 p=L::parse("Please do not resend my DMs");assert(p.intent==L::UNKNOWN);
 p=L::parse("Send me the latest three from this group");assert(p.intent==L::LAST&&p.relative&&p.count==3);
 p=L::parse("Can I join your service?");assert(p.intent==L::JOIN);
 p=L::parse("What's new in #meshcoreph?");assert(p.intent==L::BACKLOG&&!strcmp(p.channel,"#meshcoreph"));
 MyMesh m;strcpy(m.channels[2].name,"Family");m.channels[2].channel.secret[0]=5;
 memset(m.users[0].id.pub_key,0x12,32);strcpy(m.users[0].name,"Alice");m.users[0].flags=1;
 memset(m.users[1].id.pub_key,0x34,32);strcpy(m.users[1].name,"Bob");
 MeshBot b;char reply[166];auto runCLI=[&](const char* cmd){assert(b.handleBotCLI(m,cmd,reply));};
 runCLI("bot on");runCLI("bot archive 2 on");runCLI("bot channel Family favorites");runCLI("bot timezone +08:00");runCLI("bot dm policy open");
 auto step=[&](){clock_ms+=10000;b.loop(m,[]{return 1790000000u;},false);};
 auto next=[&](int user,const char* needle){size_t old=m.sent.size();for(int i=0;i<8&&m.sent.size()==old;i++)step();assert(m.sent.size()==old+1);assert(m.sent.back().find(needle)!=std::string::npos);uint32_t a=m.seq;assert(b.ack(m,(uint8_t*)&a)==&m.users[user]);};
 auto ask=[&](int u,const char* q,const char* expect){clock_ms+=31000;assert(b.dm(m,m.users[u],q,true));next(u,expect);};
 for(int i=0;i<5;i++)b.channel(m,2,1790000000+i,1790000000+i,("Alice: record "+std::to_string(i)).c_str());
 ask(1,"Can I join your service?","Welcome!");
 ask(1,"Did I miss any messages?","candidate packets");assert(m.sent.back().find("Family")==std::string::npos);
 ask(1,"Send me the last five messages from Family","not authorized");assert(m.sent.back().find("record")==std::string::npos);
 ask(0,"Send me the last two messages from Family","record 4");assert(m.sent.back().find("+0800")!=std::string::npos);next(0,"record 3");
 ask(0,"Send me the latest three from this group","record 4");next(0,"record 3");next(0,"record 2");
 ask(0,"More please","LAST shows recent messages");
 ask(0,"What groups are available?","Family");
 ask(0,"Did I miss any messages in Family?","No subscription estimate");
 ask(0,"SUBSCRIBE Family","Subscribed to Family");clock_ms+=31*60000;b.channel(m,2,1790000500,1790000500,"Alice: pending 1");b.channel(m,2,1790000501,1790000501,"Alice: pending 2");
 // Natural backlog query must not advance the persistent catchup cursor.
 assert(b.dm(m,m.users[0],"Did I miss anything in Family?"));next(0,"2 potentially missed");
 // Drain any automatic notice if queued before the followup; next request starts after cooldown.
 clock_ms+=31000;assert(b.dm(m,m.users[0],"More please"));next(0,"pending 2");next(0,"pending 1");
 ask(0,"Please resend my missed DMs","replay is disabled");runCLI("bot errors");assert(strstr(reply,"denied or unavailable"));
 ask(1,"Can you explain quantum physics?","didn't understand");runCLI("bot errors");assert(strstr(reply,"unknown intent"));
 // Queue during an active history job, and re-check permissions before execution.
 clock_ms+=31000;assert(b.dm(m,m.users[0],"LAST Family 2"));assert(b.dm(m,m.users[1],"PING"));runCLI("bot queue");assert(strstr(reply,"pending 1/6"));next(0,"pending 2");next(0,"pending 1");next(1,"online");
 clock_ms+=31000;assert(b.dm(m,m.users[1],"PING"));assert(b.dm(m,m.users[0],"LAST Family 1"));m.users[0].flags=0;next(1,"online");next(0,"access denied");
 // STOP cancels only the requesting station's queued request.
 clock_ms+=31000;assert(b.dm(m,m.users[1],"PING"));assert(b.dm(m,m.users[0],"HELP"));assert(b.dm(m,m.users[0],"STOP"));runCLI("bot queue");assert(strstr(reply,"pending 0/6"));next(1,"online");
 // Expire queued work without RF retry storms.
 clock_ms+=31000;assert(b.dm(m,m.users[1],"PING"));assert(b.dm(m,m.users[0],"HELP"));clock_ms+=181000;b.loop(m,[]{return 1790000000u;},false); // first job may still be sent; acknowledge it
 {uint32_t a=m.seq;b.ack(m,(uint8_t*)&a);}step();runCLI("bot stats");assert(strstr(reply,"expired 1"));
 puts("PASS: English parsing, welcome, authorized context, combined backlog, newest-first MORE, error replies, queue, revocation, STOP and expiry");
}
