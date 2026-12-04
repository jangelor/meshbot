#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp32-hal-cpu.h>
#include <string.h>
#include "SetupUSB.h"

struct MeshBotMode {
  bool gateway=false,pending=false,target=false,storageOK=false,cpuOK=false,trial=false;
  uint32_t restartAt=0;
};
inline MeshBotMode& meshbotModeState(){static MeshBotMode s;return s;}
inline bool meshbotGatewayMode(){return meshbotModeState().gateway;}
inline bool meshbotModeChanging(){return meshbotModeState().pending;}
inline bool meshbotModePut(const char* key,uint8_t b){Preferences p;if(!p.begin("mbmode52",false))return false;bool ok=p.putBytes(key,&b,1)==1;p.end();return ok;}
inline bool meshbotSaveMode(bool gateway){return meshbotModePut("mode",gateway?1:0);}
inline uint8_t meshbotModeGet(Preferences& p,const char* key){uint8_t b=0;if(p.getBytesLength(key)==1)p.getBytes(key,&b,1);return b;}
inline void meshbotModeBoot(){
  auto& s=meshbotModeState();s=MeshBotMode{};auto reason=esp_reset_reason();
  Preferences p;if(p.begin("mbmode52",false)){
    s.storageOK=true;bool wasGateway=meshbotModeGet(p,"mode")==1;
    bool first=meshbotModeGet(p,"v54")!=1;
    bool trial=meshbotModeGet(p,"trial")==1;
    bool proven=meshbotModeGet(p,"proven54")==1;
    bool crash=reason==ESP_RST_TASK_WDT||reason==ESP_RST_INT_WDT||reason==ESP_RST_WDT||reason==ESP_RST_PANIC||reason==ESP_RST_BROWNOUT;
    // A proven gateway can survive normal power loss even during a reconnect.
    // First trial and all crash resets still fall back to maintenance.
    s.gateway=wasGateway&&!first&&(!trial||proven)&&!crash;
#ifdef MESHBOT_FORCE_MAINTENANCE
    s.gateway=false;
#endif
    if(!s.gateway){uint8_t zero=0;
      s.storageOK=(p.putBytes("proven54",&zero,1)==1)&&s.storageOK;s.storageOK=(p.putBytes("mode",&zero,1)==1)&&s.storageOK;s.storageOK=(p.putBytes("trial",&zero,1)==1)&&s.storageOK;}
    uint8_t one=1;if(first)s.storageOK=(p.putBytes("v54",&one,1)==1)&&s.storageOK;
    p.end();if(!s.storageOK)s.gateway=false;
    if(wasGateway&&!s.gateway)Serial.println("NET: safety fallback to maintenance (upgrade/reset/trial/override)");
  }
  Serial.printf("MeshBot gateway v0.6.5-preview2-rc3-a2: %s (BLE %s, WiFi controlled start) reset=%d\n",s.gateway?"GATEWAY":"MAINTENANCE",s.gateway?"OFF":"ON",(int)reason);
}
// Before any radio-specific setup. A physical USB command can recover even if later setup stalls.
inline void meshbotEarlyRecovery(){
  auto& s=meshbotModeState();
  Serial.println("MBSETUP1: 12s USB setup window; meshbot maintenance available");
  char line[512]{};size_t n=0;bool overflow=false;uint32_t until=millis()+12000UL;bool setup=false;
  while((int32_t)(millis()-until)<0){
    for(int i=0;i<64&&Serial.available();i++){
      int c=Serial.read();if(c<0)break;
      if(c=='\r'||c=='\n'){
        line[n]=0;
        if(!overflow&&!strcmp(line,"MBSETUP1 HELLO")){if(!setup){setup=true;until=millis()+120000UL;}mbSetupUSB(line);}
        else if(setup&&!overflow&&mbSetupUSB(line)){if(!strcmp(line,"MBSETUP1 EXIT"))return;}
        else if(!overflow&&!strcmp(line,"meshbot maintenance")){
          if(meshbotSaveMode(false)){s.gateway=false;meshbotModePut("trial",0);meshbotModePut("proven54",0);Serial.println("NET: maintenance selected before radio init");return;}
          Serial.println("NET: mode save failed");
        }n=0;overflow=false;
      }else if(!overflow){if(c>=32&&c<127&&n<sizeof(line)-1)line[n++]=(char)c;else overflow=true;}
    }delay(10);
  }
}
inline void meshbotPrepareGateway(){auto& s=meshbotModeState();if(!s.gateway)return;
  s.cpuOK=setCpuFrequencyMhz(240)&&getCpuFrequencyMhz()==240;
  Serial.printf("NET: gateway CPU %u MHz; WiFi starts only after main loop if autostart enabled\n",(unsigned)getCpuFrequencyMhz());
}
// Persist marker before driver operation. A reset in an unproven trial -> maintenance.
inline bool meshbotBeginWifiTrial(){auto& s=meshbotModeState();if(!s.gateway||s.pending||!s.cpuOK)return false;if(s.trial)return true;
  if(!meshbotModePut("trial",1))return false;s.trial=true;return true;
}
inline void meshbotFinishWifiTrial(){auto& s=meshbotModeState();if(s.trial&&meshbotModePut("proven54",1)&&meshbotModePut("trial",0)){s.trial=false;Serial.println("NET: healthy WiFi trial committed");}}
inline void meshbotModeMemory(char* reply){const uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
  snprintf(reply,150,"Internal free %lu; largest %lu; min %lu; PSRAM free %lu bytes",
    (unsigned long)heap_caps_get_free_size(caps),(unsigned long)heap_caps_get_largest_free_block(caps),(unsigned long)heap_caps_get_minimum_free_size(caps),(unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));}
