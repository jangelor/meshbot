#pragma once
#include <string>
#include <map>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <algorithm>
#include <ctime>
class String { std::string s; public: String(){} String(const char* p):s(p){} template<class T> explicit String(T n):s(std::to_string(n)){} const char* c_str()const{return s.c_str();} size_t length()const{return s.size();} void reserve(size_t n){s.reserve(n);} String& operator+=(const char* p){s+=p;return *this;} String& operator+=(char p){s+=p;return *this;} String& operator+=(const String& p){s+=p.s;return *this;} friend String operator+(String a,const char* p){return a+=p;} bool operator==(const String& p)const{return s==p.s;} bool operator!=(const String& p)const{return s!=p.s;} };
inline size_t strlcpy(char* d,const char* s,size_t n){if(n){std::strncpy(d,s,n-1);d[n-1]=0;}return strlen(s);}
static unsigned long stubMillis=1000; inline unsigned long millis(){return stubMillis;} inline void delay(unsigned long n){stubMillis+=n;}
inline void configTime(int,int,const char*,const char*){}
struct IP {String toString(){return String("192.168.1.20");}};
enum {WL_CONNECTED=3,WIFI_STA=1,HTTPC_DISABLE_FOLLOW_REDIRECTS=0};
struct WiFiStub {int status(){return 0;} void persistent(bool){} void setAutoReconnect(bool){} bool mode(int){return true;} void begin(const char*,const char*){} void disconnect(bool,bool){} int scanNetworks(bool,bool,bool,uint32_t){return 0;} void scanDelete(){} String SSID(int=0){return String("test");} int RSSI(int=0){return -50;} IP localIP(){return IP{};}};static WiFiStub WiFi;
struct WiFiClientSecure {void setCACert(const char*){} void setHandshakeTimeout(int){}};
struct HTTPClient {void setConnectTimeout(int){} void setTimeout(int){} void setFollowRedirects(int){} bool begin(WiFiClientSecure&,const char*){return true;} void addHeader(const char*,const String&){} int POST(String){return 200;} int getSize(){return 10;} String getString(){return String("test");} void end(){}};
static std::map<std::string,std::vector<uint8_t>> nvs,fs;
struct Preferences {void end(){} bool begin(const char*,bool){return true;} size_t getBytesLength(const char* k){return nvs[k].size();} size_t getBytes(const char* k,void* p,size_t n){auto& v=nvs[k];n=std::min(n,v.size());memcpy(p,v.data(),n);return n;} size_t putBytes(const char* k,const void* p,size_t n){auto b=(const uint8_t*)p;nvs[k]=std::vector<uint8_t>(b,b+n);return n;}};
struct File {std::vector<uint8_t>* v=nullptr;File(){} File(std::vector<uint8_t>* x):v(x){} explicit operator bool()const{return v;} size_t size(){return v?v->size():0;} size_t read(uint8_t* p,size_t n){n=std::min(n,size());if(n)memcpy(p,v->data(),n);return n;} size_t write(const uint8_t* p,size_t n){if(!v)return 0;v->assign(p,p+n);return n;} void flush(){} void close(){}};
struct FS {size_t totalBytes(){return 1000000;} size_t usedBytes(){return 0;} bool exists(const char* p){return fs.count(p);} File open(const char* p,const char* mode){if(*mode=='w')return File(&fs[p]);return exists(p)?File(&fs[p]):File();} bool remove(const char* p){return fs.erase(p);}};static FS SPIFFS;
struct Queue {size_t size;std::vector<uint8_t> data;};using QueueHandle_t=Queue*;enum {pdTRUE=1,pdPASS=1,portMAX_DELAY=0}; inline int pdMS_TO_TICKS(int x){return x;}inline void vTaskDelay(int){} inline QueueHandle_t xQueueCreate(int,size_t s){return new Queue{s,{}};}inline void vQueueDelete(QueueHandle_t q){delete q;}inline int xQueueSend(QueueHandle_t q,const void* p,int){if(!q->data.empty())return 0;auto b=(const uint8_t*)p;q->data.assign(b,b+q->size);return 1;}inline int xQueueReceive(QueueHandle_t q,void* p,int){if(q->data.empty())return 0;memcpy(p,q->data.data(),q->size);q->data.clear();return 1;}static int stubTaskStarts=0;inline int xTaskCreatePinnedToCore(void(*)(void*),const char*,int,void*,int,void*,int){stubTaskStarts++;return 1;}
#define MAX_PATH_SIZE 64
#define MAX_PACKET_PAYLOAD 128
namespace mesh{struct Utils{static void sha256(uint8_t* o,int n,const uint8_t* p,size_t l){uint8_t x=0;for(size_t i=0;i<l;i++)x^=p[i];memset(o,x,n);}};struct Packet{uint8_t path[64]{},payload[128]{},payload_len=1;int getPathHashSize()const{return 1;}int getPathByteLen()const{return 0;}int getPathHashCount()const{return 0;}int getPayloadType()const{return 1;}int getPayloadVer()const{return 1;}float getSNR()const{return 4;}};}
struct ChannelDetails{char name[32];struct{uint8_t secret[32];}channel;};struct MyMesh{bool getChannel(int,ChannelDetails& d){strcpy(d.name,"#net");memset(d.channel.secret,0,32);mesh::Utils::sha256(d.channel.secret,16,(const uint8_t*)d.name,strlen(d.name));return true;}void meshbotRandom(uint8_t* b,size_t n){memset(b,7,n);}};

struct SerialMock {template<typename... A> void printf(const char*,A...){} void println(const char*){} std::string input; int available(){return (int)input.size();} int read(){if(input.empty())return -1;int c=input[0];input.erase(0,1);return c;}};static SerialMock Serial;struct ESPMock {void restart(){}};static ESPMock ESP;
