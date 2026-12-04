#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
// Bounds: 2 envelope bytes + at most 184 RF payload bytes.
struct RegionalJob {
  char claim[33]{}; uint8_t raw[186]{}; uint16_t size=0; uint32_t expires=0, issued=0, requestAt=0; bool flood=false;
  static int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
  static bool parse(const char* s,size_t n,RegionalJob& out){
    out=RegionalJob{}; if(n==1&&s[0]=='-')return true;
    if(n<99||n>429||s[n-11]!='|')return false;
    uint64_t issued=0;for(size_t i=n-10;i<n;i++){if(s[i]<'0'||s[i]>'9')return false;issued=issued*10+s[i]-'0';}
    if(issued<1577836800ULL||issued>0xffffffffULL)return false;
    n-=11;
    if(n<88||n>418||s[32]!='|'||s[43]!='|'||s[45]!='|'||(n-46)%2||(s[44]!='Z'&&s[44]!='F'))return false;
    RegionalJob j{}; for(int i=0;i<32;i++)if(hex(s[i])<0)return false;memcpy(j.claim,s,32);
    uint64_t exp=0;for(int i=33;i<43;i++){if(s[i]<'0'||s[i]>'9')return false;exp=exp*10+s[i]-'0';}if(exp>0xffffffffULL)return false;
    j.expires=(uint32_t)exp;j.issued=(uint32_t)issued;if(exp<=issued||exp-issued>20)return false;j.flood=s[44]=='F';j.size=(n-46)/2;
    for(size_t i=46;i<n;i+=2){int a=hex(s[i]),b=hex(s[i+1]);if(a<0||b<0)return false;j.raw[(i-46)/2]=(uint8_t)(a*16+b);}
    if(j.raw[0]!=5||j.raw[1]!=0||j.size<21||(j.size-5)%16)return false;
    out=j;return true;
  }
  // Conservative relative budget: start at HTTP request, not receipt, and
  // subtract one second for server timestamp rounding. No wall-clock offset.
  bool fresh(uint32_t now)const{return claim[0]&&expires>issued&&expires-issued>1&&expires-issued<=20&&(uint32_t)(now-requestAt)<(expires-issued-1)*1000UL;}
  bool validStamp(uint32_t stamp)const{return (uint64_t)stamp<=(uint64_t)issued+15&&(uint64_t)stamp+165>=issued;}
  enum Reason { OK=1, STATE=2, LEASE=3, BUSY=4, COOLDOWN=5, CHANNEL=6, DECRYPT=7, STAMP=8, PATH=9, MEMORY=10 };
  static const char* reason(int code){switch(code){case OK:return "ok";case STATE:return "state";case LEASE:return "lease";case BUSY:return "busy";case COOLDOWN:return "cooldown";case CHANNEL:return "channel";case DECRYPT:return "decrypt";case STAMP:return "stamp";case PATH:return "path";case MEMORY:return "memory";default:return "unknown";}}
};
