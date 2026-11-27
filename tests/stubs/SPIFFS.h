#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <map>
#include <string>
#include <vector>
enum SeekMode{SeekSet};
class File {
 std::vector<uint8_t>* v=nullptr;size_t pos=0;
public:
 File()=default;explicit File(std::vector<uint8_t>* x):v(x){}
 explicit operator bool() const{return v!=nullptr;}
 size_t read(uint8_t* b,size_t n){if(!v||pos>v->size())return 0;n=std::min(n,v->size()-pos);memcpy(b,v->data()+pos,n);pos+=n;return n;}
 size_t write(const uint8_t* b,size_t n){if(!v)return 0;if(pos+n>v->size())v->resize(pos+n);memcpy(v->data()+pos,b,n);pos+=n;return n;}
 size_t size(){return v?v->size():0;}
 bool seek(size_t p,SeekMode){if(!v||p>v->size())return false;pos=p;return true;}
 void flush(){} void close(){}
};
struct FSStub {std::map<std::string,std::vector<uint8_t>> files;
 size_t totalBytes(){return 1048576;}
 size_t usedBytes(){size_t n=0;for(auto& kv:files)n+=kv.second.size();return n;}
 bool exists(const char* p){return files.count(p);}
 File open(const char* p,const char* mode){if(!strcmp(mode,"w")){files[p].clear();return File(&files[p]);}if(!exists(p))return File();return File(&files[p]);}
 bool remove(const char* p){return files.erase(p)>0;}
};
static FSStub SPIFFS;
