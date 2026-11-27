#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#include <map>
#include <string>
class Preferences {
 static std::vector<uint8_t>& storage(const char* key){static std::map<std::string,std::vector<uint8_t>> v;return v[key];}
public:
 bool begin(const char*,bool){return true;}
 size_t getBytesLength(const char* key){return storage(key).size();}
 size_t getBytes(const char* key,void* p,size_t n){if(n>storage(key).size())return 0;memcpy(p,storage(key).data(),n);return n;}
 size_t putBytes(const char* key,const void* p,size_t n){auto b=(const uint8_t*)p;storage(key).assign(b,b+n);return n;}
};
