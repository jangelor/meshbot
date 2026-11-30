#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
// No live authorization in this development protocol. Separate NVS namespace.
struct MBSetupRecord {
  uint32_t magic=0x4d425634;
  char gateway[20]{}, mesh[49]{}, key[65]{}, ssid[33]{}, password[64]{};
  static int nibble(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
  static bool decode(const char* p,size_t n,char* dst,size_t cap){
    if(n%2||n/2>=cap)return false;
    for(size_t i=0;i<n;i+=2){int a=nibble(p[i]),b=nibble(p[i+1]);if(a<0||b<0)return false;unsigned c=a*16+b;if(c<32||c==127)return false;dst[i/2]=(char)c;}dst[n/2]=0;return true;
  }
  bool valid()const{
    if(magic!=0x4d425634||!memchr(gateway,0,sizeof(gateway))||!memchr(mesh,0,sizeof(mesh))||!memchr(key,0,sizeof(key))||!memchr(ssid,0,sizeof(ssid))||!memchr(password,0,sizeof(password)))return false;
    if(strlen(gateway)!=19||strncmp(gateway,"gw-",3)||!mesh[0]||strlen(key)!=64||!ssid[0])return false;
    for(const char* p=gateway+3;*p;p++)if(nibble(*p)<0)return false;
    for(const char* p=key;*p;p++)if(nibble(*p)<0)return false;
    for(const char* p=mesh;*p;p++)if(!(*p>='a'&&*p<='z')&&!(*p>='0'&&*p<='9')&&*p!='-'&&*p!='_')return false;
    for(const char* p=ssid;*p;p++)if((unsigned char)*p<32||*p==127)return false;
    for(const char* p=password;*p;p++)if((unsigned char)*p<32||*p==127)return false;
    size_t n=strlen(password);return n==0||n>=8;
  }
  static bool parse(const char* line,MBSetupRecord& out){
    if(strncmp(line,"MBSETUP1 PUT ",13))return false;
    MBSetupRecord x{};const char* p=line+13;char* dst[]={x.gateway,x.mesh,x.key,x.ssid,x.password};size_t cap[]={sizeof(x.gateway),sizeof(x.mesh),sizeof(x.key),sizeof(x.ssid),sizeof(x.password)};
    for(int i=0;i<5;i++){const char* q=i==4?p+strlen(p):strchr(p,' ');if(!q||!decode(p,q-p,dst[i],cap[i]))return false;p=q+(i!=4);}
    if(!x.valid())return false;
    out=x;return true;
  }
};
