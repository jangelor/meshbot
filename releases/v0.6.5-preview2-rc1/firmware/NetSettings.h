#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
// NVS blob: fixed layout, no pointers or credentials in diagnostics.
struct NetSettings {
  uint32_t magic;
  char ssid[33], password[64], url[193], token[129], listener[49];
  static bool set(char* dst,size_t cap,const char* s) {
    size_t n=strlen(s); if(n>=cap)return false;
    for(size_t i=0;i<n;i++)if((unsigned char)s[i]<32||(unsigned char)s[i]==127)return false;
    memset(dst,0,cap); memcpy(dst,s,n); return true;
  }
  static bool name(const char* s){if(!*s)return false;for(;*s;s++)if(!alpha(*s)&&!digit(*s)&&*s!='-'&&*s!='_')return false;return true;}
  static bool alpha(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
  static bool digit(char c){return c>='0'&&c<='9';}
  static bool hex(char c){return digit(c)||(c>='a'&&c<='f')||(c>='A'&&c<='F');}
  static bool validToken(const char* s){size_t n=strlen(s);if(n<32||n>128)return false;for(;*s;s++)if(!hex(*s))return false;return true;}
  static bool validURL(const char* s){if(strncmp(s,"https://",8))return false; const char* p=s+8;const char* start=p;while(alpha(*p)||digit(*p)||*p=='.'||*p=='-')p++;if(p==start)return false;if(*p==':'){unsigned port=0;int n=0;for(++p;digit(*p);p++){if(++n>5)return false;port=port*10+(*p-'0');}if(!n||!port||port>65535)return false;}if(*p!='/'||!p[1])return false;for(;*p;p++)if(!alpha(*p)&&!digit(*p)&&*p!='_'&&*p!='-'&&*p!='.'&&*p!='/')return false;return true;}
  bool valid()const {return magic==0x4d4e3531u&&memchr(ssid,0,sizeof(ssid))&&memchr(password,0,sizeof(password))&&memchr(url,0,sizeof(url))&&memchr(token,0,sizeof(token))&&memchr(listener,0,sizeof(listener))&&validURL(url)&&name(listener)&&(!token[0]||validToken(token));}
  bool provisioned()const{return valid()&&ssid[0]&&validToken(token);}
  bool sameScope(const NetSettings& other)const{return !strcmp(url,other.url)&&!strcmp(listener,other.listener);}
};
