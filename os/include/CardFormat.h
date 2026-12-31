#pragma once
#include "Storage.h"
#include <cstring>

namespace cardformat {
struct Layout {
    storage::CardID id{};
    uint32_t tables=0, tableSize=0, root=0, rootCluster=0, clusters=0;
    uint16_t info=0, backup=0;
    uint8_t unit=0, copies=0, media=0, label[11]={};
};
struct Mounted {
    uint32_t start, firstFat, fatSize, count, data, root;
    unsigned copies, unit;
};
inline uint32_t word(const uint8_t* p){return p[0]|uint32_t(p[1])<<8;}
inline uint32_t dword(const uint8_t* p){return word(p)|(word(p+2)<<16);}
inline void put(uint8_t* p,uint32_t n){
    p[0]=uint8_t(n);p[1]=uint8_t(n>>8);p[2]=uint8_t(n>>16);p[3]=uint8_t(n>>24);
}
inline bool blank(const uint8_t* p,unsigned len){
    for(unsigned i=0;i<len;++i)if(p[i])return false;
    return true;
}
inline bool validCid(const uint8_t* cid){
    return cid && cid[0] && cid[0]!=0xff && (cid[15]&1) && !blank(cid+1,13);
}
inline bool same(const storage::CardID& a,const storage::CardID& b){
    return validCid(a.cid) && !std::memcmp(a.cid,b.cid,16) &&
        a.sectors==b.sectors && a.first==b.first && a.count==b.count &&
        a.serial==b.serial && a.layout==b.layout;
}

inline uint32_t fingerprint(const uint8_t* p,uint32_t h=2166136261u){
    for(unsigned i=0;i<512;++i)h=(h^p[i])*16777619u;
    return h;
}
template<class Reader>
bool identify(Reader& disk,const uint8_t* cid,uint32_t capacity,const Mounted& m,Layout& out){
    if(!validCid(cid)||!capacity||m.start>=capacity)return false;
    alignas(4) uint8_t b[512];
    if(!disk.read(0,b,1)||word(b+510)!=0xaa55)return false;
    Layout x;
    std::memcpy(x.id.cid,cid,16);
    x.id.sectors=capacity;
    x.id.first=m.start;
    x.id.layout=fingerprint(b);
    const auto p=b+446;
    x.id.count=capacity;
    if(m.start){
        if(m.start<2 || (p[0] && p[0]!=128) || (p[4]!=0x0b && p[4]!=0x0c) ||
           !blank(p+16,48) || dword(p+8)!=m.start)return false;
        x.id.count=dword(p+12);
        if(!x.id.count || x.id.count>capacity-m.start || !disk.read(m.start,b,1))return false;
        x.id.layout=fingerprint(b,x.id.layout);
    }else if(!blank(p,64))return false;
    if(word(b+510)!=0xaa55 || word(b+11)!=512 || (b[0]!=0xeb && b[0]!=0xe9) ||
       word(b+17) || word(b+19) || word(b+22) || word(b+40) || word(b+42))return false;
    const uint32_t reserved=word(b+14), volume=dword(b+32);
    x.media=b[21];x.unit=b[13];x.copies=b[16];x.tableSize=dword(b+36);
    x.rootCluster=dword(b+44);x.info=word(b+48);x.backup=word(b+50);
    x.id.serial=dword(b+67);
    if((x.media!=0xf0 && x.media<0xf8) || !x.unit || x.unit>128 || (x.unit&(x.unit-1)) ||
       (x.copies!=1 && x.copies!=2) || !x.tableSize || reserved<2 ||
       volume>x.id.count || x.info!=1 || x.info>=reserved)return false;
    if(x.backup==0xffff)x.backup=0;
    if(x.backup && (x.backup<2 || uint32_t(x.backup)+x.info>=reserved))return false;
    const uint64_t overhead=reserved+uint64_t(x.copies)*x.tableSize;
    if(overhead>=volume)return false;
    x.clusters=(volume-uint32_t(overhead))/x.unit;
    if(x.clusters<65525 || x.clusters>0x0ffffff5u ||
       uint64_t(x.tableSize)*128<x.clusters+2 ||
       x.rootCluster<2 || x.rootCluster>=x.clusters+2)return false;
    x.tables=m.start+reserved;
    x.root=m.start+uint32_t(overhead)+(x.rootCluster-2)*x.unit;
    if(m.firstFat!=x.tables || m.fatSize!=x.tableSize || m.count!=x.clusters ||
       m.data!=m.start+overhead || m.root!=x.rootCluster ||
       m.copies!=x.copies || m.unit!=x.unit)return false;

    bool label=b[66]==0x29 && b[71]!=' ' && std::memcmp(b+71,"NO NAME    ",11);
    for(int i=71;i<82;++i)if(b[i]<32 || b[i]>126 || std::strchr("\"*+,./:;<=>?[\\]|",b[i]))label=false;
    if(label)std::memcpy(x.label,b+71,11);

    if(x.backup){
        alignas(4) uint8_t shadow[512];
        if(!disk.read(m.start+x.backup,shadow,1) || word(shadow+510)!=0xaa55 ||
           std::memcmp(b+11,shadow+11,41))return false;
    }
    out=x;
    return true;
}

constexpr unsigned Chunk=32;
template<class Disk>
bool quick(Disk& disk,const Layout& x,const storage::CardID& expected,uint8_t* work){
    if(!work || !same(x.id,expected) || !x.unit || !x.copies || !x.tableSize ||
       !expected.count || expected.first>=expected.sectors ||
       expected.count>expected.sectors-expected.first)return false;
    const uint32_t end=expected.first+expected.count;
    if(x.tables<=expected.first || uint64_t(x.tables)+uint64_t(x.tableSize)*x.copies>x.root ||
       x.root>=end || x.unit>end-x.root || !x.info ||
       uint64_t(expected.first)+x.backup+x.info>=x.tables)return false;
    const uint32_t total=x.unit+x.copies*x.tableSize+(x.backup?2u:1u);
    uint32_t completed=0;
    unsigned previous=0;
    disk.progress(0);

    auto span=[&](uint32_t sector,unsigned count,const auto& fill){
        if(!count || sector<=expected.first || sector>=end || count>end-sector)return false;
        alignas(4) uint8_t block[512];
        for(uint32_t i=0;i<count;){
            const unsigned n=count-i>Chunk?Chunk:count-i;
            if(!disk.read(sector+i,work,n))return false;
            bool changed=false;
            for(unsigned j=0;j<n;++j){
                std::memset(block,0,512);
                fill(block,i+j);
                auto bytes=work+j*512;
                if(std::memcmp(block,bytes,512)){
                    std::memcpy(bytes,block,512);
                    changed=true;
                }
            }
            if(changed){
                if(!disk.write(sector+i,work,n) || !disk.read(sector+i,work,n))return false;
                for(unsigned j=0;j<n;++j){
                    std::memset(block,0,512);fill(block,i+j);
                    if(std::memcmp(work+j*512,block,512))return false;
                }
            }
            i+=n; completed+=n;
            const unsigned pct=unsigned(uint64_t(completed)*99/total);
            if(pct!=previous){disk.progress(pct);previous=pct;}
            disk.yieldIfDue();
        }
        return true;
    };

    if(!span(x.root,x.unit,[&](uint8_t* b,uint32_t i){
        if(!i && x.label[0]){std::memcpy(b,x.label,11);b[11]=8;}
    }) || !disk.sync())return false;
    for(unsigned copy=x.copies;copy>0;--copy){
        if(!span(x.tables+(copy-1)*x.tableSize,x.tableSize,[&](uint8_t* b,uint32_t i){
            if(!i){put(b,0x0fffff00u|x.media);put(b+4,0xffffffffu);}
            if(i==x.rootCluster/128)put(b+(x.rootCluster%128)*4,0x0fffffffu);
        }) || !disk.sync())return false;
    }
    auto fsinfo=[&](uint8_t* b,uint32_t){
        put(b,0x41615252);put(b+484,0x61417272);put(b+488,x.clusters-1);
        put(b+492,x.rootCluster==2?3:2);put(b+508,0xaa550000);
    };
    if(x.backup && !span(expected.first+x.backup+x.info,1,fsinfo))return false;
    return span(expected.first+x.info,1,fsinfo) && completed==total && disk.sync();
}
}
