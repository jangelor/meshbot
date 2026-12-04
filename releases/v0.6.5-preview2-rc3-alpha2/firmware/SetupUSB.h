#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "GatewayProfile.h"
// New profile is written as a single NVS record and read back before activation.
inline bool mbLoadProfile(MBGatewayProfile& x){Preferences p;if(!p.begin("mbsetup64",true))return false;bool ok=p.getBytesLength("profile")==sizeof(x)&&p.getBytes("profile",&x,sizeof(x))==sizeof(x)&&x.valid();p.end();return ok;}
inline bool mbProfileExists(){Preferences p;if(!p.begin("mbsetup64",true))return false;bool exists=p.isKey("profile");p.end();return exists;}
// Physical USB only. No credential readback, no radio commands, no permission from client.
inline bool mbSetupUSB(const char* line){
  if(!strcmp(line,"MBSETUP1 HELLO")){Serial.println("MBSETUP1 READY PROFILE2");return true;}
  if(!strncmp(line,"MBSETUP1 PROFILE ",17)){
    MBGatewayProfile x{};if(!MBGatewayProfile::parse(line,x)){Serial.println("MBSETUP1 ERROR INVALID");return true;}
    Preferences p;bool ok=false;if(p.begin("mbsetup64",false)){ok=p.putBytes("profile",&x,sizeof(x))==sizeof(x);MBGatewayProfile check{};ok=ok&&p.getBytes("profile",&check,sizeof(check))==sizeof(check)&&check.valid()&&!memcmp(&x,&check,sizeof(x));p.end();}
    Serial.println(ok?"MBSETUP1 SAVED PROFILE2":"MBSETUP1 ERROR STORAGE");return true;
  }
  if(!strcmp(line,"MBSETUP1 START")){
    MBGatewayProfile x{};if(!mbLoadProfile(x)){Serial.println("MBSETUP1 ERROR PROFILE");return true;}
#ifdef MESHBOT_FORCE_MAINTENANCE
    Serial.println("MBSETUP1 ERROR RECOVERY_BUILD");return true;
#else
    Preferences p;bool ok=false;if(p.begin("mbmode52",false)){uint8_t one=1,zero=0;ok=p.putBytes("trial",&zero,1)==1&&p.putBytes("proven54",&zero,1)==1&&p.putBytes("v54",&one,1)==1&&p.putBytes("mode",&one,1)==1;p.end();}
    if(!ok){Serial.println("MBSETUP1 ERROR MODE");return true;}
    Serial.println("MBSETUP1 STARTING RX");Serial.flush();delay(500);ESP.restart();return true;
#endif
  }
  if(!strcmp(line,"MBSETUP1 STATUS")){
    MBGatewayProfile profile{};if(mbLoadProfile(profile)){Serial.println("MBSETUP1 STORED PROFILE2");return true;}
    if(mbProfileExists()){Serial.println("MBSETUP1 ERROR PROFILE");return true;}
    Preferences p;MBSetupRecord x{};bool ok=false;
    if(p.begin("mbsetup64",true)){ok=p.getBytesLength("record")==sizeof(x)&&p.getBytes("record",&x,sizeof(x))==sizeof(x)&&x.valid();p.end();}
    Serial.println(ok?"MBSETUP1 STORED STAGED":"MBSETUP1 EMPTY");return true;
  }
  if(!strncmp(line,"MBSETUP1 PUT ",13)){
    if(mbProfileExists()){Serial.println("MBSETUP1 ERROR USE_PROFILE2");return true;}
    MBSetupRecord x{};if(!MBSetupRecord::parse(line,x)){Serial.println("MBSETUP1 ERROR INVALID");return true;}
    Preferences p;bool ok=false;
    if(p.begin("mbsetup64",false)){ok=p.putBytes("record",&x,sizeof(x))==sizeof(x);MBSetupRecord check{};ok=ok&&p.getBytes("record",&check,sizeof(check))==sizeof(check)&&check.valid()&&!memcmp(&x,&check,sizeof(x));p.end();}
    Serial.println(ok?"MBSETUP1 SAVED STAGED":"MBSETUP1 ERROR STORAGE");return true;
  }
  if(!strcmp(line,"MBSETUP1 EXIT")){Serial.println("MBSETUP1 BYE");return true;}
  return false;
}
