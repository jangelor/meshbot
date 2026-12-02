#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
// Bounds: 2 envelope bytes + at most 184 RF payload bytes.
struct RegionalJob {
  char claim[33]{}; uint8_t raw[186]{}; uint16_t size=0; uint32_t expires=0; bool flood=false;
  static int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
  static bool parse(const char* s,size_t n,RegionalJob& out){
    out=RegionalJob{}; if(n==1&&s[0]=='-')return true;
    if(n<88||n>418||s[32]!='|'||s[43]!='|'||s[45]!='|'||(n-46)%2||(s[44]!='Z'&&s[44]!='F'))return false;
    RegionalJob j{}; for(int i=0;i<32;i++)if(hex(s[i])<0)return false;memcpy(j.claim,s,32);
    uint64_t exp=0;for(int i=33;i<43;i++){if(s[i]<'0'||s[i]>'9')return false;exp=exp*10+s[i]-'0';}if(exp>0xffffffffULL)return false;
    j.expires=(uint32_t)exp;j.flood=s[44]=='F';j.size=(n-46)/2;
    for(size_t i=46;i<n;i+=2){int a=hex(s[i]),b=hex(s[i+1]);if(a<0||b<0)return false;j.raw[(i-46)/2]=(uint8_t)(a*16+b);}
    if(j.raw[0]!=5||j.raw[1]!=0||j.size<21||(j.size-5)%16)return false;
    out=j;return true;
  }
  bool fresh(uint32_t utc,uint32_t age)const{return claim[0]&&utc>=1577836800UL&&utc<expires&&expires-utc<=10&&age<10000UL;}
};
