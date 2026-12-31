#pragma once

#include <ff.h>
#include <stdint.h>
#include <stddef.h>
#include "Files.h"

#define POCKET_PRIVATE_FILES 1
namespace pfs {
constexpr unsigned Block=512, Overhead=28, Header=44;
constexpr uint64_t footprint(uint64_t n){return Header+n+(n+Block-1)/Block*Overhead;}
constexpr uint32_t Cluster=4096;
inline uint64_t allocation(size_t n){return (footprint(n)+Cluster-1)/Cluster*Cluster;}
inline bool onFlash(size_t n){

 const uint64_t bytes=allocation(n)+Cluster;
 return bytes<=SIZE_MAX && pocketfiles::room(size_t(bytes));
}
inline bool fitsRewrite(size_t before,size_t after){
 const auto a=allocation(before),b=allocation(after);
 return b<=a||((b-a+Cluster)<=SIZE_MAX&&pocketfiles::room(size_t(b-a+Cluster)));
}
struct File {
 FIL raw{};
 uint8_t domain=0,id[12]{},revision[12]{};
 uint8_t buffer[Block]{};
 uint32_t bytes=0,pos=0,page=UINT32_MAX;
 bool active=false,writable=false,writing=false,failed=false;
};
static_assert(sizeof(FIL)==44 && sizeof(File)==600, "Build all Pocket storage with the pinned FatFs header");
struct Directory {
 FF_DIR raw{};
 char root[152]{},base[48]{},last[296]{};
 uint8_t domain=0,id[12]{};
 bool active=false,merge=false,second=false;
 uint32_t seen[8]{};
};
inline uint32_t size(const File* f){return f->bytes;}
FRESULT info(const char*,FILINFO*);
FRESULT mkdir(const char*);
FRESULT move(const char*,const char*);
FRESULT remove(const char*);
FRESULT scan(Directory*,const char*,bool merge=false);
FRESULT openListed(File*,Directory*);

FRESULT locate(char* path);

bool place(char* path,size_t payload);

int objectState(const char* name);
bool store(const char* name,const void* data,size_t n);
bool load(const char* name,void* data,size_t capacity,size_t& bytes);
FRESULT next(Directory*,FILINFO*);
FRESULT finish(Directory*);
FRESULT open(File*,const char*,int);
FRESULT read(File*,void*,UINT,UINT*);
FRESULT write(File*,const void*,UINT,UINT*);
FRESULT seek(File*,uint32_t);
FRESULT sync(File*);
FRESULT close(File*);

bool readMusic(File&,void*,UINT);

struct MusicStream {
 MusicStream()=default;
 MusicStream(const MusicStream&)=delete;
 MusicStream& operator=(const MusicStream&)=delete;
 ~MusicStream();
 bool write(File&,const void*,UINT);
 bool finish(File&);
 bool read(File&,void*,UINT);
 void cancel(File&);
private:
 struct Window;
 Window* window=nullptr;
 bool tried=false;
 bool ready(File&,bool);
};
}