inline bool meshbotRequestMode(bool target,char* reply){auto& s=meshbotModeState();
#ifdef MESHBOT_FORCE_MAINTENANCE
  if(target){strcpy(reply,"Recovery build; install normal firmware first");return true;}
#endif
  if(s.pending){strcpy(reply,"Mode change pending; reboot soon");return true;}
  if(s.gateway==target){strcpy(reply,target?"Already gateway":"Already maintenance");return true;}
  if(!meshbotSaveMode(target)){strcpy(reply,"Mode save failed; unchanged");return true;}
  s.target=target;s.pending=true;s.restartAt=millis()+15000UL;
  snprintf(reply,150,"Saved %s mode; reboot in 15s; queue retained",target?"gateway":"maintenance");return true;
}
inline void meshbotModeReport(char* reply){auto& s=meshbotModeState();snprintf(reply,150,"v0.6.5-preview2-rc3-a2 %s; BLE %s; WiFi %s; CPU %uMHz; %s",s.gateway?"GATEWAY":"MAINTENANCE",s.gateway?"OFF":"ON",s.gateway?"managed":"OFF",(unsigned)getCpuFrequencyMhz(),s.pending?"reboot pending":s.trial?"trial active":s.storageOK?"mode saved":"NVS unavailable");}
using MeshBotUSBHandler=bool(*)(const char*,char*);
inline void meshbotModeTick(MeshBotUSBHandler handler=nullptr){auto& s=meshbotModeState();
  if(s.gateway){static char line[512]{};static size_t n=0;static bool overflow=false;
    for(int i=0;i<64&&Serial.available();i++){int c=Serial.read();if(c<0)break;
      if(c=='\r'||c=='\n'){if(n&&!overflow){line[n]=0;char reply[150]{};
        if(!strcmp(line,"meshbot maintenance")){meshbotRequestMode(false,reply);Serial.println(reply);}
        else if(!strcmp(line,"meshbot status")){meshbotModeReport(reply);Serial.println(reply);meshbotModeMemory(reply);Serial.println(reply);}
        else if(!strncmp(line,"MBSETUP1 SERVICE ",17)){
          const char* action=line+17;const char* cmd=nullptr;
          if(!strcmp(action,"NET_STATUS"))cmd="meshbot net report status";
          else if(!strcmp(action,"NET_ON"))cmd="meshbot net report on";
          else if(!strcmp(action,"NET_OFF"))cmd="meshbot net report off";
          else if(!strcmp(action,"CLOCK"))cmd="meshbot clock status";
          else if(!strcmp(action,"REGIONAL_STATUS"))cmd="meshbot bridge regional status";
          else if(!strcmp(action,"REGIONAL_ON"))cmd="meshbot bridge regional on";
          else if(!strcmp(action,"REGIONAL_OFF"))cmd="meshbot bridge regional off";
          else if(!strcmp(action,"HEALTH"))cmd="meshbot net health";
          if(!strcmp(action,"INFO")){meshbotModeReport(reply);Serial.printf("MBSETUP1 SERVICE INFO %s\n",reply);}
          else if(cmd&&handler&&handler(cmd,reply))Serial.printf("MBSETUP1 SERVICE %s %s\n",action,reply);
          else Serial.println("MBSETUP1 ERROR SERVICE");
        }
        else if(mbSetupUSB(line)){}
        else if(handler&&handler(line,reply))Serial.println(reply);
      }n=0;overflow=false;}else if(!overflow){if(c>=32&&c<127&&n<sizeof(line)-1)line[n++]=(char)c;else overflow=true;}
    }
  }if(s.pending&&(int32_t)(millis()-s.restartAt)>=0)ESP.restart();
}
