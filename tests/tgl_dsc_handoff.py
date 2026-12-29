"""Run the actual training wrapper with recorded disable sequence and modeled AUX transfers."""
from pathlib import Path
import re,subprocess,tempfile

root=Path(__file__).resolve().parents[1]
s=(root/'WhateverXe/kern_xe.cpp').read_text()
head=(root/'WhateverXe/kern_xe.hpp').read_text()
routing='\n'.join(re.search(pattern,head,re.S).group() for pattern in [
    r'bool tglHDMIEligible\(.*?\n',r'XELP::Display12SSTRoutes tglSSTRoutes\(.*?\n \}'])
functions='\n'.join(re.search(r'(?:uint32_t|XELP::LinkRequirements) XE::'+name+r'\(.*?\n\}',s,re.S).group()
    for name in ['framebufferLinkRequirements','wrapTGLPortTraining'])
h=(root/'tests/xelp_port_wait_harness.hpp').read_text().split('void checkInstallerAndSelection')[0]
h=h.replace('// ROUTING',routing).replace('void setProperty(const char*,bool){}',
    'template<class... T> void setProperty(const char*,T...){}')
h=h.replace('struct XE {','''#include "kern_tgl_tc_native.hpp"
struct XE {
 TGLTCNativeFunctions tglTCNativeFunctions;
 bool tglActive=true, tglTCWiringExplicit=true, tglTrainingRateReady=true, tglSinkFramingReady=true;
 bool orgTGLReadAUX=true,orgTGLWriteAUX=true; unsigned tglDSCChecked=0;
 void *tglObservationController=nullptr;
 static uint32_t wrapTGLPortTraining(void*,void*);''')
observer=s[s.index('static TGLDSC::Handoff tglDSCSource;'):s.index('static void tglObserveDSC(')]
observer+=re.search(r'static void tglObserveDSC\(.*?\n\}',s,re.S).group()
arm=s[s.index('tglStreamLock = IOSimpleLockAlloc();'):]
arm=arm[:arm.index('patcher.clearError();')]
fixture=(root/'tests/tgl_dsc_handoff_fixture.cpp').read_text()
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d)
    cpp=tmp/'test.cpp'
    cpp.write_text(h.replace('// FUNCTIONS','')+fixture.replace('// INSTALL',arm).replace('// OBSERVER',observer).replace('// PRODUCTION',functions))
    subprocess.run(['clang++','-std=c++17','-O1','-fsanitize=address,undefined','-I'+str(root/'WhateverXe'),str(cpp),'-o',str(tmp/'test')],check=True)
    subprocess.run([str(tmp/'test')],check=True)
