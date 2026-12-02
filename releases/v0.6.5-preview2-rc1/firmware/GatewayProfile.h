#pragma once
#include "SetupRecord.h"
// Fixed-size physical USB profile, separate from legacy staged record.
struct MBGatewayProfile {
  uint32_t magic=0x4d425032;
  MBSetupRecord setup{};
  uint32_t freq=915075, bw=125000, sf=9, cr=5;
  bool radioValid() const {
    const uint32_t widths[]={7800,10400,15600,20800,31250,41700,62500,125000,250000,500000};
    bool good=false;for(auto w:widths)if(bw==w)good=true;
    return freq>=850000&&freq<=930000&&good&&sf>=5&&sf<=12&&cr>=5&&cr<=8;
  }
  bool valid() const {return magic==0x4d425032&&setup.valid()&&radioValid();}
  static bool number(const char* s,uint32_t& out){if(!*s)return false;uint32_t n=0;for(;*s;s++){if(*s<'0'||*s>'9'||n>1000000)return false;n=n*10+(*s-'0');}out=n;return true;}
  static bool parse(const char* line,MBGatewayProfile& out){
    // Prefix kept as MBSETUP1 for the existing bounded serial transport.
    const char* prefix="MBSETUP1 PROFILE ";if(strncmp(line,prefix,strlen(prefix)))return false;
    size_t n=strlen(line+strlen(prefix));if(n>=490)return false;
    char buf[512]{};memcpy(buf,"MBSETUP1 PUT ",13);memcpy(buf+13,line+strlen(prefix),n+1);
    MBGatewayProfile p{};uint32_t* fields[]={&p.freq,&p.bw,&p.sf,&p.cr};
    for(int i=3;i>=0;i--){char* q=strrchr(buf,' ');if(!q||!number(q+1,*fields[i]))return false;*q=0;}
    if(!MBSetupRecord::parse(buf,p.setup)||!p.valid())return false;out=p;return true;
  }
};
