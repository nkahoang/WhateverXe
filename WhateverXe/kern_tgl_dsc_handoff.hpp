#ifndef KERN_TGL_DSC_HANDOFF_HPP
#define KERN_TGL_DSC_HANDOFF_HPP
#include <stdint.h>

// Tiger Lake fixed SST handoff. Source observations are already issued by
// the native driver. No diagnostic register reads or forced power changes.
// See i915 intel_dp_sink_disable_decompression and display13BootPanelDSCOff.
namespace TGLDSC {
enum Step : uint32_t { Off, Source, Base, Extended, HDMI, Sink, Power, MST, DSCFeature,
                       FECCapability, Configuration, AlreadyClear, ChangedOwner,
                       Write, Readback, Cleared };
struct Report {
    uint32_t step {}, error {}, revision {}, downstream {}, sink {}, power {},
             mst {}, dscSupport {}, fecSupport {}, before {0xff}, after {0xff}, training {};
};

// Record only a firmware-driven, four-lane SST link on A / DDI5. The
// native modeset owns hardware serialization. This observer sees issued
// accesses, does no extra MMIO, and must not substitute for that ownership.
struct Handoff {
    enum Phase { Idle, Firmware, Transport, PipeOff, RouteOff, BufferOff, Stopped };
    Phase phase {Idle};
    uintptr_t access {}, thread {};
    uint64_t stopped {};
    unsigned pending {};
    uint32_t pendingValue {};
    bool conflictingRoute {};

    static bool relevant(unsigned long reg) {
        return reg==0x60400 || reg==0x61400 || reg==0x62400 || reg==0x63400 ||
               reg==0x64500 || reg==0x60540 || reg==0x70008;
    }
    void observe(uintptr_t manager,uintptr_t actor,unsigned long reg,uint32_t v,
                 bool write,bool done,uint64_t ns) {
        constexpr uint32_t enable=1U<<31;
        if(!manager || !actor || !relevant(reg))return;
        if(reg==0x61400 || reg==0x62400 || reg==0x63400) {
            // A second transcoder targeting this port invalidates the
            // single-output assumption even before its write completes.
            if(v==UINT32_MAX || (v&0xf8000000U)==0xb0000000U)conflictingRoute=true;
            return;
        }
        if(conflictingRoute)return;
        if(write && !done) {
            if(pending)conflictingRoute=true;
            pending=uint32_t(reg);pendingValue=v;
            if(phase!=Idle && (access!=manager || thread!=actor))conflictingRoute=true;
            return;
        }
        if(write) {
            if(pending!=reg || pendingValue!=v)conflictingRoute=true;
            pending=0;
        }
        if(v==UINT32_MAX){phase=Idle;return;}
        if(!write && reg==0x60400 && (v&0xff008f0eU)==0xb2000106U && phase<=Firmware) {
            access=manager;thread=actor;phase=Firmware;return;
        }
        if(phase==Idle)return;
        if(manager!=access || actor!=thread){phase=Idle;return;}
        if(!write) {
            if(reg==0x60540 && v==0xc0040300 && phase==Firmware)phase=Transport;
            if((reg==0x60400 && phase<=PipeOff && (v&0xff008f0eU)!=0xb2000106U) ||
               (reg==0x60540 && phase>=Transport && phase<Stopped && v!=0xc0040300U) ||
               (reg==0x64500 && (v&enable)) ||
               (reg==0x70008 && phase>=PipeOff && (v&enable)) ||
               (reg==0x60400 && phase>=RouteOff && (v&enable)) ||
               (reg==0x60540 && phase==Stopped && (v&enable)))phase=Idle;
            return;
        }
        if(phase==Firmware && reg==0x70008 && (v&enable))return;
        if(phase==Transport && reg==0x70008 && !(v&enable))phase=PipeOff;
        else if(phase==PipeOff && reg==0x60400 && (v&0xff008f0eU)==0x02000106U)phase=RouteOff;
        else if(phase==RouteOff && reg==0x64500 && v==0x80)phase=BufferOff;
        else if(phase==BufferOff && reg==0x60540 && v==0x40040300){phase=Stopped;stopped=ns;}
        else phase=Idle;
    }
    bool retired(uintptr_t manager,uintptr_t actor,uint64_t now) const {
        return phase==Stopped && !conflictingRoute && !pending && manager==access &&
               actor==thread && stopped && now>=stopped && now-stopped<250000000ULL;
    }
};

// Use only the synchronous training owner's AUX operations. Never issue
// a receiver write based solely on model, previous sink or a stale cache.
template<class Bound,class Read,class WriteFn>
Report clean(Bound bound,Read read,WriteFn write) {
    Report r;
    auto get=[&](Step step,uint32_t address,uint8_t *data,uint32_t n) {
        r.step=step;
        if(!bound()){r.step=ChangedOwner;return false;}
        r.error=read(address,data,n);return !r.error;
    };
    auto one=[&](Step step,uint32_t address,uint32_t &value) {
        uint8_t byte=0;
        if(!get(step,address,&byte,1))return false;
        value=byte;return true;
    };
    uint8_t caps[16] {};
    if(!get(Base,0,caps,16) || caps[0]<0x12 || caps[0]>0x14 || !(caps[14]&0x80))return r;
    if(!get(Extended,0x2200,caps,16))return r;
    r.revision=caps[0];
    if(r.revision!=0x14 || (caps[5]&0x17)!=0x15 || (caps[7]&15)!=1)return r;
    if(!one(HDMI,0x80,r.downstream) || (r.downstream&15)!=0xb)return r;
    if(!one(Sink,0x200,r.sink) || (r.sink&0xbf)!=1)return r;
    if(!one(Power,0x600,r.power) || r.power!=1)return r;
    if(!one(MST,0x111,r.mst) || r.mst!=0)return r;
    // DP_DSC_SUPPORT bit 0 authorizes decompression. Never write an
    // unreadable control register or change a DSC passthrough branch.
    if(!one(DSCFeature,0x60,r.dscSupport) || !(r.dscSupport&1) || r.dscSupport==255)return r;
    if(!one(FECCapability,0x90,r.fecSupport) || !(r.fecSupport&1) || r.fecSupport==255)return r;
    if(!one(Configuration,0x160,r.before) || r.before>1)return r;
    if(!r.before){r.step=AlreadyClear;r.after=0;return r;}
    if(!bound()){r.step=ChangedOwner;return r;}
    r.step=Write;
    const auto wanted=uint8_t(r.before&~1U);
    if((r.error=write(0x160,wanted)))return r;
    if(one(Readback,0x160,r.after) && r.after==wanted)r.step=Cleared;
    return r;
}
}
#endif
