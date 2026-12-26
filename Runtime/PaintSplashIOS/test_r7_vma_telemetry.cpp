
#include <cassert>
#include <cstdlib>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>
using VmaAllocationInfo = struct { uint64_t size; };
using VmaTotalStatistics = struct {struct {struct {uint64_t blockBytes,allocationBytes;unsigned blockCount,allocationCount;} statistics;}total;};
struct Surface {bool isDepth,gpuWritten; struct {uint64_t alloc;}img;};
struct {void* vma=nullptr;uint64_t frame=0;std::map<unsigned,std::unique_ptr<Surface>> surfaces;} R;
unsigned scans=0,allocs=0;
void vmaGetAllocationInfo(void*,uint64_t a,VmaAllocationInfo* out){++allocs;out->size=a;}
void vmaCalculateStatistics(void*,VmaTotalStatistics* out){++scans;out->total.statistics={512ull<<20,400ull<<20,4,3};}
template<class...T> void LOG(const char*,T...){}
struct Row{std::string name;unsigned state,value;};
std::vector<Row> rows;
extern "C" void cs_ios_settings_trace(const char* name,unsigned state,unsigned action,unsigned value) noexcept{assert(action==0);rows.push_back({name,state,value});}
#ifdef PAINTSPLASH_TARGET_IOS
extern "C" void cs_ios_settings_trace(const char*,unsigned,unsigned,unsigned) noexcept;
#endif
static void mem_log() {
    static const bool on = getenv("PAINTSPLASH_MEM_LOG") != nullptr;
#ifdef PAINTSPLASH_TARGET_IOS
    // Reuse the existing renderer-owned checkpoint. Six early reports only,
    // no extra per-frame surface scans, and no changes to eviction policy.
    static unsigned iosSamples = 0;
    static uint64_t lastIosFrame = UINT64_MAX;
    if (!R.vma || R.frame % 600 || lastIosFrame == R.frame) return;
    const bool reportIOS = iosSamples < 6;
    if (!on && !reportIOS) return;
    lastIosFrame = R.frame;
#else
    if (!on || R.frame % 600) return;
#endif
    uint64_t n[3] = {}, b[3] = {};  // CPU textures, GPU-written colour, depth
    for (auto& [a, sp] : R.surfaces) {
        const Surface* s = sp.get();
        int k = s->isDepth ? 2 : s->gpuWritten ? 1 : 0;
        n[k]++;
        if (s->img.alloc) {
            VmaAllocationInfo ai;
            vmaGetAllocationInfo(R.vma, s->img.alloc, &ai);
            b[k] += ai.size;
        }
    }
    VmaTotalStatistics st;
    vmaCalculateStatistics(R.vma, &st);
#ifdef PAINTSPLASH_TARGET_IOS
    if (reportIOS) {
        ++iosSamples;
        cs_ios_settings_trace("gfx-vma-mib", static_cast<unsigned>(st.total.statistics.blockBytes >> 20), 0,
            static_cast<unsigned>(st.total.statistics.allocationBytes >> 20));
        cs_ios_settings_trace("gfx-texture-mib", static_cast<unsigned>(b[0] >> 20), 0, static_cast<unsigned>(n[0]));
        cs_ios_settings_trace("gfx-target-mib", static_cast<unsigned>(b[1] >> 20), 0, static_cast<unsigned>(b[2] >> 20));
    }
#endif
    LOG("[mem] textures %llu (%llu MB), gpu colour %llu (%llu MB), depth %llu (%llu MB); vma blocks %llu MB in %u, allocations %llu MB in %u",
        (unsigned long long)n[0], (unsigned long long)(b[0] >> 20), (unsigned long long)n[1], (unsigned long long)(b[1] >> 20),
        (unsigned long long)n[2], (unsigned long long)(b[2] >> 20), (unsigned long long)(st.total.statistics.blockBytes >> 20),
        st.total.statistics.blockCount, (unsigned long long)(st.total.statistics.allocationBytes >> 20), st.total.statistics.allocationCount);
}


int main(){
    unsetenv("PAINTSPLASH_MEM_LOG");
    R.surfaces.emplace(1,std::make_unique<Surface>(Surface{false,false,{150ull<<20}}));
    R.surfaces.emplace(2,std::make_unique<Surface>(Surface{false,true,{120ull<<20}}));
    R.surfaces.emplace(3,std::make_unique<Surface>(Surface{true,true,{50ull<<20}}));
    mem_log();assert(scans==0);
    R.vma=&R;
    for(unsigned i=0;i<7201;i++){R.frame=i;mem_log();mem_log();}
#ifdef PAINTSPLASH_TARGET_IOS
    assert(scans==6 && allocs==18 && rows.size()==18);
    assert(rows[0].name=="gfx-vma-mib"&&rows[0].state==512&&rows[0].value==400);
    assert(rows[1].name=="gfx-texture-mib"&&rows[1].state==150&&rows[1].value==1);
    assert(rows[2].name=="gfx-target-mib"&&rows[2].state==120&&rows[2].value==50);
#else
    assert(scans==0 && allocs==0 && rows.empty());
#endif
}
