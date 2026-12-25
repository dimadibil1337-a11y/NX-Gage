// SPDX-License-Identifier: GPL-3.0-or-later
// Horizon guest-memory backend; executable guest pages are data on the host.
#include <common/virtualmem.h>
#include <common/log.h>
#include <cstdlib>
#include <malloc.h>
#include <switch.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>
#include <limits>

namespace eka2l1::common {
namespace {
constexpr size_t page = 0x1000;
struct region { size_t size; std::vector<unsigned char> live; bool heap_backed; };
std::map<uintptr_t, region> regions;
std::mutex lock;
size_t rounded(size_t n) { return n && n <= SIZE_MAX-(page-1) ? (n+page-1)&~(page-1) : 0; }
using iter = decltype(regions)::iterator;
iter find_range(uintptr_t p,size_t n) {
    auto i=regions.upper_bound(p);
    if(i==regions.begin()) return regions.end();
    --i;
    if((p&(page-1)) || (n&(page-1)) || p-i->first > i->second.size || n > i->second.size-(p-i->first)) return regions.end();
    return i;
}
bool change_locked(iter i, uintptr_t p, size_t n, bool map) {
    if(i==regions.end()) return false;
    auto &live=i->second.live;
    size_t off=(p-i->first)/page, end=off+n/page;
    std::vector<std::pair<size_t,size_t>> added;
    for(size_t a=off;a<end;) {
        if(bool(live[a])==map){++a;continue;}
        size_t b=a+1;while(b<end && bool(live[b])!=map) ++b;
        void *address=reinterpret_cast<void*>(i->first+a*page);
        // hbloader supplies an already allocated process heap. Guest data pages
        // must not depend on extra kernel physical allocations being permitted.
        Result rc=0;
        if(!i->second.heap_backed)rc=map?svcMapPhysicalMemory(address,(b-a)*page):svcUnmapPhysicalMemory(address,(b-a)*page);
        if(R_FAILED(rc)) {
            LOG_ERROR(COMMON,"Switch guest page {} failed: result 0x{:x}, bytes {}",map?"commit":"decommit",rc,(b-a)*page);
            // Roll back successful new mappings, but never misreport a failed unmap.
            if(map) for(auto [x,y]:added) if(R_SUCCEEDED(svcUnmapPhysicalMemory(reinterpret_cast<void*>(i->first+x*page),(y-x)*page))) std::fill(live.begin()+x,live.begin()+y,0);
            return false;
        }
        if(map) { std::memset(address,0,(b-a)*page); added.emplace_back(a,b); }
        std::fill(live.begin()+a,live.begin()+b,map?1:0); a=b;
    }
    return true;
}
}
void *map_memory(size_t n) {
    n=rounded(n);if(!n)return nullptr;
    std::scoped_lock guard(lock);
    // Ordinary aligned heap is valid for data-only guest memory. Newlib already
    // owns the title's heap, and the emulated MMU enforces guest permissions.
    // Do not touch the separate CodeMemory allocation used for host JIT code.
    if(void *p=memalign(page,n)) {
        try {regions.emplace(reinterpret_cast<uintptr_t>(p),region{n,std::vector<unsigned char>(n/page,0),true});}
        catch(...) {std::free(p);return nullptr;}
        return p;
    }
    LOG_WARN(COMMON,"Switch guest heap allocation of {} bytes failed; trying alias region",n);
    u64 base=0,size=0,extra=0;
    if(R_FAILED(svcGetInfo(&base,InfoType_AliasRegionAddress,CUR_PROCESS_HANDLE,0)) || R_FAILED(svcGetInfo(&size,InfoType_AliasRegionSize,CUR_PROCESS_HANDLE,0)))return nullptr;
    if(R_SUCCEEDED(svcGetInfo(&extra,InfoType_AliasRegionExtraSize,CUR_PROCESS_HANDLE,0)) && extra<=size)size-=extra;
    if(n>size || base>UINTPTR_MAX-size)return nullptr;
    for(uintptr_t p=base;p<=base+size-n;) {
        auto next=regions.lower_bound(p);
        if(next!=regions.begin()) {auto prev=std::prev(next); if(prev->first+prev->second.size>p){p=prev->first+prev->second.size;continue;}}
        if(next!=regions.end() && next->first-p<n && next->first>=p){p=next->first+next->second.size;continue;}
        MemoryInfo info{};u32 page_info=0;
        if(R_FAILED(svcQueryMemory(&info,&page_info,p)))return nullptr;
        if(info.type==MemType_Unmapped && info.addr+info.size-p>=n) {
            try{regions.emplace(p,region{n,std::vector<unsigned char>(n/page,0),false});}catch(...){return nullptr;}
            return reinterpret_cast<void*>(p);
        }
        auto end=info.addr+info.size;if(end<=p)return nullptr;p=end;
    }
    return nullptr;
}
bool unmap_memory(void *ptr,size_t size) {
    std::scoped_lock guard(lock);auto i=regions.find(reinterpret_cast<uintptr_t>(ptr));
    if(i==regions.end()||rounded(size)!=i->second.size)return false;
    if(!change_locked(i,i->first,i->second.size,false))return false;
    if(i->second.heap_backed)std::free(ptr);
    regions.erase(i);return true;
}
bool commit(void *ptr,size_t n,prot perm) {
    if(!n)return true;std::scoped_lock guard(lock);auto p=reinterpret_cast<uintptr_t>(ptr);n=rounded(n);
    return n && change_locked(find_range(p,n),p,n,perm!=prot_none);
}
bool decommit(void *ptr,size_t n) {
    if(!n)return true;std::scoped_lock guard(lock);auto p=reinterpret_cast<uintptr_t>(ptr);n=rounded(n);
    return n && change_locked(find_range(p,n),p,n,false);
}
bool change_protection(void *ptr,size_t n,prot perm) {
    // Guest permissions are enforced by the emulator MMU, not Horizon AArch64 permissions.
    // Host code generation uses a separate libnx Jit allocation, never this mapping.
    if(!n)return true;
    if(perm==prot_none)return decommit(ptr,n);
    std::scoped_lock guard(lock);auto p=reinterpret_cast<uintptr_t>(ptr);n=rounded(n);auto i=find_range(p,n);
    if(!n||i==regions.end())return false;
    auto a=(p-i->first)/page;return std::all_of(i->second.live.begin()+a,i->second.live.begin()+a+n/page,[](auto x){return x!=0;});
}
int get_host_page_size(){return page;}
bool is_memory_wx_exclusive(){return true;}
void *align_address_to_host_page(void *p){return reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(p)&~(page-1));}
void *map_file(const host_path &path,prot perm,size_t size,bool) {
    if(perm==prot_none)return nullptr;
    FILE *f=std::fopen(path.c_str(),"rb");if(!f){LOG_ERROR(COMMON,"Switch map_file open failed: {}",path);return nullptr;}
    if(std::fseek(f,0,SEEK_END)){fclose(f);return nullptr;} auto len=std::ftell(f);
    if(len<0||std::fseek(f,0,SEEK_SET)){fclose(f);return nullptr;}
    if(!size)size=static_cast<size_t>(len);
    auto p=map_memory(size);if(!p){LOG_ERROR(COMMON,"Switch map_file reserve failed: {} bytes",size);fclose(f);return nullptr;}
    if(!commit(p,size,perm)){LOG_ERROR(COMMON,"Switch map_file commit failed: {} bytes",size);unmap_memory(p,size);fclose(f);return nullptr;}
    auto copy=std::min(size,static_cast<size_t>(len));
    bool ok=fread(p,1,copy,f)==copy;fclose(f);
    if(!ok){LOG_ERROR(COMMON,"Switch map_file short read of {} bytes",copy);unmap_memory(p,size);return nullptr;}LOG_INFO(COMMON,"Switch mapped guest file: {} ({} bytes)",path,size);return p;
}
bool unmap_file(void *ptr) {
    std::scoped_lock guard(lock);auto i=regions.find(reinterpret_cast<uintptr_t>(ptr));
    if(i==regions.end()||!change_locked(i,i->first,i->second.size,false))return false;
    if(i->second.heap_backed)std::free(ptr);
    regions.erase(i);return true;
}
}
