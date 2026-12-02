#pragma once
#include <initializer_list>
// Small English intent parser. Exact token matching, no model or external service.
// Does not interpret administrator commands, permissions, or quoted message content.
class BotLanguage {
public:
  enum Intent { UNKNOWN, PING, HELP, JOIN, MAIL, RETRY, BACKLOG, GROUPS, LAST, CATCHUP, MORE, INFO };
  struct Parsed { Intent intent=UNKNOWN; int count=0; char channel[32]{}; bool invalid=false, relative=false; };
  static Parsed parse(const char* input) {
    Parsed p; char b[MAX_TEXT_LEN+1]{}; size_t z=0;
    for(size_t i=0;input[i]&&z<MAX_TEXT_LEN;i++){unsigned char c=input[i]; if(c>='A'&&c<='Z')c+=32; if(c=='?'||c==','||c=='!'||(c=='.'&&(!input[i+1]||input[i+1]==' ')))c=' '; b[z++]=c;}
    char* words[32]{}; int n=0; char* save=nullptr; for(char* t=strtok_r(b," \t\r\n",&save);t&&n<32;t=strtok_r(nullptr," \t\r\n",&save))words[n++]=t;
    if(!n)return p;
    // Limit free-form parsing to request-like openings (also prevents bot-to-bot reply loops).
    const char* lead=words[0];bool opening=false;for(const char* x:{"hi","hello","hey","can","could","would","please","did","do","have","are","what","which","show","send","give","get","retrieve","catch","resend","recover","retry","more","any","is","i","how","what's","whats"})if(!strcmp(lead,x))opening=true;if(!opening)return p;
    auto has=[&](const char* x){for(int i=0;i<n;i++)if(!strcmp(words[i],x))return true;return false;};
    auto is=[&](int i,const char* x){return i<n&&!strcmp(words[i],x);};
    bool message=has("messages")||has("message")||has("anything")||has("dms")||has("dm");
    bool request=has("send")||has("show")||has("retrieve")||has("give")||has("get")||has("resend")||has("recover")||has("retry")||has("catch");
    bool privateMsg=has("private")||has("dms")||has("dm");
    bool last=has("last")||has("latest")||has("recent");
    int anchor=-1; for(int i=0;i<n-1;i++)if(is(i,"from")||is(i,"in")||is(i,"on"))anchor=i+1;
    p.relative=anchor>=0&&(is(anchor,"this")||is(anchor,"that"));
    if(anchor>=0&&!is(anchor,"this")&&!is(anchor,"that")&&!is(anchor,"the")&&!is(anchor,"my")){size_t k=strlen(words[anchor]);if(k<sizeof(p.channel))memcpy(p.channel,words[anchor],k+1);else p.invalid=true;}
    for(int i=0;i<n;i++)if(words[i][0]=='#'){size_t k=strlen(words[i]);if(k<sizeof(p.channel))memcpy(p.channel,words[i],k+1);else p.invalid=true;}
    for(int i=0;i<n;i++){if(i==anchor)continue;const char* w=words[i];int v=0;if(!strcmp(w,"one"))v=1;else if(!strcmp(w,"two"))v=2;else if(!strcmp(w,"three"))v=3;else if(!strcmp(w,"four"))v=4;else if(!strcmp(w,"five"))v=5;else if(!strcmp(w,"six"))v=6;else if(!strcmp(w,"seven"))v=7;else if(!strcmp(w,"eight"))v=8;else if(!strcmp(w,"nine"))v=9;else if(!strcmp(w,"ten"))v=10;else if(*w>='0'&&*w<='9'){char* e;long x=strtol(w,&e,10);if(!*e){if(x<1||x>10)p.invalid=true;else v=(int)x;}}if(v){if(v>10)p.invalid=true;else p.count=v;}}
    // Never infer a mutating admin/leave/unsubscribe operation from free-form language.
    if(has("not")||has("don't")||has("dont")||has("never")||has("no"))return p;
    if(is(0,"more")&&(n==1||is(1,"please"))){p.intent=MORE;return p;}
    if((has("online")&&has("you"))||(n==1&&(is(0,"hello")||is(0,"hi")||is(0,"hey")))){p.intent=PING;return p;}
    if(has("how")&&(has("work")||has("works")||has("recovery"))){p.intent=INFO;return p;}
    if(has("help")||(has("what")&&has("you")&&has("do"))){p.intent=HELP;return p;}
    if(!has("how")&&!has("what")&&!has("if")&&(has("register")||has("join")||has("subscribe"))&&(has("service")||has("bot")||has("recovery")||privateMsg)){p.intent=JOIN;return p;}
    if((has("groups")||has("channels"))&&(has("what")||has("what's")||has("whats")||has("which")||has("available")||has("list"))){p.intent=GROUPS;return p;}
    if(privateMsg&&(has("resend")||has("recover")||has("retry")||(has("send")&&(has("missed")||has("miss"))))&&!p.channel[0]){p.intent=RETRY;return p;}
    if(privateMsg&&!p.channel[0]&&(message||has("any"))){p.intent=MAIL;return p;}
    if(last&&(message||request)){p.intent=LAST;return p;}
    if((has("catch")&&has("up"))||(request&&(has("missed")||has("miss"))&&p.channel[0])){p.intent=CATCHUP;return p;}
    if((has("miss")||has("missed")||has("new")||has("any"))&&(message||(has("what")&&has("miss"))||((has("what's")||has("whats"))&&has("new")))){p.intent=BACKLOG;return p;}
    return p;
  }
};
