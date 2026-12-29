#include "kern_tgl_dsc_handoff.hpp"
#include <algorithm>
#define SYSLOG(...) ((void)0)
static bool held;
static int lockWord;
static int *tglProgramLock=&lockWord;
static unsigned lateFault;
static bool changedRoute;
struct OSObject {};
struct IOMemoryMap: OSObject {
    uintptr_t base=0x200000;
    uint64_t length=0x180000;
    uintptr_t getVirtualAddress(){return base;}
    uint64_t getLength(){return length;}
} testMap;
#define OSDynamicCast(type,x) static_cast<type *>(x)
static void *controllerSlot, *mappedPort;
static uint32_t mode(void*,uint32_t){return 0;}
static void aux(void*){}
static void powerCall(void*,uint32_t){}
static void *byDDI(uint32_t ddi){return ddi==5?mappedPort:nullptr;}
template<class T> static void put(uint8_t *p,unsigned off,T v){memcpy(p+off,&v,sizeof v);}
static unsigned actualThread;
static uint64_t now;
static void *current_thread(){return &actualThread;}
static int IOSimpleLockLockDisableInterrupt(bool b){assert(b&&!held);held=true;return 1;}
static void IOSimpleLockUnlockEnableInterrupt(bool b,int i){assert(b&&held&&i);held=false;}
static void clock_get_uptime(uint64_t *t){*t=now;}
static void absolutetime_to_nanoseconds(uint64_t t,uint64_t *out){*out=t;}
struct {int enter(uintptr_t){return 0;}void leave(int){}} tglTrainingScopes;
void tglTransitionRecord(...){} void tglAUXRecord(...){} void tglObservePath(...){} void tglDPCDPublish(){}
static constexpr uint32_t kIOReturnNotReady=0xe00002d8;
// OBSERVER
alignas(8) uint8_t ctl[0xd00],manager[0x80],power[0x100],bank[0x2300];
static unsigned calls,drop,fail,writes,trained;
static std::vector<uint32_t> ops;
namespace Installer {
static unsigned fault,locks;
struct KernelPatcher {
 struct RouteRequest {RouteRequest(const char*,int,int){}};
 bool routeMultiple(int,RouteRequest*,int,int,int){return fault!=3;}
};
int *IOSimpleLockAlloc(){return ++locks==fault?nullptr:&lockWord;}
bool checkKernelArgument(const char *k){assert(!strcmp(k,"-wex-tgl-clean-dsc"));return fault!=4;}
void test(){
 for(fault=0;fault<11;++fault){
  int *tglStreamLock=nullptr;
  KernelPatcher patcher;
  int index=0,address=0,size=0,wrapTGLFastRegisterWrite=1;
  int orgTGLFastRegisterWrite=fault!=5,orgTGLRegisterRead=fault!=6,orgTGLRegisterWrite=fault!=7;
  bool dscReadRouted=fault!=8,dscWriteRouted=fault!=9,tglProgramEnabled=true;
  XELP::Profile xeProfile{};
  xeProfile.family=fault==10 ? XELP::Family::AlderLakeS : XELP::Family::TigerLake;
  locks=tglDSCObserving=0;
  // INSTALL
  assert(tglDSCObserving==(fault==0));
 }
}
}
uint32_t wrapTGLReadAUX(void *port,unsigned a,void *out,unsigned len){
    assert(!held && port==selectionPort && !trained && a+len<=sizeof bank);
    ops.push_back(a);
    if(++calls==drop)instance.tglObservationController=nullptr;
    if(calls==9){
        if(lateFault==1)put(selectionPort,0x594,0x64410u);
        if(lateFault==2)tglObserveDSC(manager,0x64500,0x80000006,true,false);
        if(lateFault==3)tglObserveDSC(manager,0x70008,0xc0000024,false,true);
        if(lateFault==4)tglObserveDSC(manager,0x61400,0xb2030006,true,false);
        if(lateFault==5)selectionPort[0x11c]=1;
        if(lateFault==6)mappedPort=nullptr;
        if(lateFault==7)testMap.length=4;
    }
    if(calls==fail)return 77;
    memcpy(out,bank+a,len);return 0;
}
uint32_t wrapTGLWriteAUX(void *port,unsigned a,void *data,unsigned len){
    assert(!held && port==selectionPort && !trained && a==0x160 && len==1);
    ops.push_back(a|0x8000);
    ++writes;
    if(++calls==fail)return 88;
    bank[a]=*static_cast<uint8_t*>(data);return 0;
}
uint32_t trainTGLPanel(void *port,void *req){assert(!held && port==selectionPort && !req);++trained;return 0x1234;}
// PRODUCTION
static void record(bool write,uint32_t reg,uint32_t value){
 if(write)tglObserveDSC(manager,reg,value,true,false);
 tglObserveDSC(manager,reg,value,write,true);
}
static void prepare(unsigned ddi=5){
 setup(0,ddi,1);instance.xeProfile.family=XELP::Family::TigerLake;
 instance.tglObservationController=controllerSlot=ctl;mappedPort=selectionPort;
 testMap=IOMemoryMap{};instance.tglTCNativeFunctions={mode,aux,aux,powerCall,powerCall,byDDI,&controllerSlot,true};
 put(ctl,0xc40,manager);put(selectionPort,0x578,manager);put(ctl,0xc8,power);
 put(power,0x10,ctl);put(power,0x78,manager);put(ctl,0xc70,static_cast<OSObject*>(&testMap));
 put(manager,0x50,testMap.base);put(manager,0x60,uint32_t(testMap.length));
 for(unsigned n=0;n<6;n++)put(selectionPort,0x594+4*n,0x64510u+4*n);
 selectionPort[0x115]=1;tglDSCSource={};tglDSCObserving=1;lateFault=0;
 calls=drop=fail=writes=trained=0;now=1000;ops.clear();
 memset(bank,0,sizeof bank);bank[0]=0x12;bank[14]=0x84;bank[0x2200]=0x14;
 bank[0x2205]=0x1d;bank[0x2207]=0x81;bank[0x80]=0x0b;
 bank[0x60]=3;bank[0x90]=0xbf;bank[0x200]=0x41;bank[0x600]=1;bank[0x160]=1;
 // Reduced sequence from the pretraining reads and writes on DDI5.
 record(false,0x60400,0xb2130106);record(true,0x70008,0xc0000024);
 record(false,0x64500,0x80);record(false,0x60540,0xc0040300);
 record(true,0x70008,0x40000024);record(false,0x70008,0x40000024);
 record(false,0x60400,changedRoute ? 0xa2130106 : 0xb2130106);record(true,0x60400,0x02130106);
 record(false,0x64500,0x80);record(true,0x64500,0x80);
 record(false,0x60540,0xc0040300);record(true,0x60540,0x40040300);
}
static void run(unsigned expected){
 const unsigned order[]={0,0x2200,0x80,0x200,0x600,0x111,0x60,0x90,0x160,0x8160,0x160};
 assert(XE::wrapTGLPortTraining(selectionPort,nullptr)==0x1234);
 assert(trained==1 && calls==expected && ops.size()==expected);
 assert(std::equal(ops.begin(),ops.end(),order));
 assert(writes==(expected>=10));
}
int main(){
 Installer::test();
 for(unsigned v:{1}){
  prepare();bank[0x160]=v;run(11);assert(bank[0x160]==v-1);
  assert(XE::wrapTGLPortTraining(selectionPort,nullptr)==0x1234 && trained==2 && calls==11);
 }
 for(unsigned v:{0,2,3,6,0x3f,0xff}){prepare();bank[0x160]=v;run(9);assert(bank[0x160]==v);}
 for(unsigned i=1;i<=11;i++){prepare();fail=i;run(i);if(i<=10)assert(bank[0x160]==1);}
 for(unsigned i=1;i<=9;i++){prepare();drop=i;run(i);}
 for(unsigned i:{0,1,2,3,4,6,7,8}){prepare(i);run(0);}
 prepare();tglDSCObserving=0;run(0);
 prepare();instance.tglTCWiringExplicit=false;run(0);
 prepare();instance.tglTrainingRateReady=false;run(0);
 prepare();instance.xeProfile.family=XELP::Family::AlderLakeS;run(0);
 prepare();selectionPort[0x550]=3;run(0);
 prepare();selectionPort[0x117]=1;run(0);
 prepare();selectionPort[0x115]=0;run(0);
 prepare();selectionPort[0x120]=4;run(0);
 prepare();memset(ctl+0xc40,0,8);run(0);
 prepare();now=500000000;run(0);
 prepare();now+=250000000;run(0);
 prepare();now+=249999999;run(11);
 prepare();record(true,0x60540,0x80000000);run(0);
 prepare();record(true,0x64500,0x80000006);run(0);
 prepare();tglDSCSource={};run(0);
 changedRoute=true;prepare();run(0);changedRoute=false;
 for(unsigned i=0;i<6;i++){prepare();put(selectionPort,0x594+4*i,0x64410u+4*i);run(0);}
 for(unsigned i=1;i<=7;i++){prepare();lateFault=i;run(9);}
 prepare();testMap.length=4;run(0);
 prepare();put(manager,0x50,uintptr_t(0));run(0);
 prepare();controllerSlot=nullptr;run(0);
 prepare();mappedPort=nullptr;run(0);
 prepare();put(power,0x78,uintptr_t(0));run(0);
 prepare();tglDSCSource.observe(uintptr_t(manager),1234,0x64500,0x80000006,true,false,now);run(0);
 prepare();record(false,0x70008,0xc0000024);run(0);
 for(unsigned reg:{0x61400,0x62400,0x63400}){prepare();record(true,reg,0xb2030006);run(0);}
 prepare();record(false,0x61400,0x00030000);run(11);
 prepare();bank[14]=0;run(1);
 prepare();bank[0x2200]=0x13;run(2);
 prepare();bank[0x80]=0xa;run(3);
 prepare();bank[0x200]=0;run(4);
 prepare();bank[0x600]=2;run(5);
 prepare();bank[0x111]=1;run(6);
 prepare();bank[0x60]=0;run(7);
 prepare();selectionPort[0x11c]=1;run(0);
 prepare();bank[0x90]=0;run(8);
 puts("PASS first training, unchanged native return, DSC-only update, inert paths and loss of ownership");
}
