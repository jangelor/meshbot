#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "SetupRecord.h"
// Physical USB only. No credential readback, no radio commands, no permission from client.
inline bool mbSetupUSB(const char* line){
  if(!strcmp(line,"MBSETUP1 HELLO")){Serial.println("MBSETUP1 READY STAGED");return true;}
  if(!strcmp(line,"MBSETUP1 STATUS")){
    Preferences p;MBSetupRecord x{};bool ok=false;
    if(p.begin("mbsetup64",true)){ok=p.getBytesLength("record")==sizeof(x)&&p.getBytes("record",&x,sizeof(x))==sizeof(x)&&x.valid();p.end();}
    Serial.println(ok?"MBSETUP1 STORED STAGED":"MBSETUP1 EMPTY");return true;
  }
  if(!strncmp(line,"MBSETUP1 PUT ",13)){
    MBSetupRecord x{};if(!MBSetupRecord::parse(line,x)){Serial.println("MBSETUP1 ERROR INVALID");return true;}
    Preferences p;bool ok=false;
    if(p.begin("mbsetup64",false)){ok=p.putBytes("record",&x,sizeof(x))==sizeof(x);MBSetupRecord check{};ok=ok&&p.getBytes("record",&check,sizeof(check))==sizeof(check)&&check.valid()&&!memcmp(&x,&check,sizeof(x));p.end();}
    Serial.println(ok?"MBSETUP1 SAVED STAGED":"MBSETUP1 ERROR STORAGE");return true;
  }
  if(!strcmp(line,"MBSETUP1 EXIT")){Serial.println("MBSETUP1 BYE");return true;}
  return false;
}
