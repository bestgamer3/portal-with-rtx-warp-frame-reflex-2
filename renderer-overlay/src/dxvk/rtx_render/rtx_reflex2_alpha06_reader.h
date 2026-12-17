// Alpha06 read-only game camera feed. No remote code, writes, hooks or game DLL replacements.
// The RVAs and object layout apply ONLY to the three SHA256-verified uploaded DLLs.
// The launcher verifies disk hashes; runtime verifies paths, module sizes, vtable and getter bytes.
#pragma once
#include "rtx_reflex2_alpha06_math.h"
#include <windows.h>
#include <tlhelp32.h>
#include <cstring>
#include <cwchar>
#include <string>

namespace dxvk { namespace reflex2_alpha06 {
struct Reader {
  HANDLE process=nullptr;
  DWORD pid=0;
  uintptr_t engine=0,client=0;
  uint64_t nextAttach=0;
  int mode=0; // 0=observe/fallback, 1=rotation+position, 2=rotation only
  bool connected=false;
  ~Reader(){close();}
  Reader()=default;
  Reader(const Reader&)=delete;
  Reader& operator=(const Reader&)=delete;
  void close() noexcept {
    if(process)CloseHandle(process);
    process=nullptr;pid=0;engine=client=0;connected=false;
  }
  bool enabled() const noexcept {
    wchar_t v[8]{};
    return GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA06",v,8)==1&&v[0]==L'1';
  }
  template<class T> bool read(uintptr_t addr,T& value) const noexcept {
    SIZE_T n=0;
    return process && addr>=0x10000 && ReadProcessMemory(process,reinterpret_cast<LPCVOID>(addr),&value,sizeof(value),&n)&&n==sizeof(value);
  }
  bool attach(HWND window) {
    if(!enabled())return false;
    DWORD owner=0;GetWindowThreadProcessId(window,&owner);
    DWORD fg=0;GetWindowThreadProcessId(GetForegroundWindow(),&fg);
    if(!owner||owner!=fg||owner==GetCurrentProcessId())return false;
    if(connected&&pid==owner)return true;
    const uint64_t now=GetTickCount64();
    if(now<nextAttach)return false;
    nextAttach=now+1000;close();
    wchar_t root[32768]{};
    DWORD n=GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA06_ROOT",root,32768);
    if(!n||n>=32768)return false;
    const std::wstring base(root,n);
    process=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,owner);
    if(!process)return false;
    wchar_t image[32768]{};DWORD count=32768;
    const std::wstring exe=base+L"\\hl2.exe";
    if(!QueryFullProcessImageNameW(process,0,image,&count)||_wcsicmp(image,exe.c_str())!=0){
      close();return false;
    }
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,owner);
    if(snap==INVALID_HANDLE_VALUE){close();return false;}
    MODULEENTRY32W me{};me.dwSize=sizeof(me);
    const std::wstring ep=base+L"\\bin\\engine.dll",cp=base+L"\\portal_rtx\\bin\\client.dll",
      ip=base+L"\\bin\\inputsystem.dll";
    bool input=false;
    if(Module32FirstW(snap,&me))do{
      if(_wcsicmp(me.szExePath,ep.c_str())==0 && me.modBaseSize==0x6c1000)
        engine=reinterpret_cast<uintptr_t>(me.modBaseAddr);
      if(_wcsicmp(me.szExePath,cp.c_str())==0 && me.modBaseSize==0x5c9000)
        client=reinterpret_cast<uintptr_t>(me.modBaseAddr);
      if(_wcsicmp(me.szExePath,ip.c_str())==0 && me.modBaseSize==0x2b000)input=true;
    }while(Module32NextW(snap,&me));
    CloseHandle(snap);
    // Verify relocated machine code of engine GetViewAngles.
    std::array<uint8_t,14> get{};
    const std::array<uint8_t,10> prefix{{0x55,0x8b,0xec,0x8b,0x45,0x08,0xf3,0x0f,0x10,0x05}};
    uint32_t absolute=0;
    if(!engine||!client||!input||!read(engine+0xA2F90,get)||
       !std::equal(prefix.begin(),prefix.end(),get.begin())){close();return false;}
    std::memcpy(&absolute,get.data()+10,4);
    if(absolute!=engine+0x459ADC){close();return false;}
    // VClient017::GetPlayerView -> CViewRender::GetPlayerViewSetup.
    // Its verified vtable slot 12 returns this+8 (lea eax,[ecx+8]; ret).
    std::array<uint8_t,4> getter{};
    const std::array<uint8_t,4> expected{{0x8d,0x41,0x08,0xc3}};
    uint32_t slot=0;
    if(!read(client+0x3D20E8+12*4,slot)||slot!=client+0xB7840||
       !read(client+0xB7840,getter)||getter!=expected){close();return false;}
    wchar_t opt[8]{};
    if(GetEnvironmentVariableW(L"PORTALRTX_REFLEX2_ALPHA06_MODE",opt,8)==1){
      if(opt[0]==L'1')mode=1;else if(opt[0]==L'2')mode=2;
    }
    pid=owner;connected=true;
    Logger::info(str::format("[ALPHA06] SOURCE_CAMERA_CONNECTED read_only=1 pid=",pid," mode=",mode));
    return true;
  }
  bool sample(HWND window,Sample& out) {
    try {
    if(!attach(window))return false;
    uint32_t active=0,viewPtr=0;
    int32_t local=-1;
    if(!read(engine+0x45513C,active)||active!=6||
       !read(engine+0x4551B4,local)||local<0||local>63||
       !read(client+0x5034C4,viewPtr)||viewPtr!=client+0x503510)return false;
    // Read the object header + CViewSetup prefix twice; discard torn snapshots.
    // The 32-bit pointer is widened explicitly, never interpreted as x64.
    std::array<uint8_t,0x68> a{},b{};
    std::array<float,3> anglesA{},anglesB{};
    if(!read(viewPtr,a)||!read(engine+0x459ADC,anglesA)||
       !read(viewPtr,b)||!read(engine+0x459ADC,anglesB)||
       a!=b||anglesA!=anglesB)return false;
    auto u32=[&](unsigned offset){uint32_t v=0;std::memcpy(&v,a.data()+offset,4);return v;};
    auto f32=[&](unsigned offset){float v=0;std::memcpy(&v,a.data()+8+offset,4);return double(v);};
    const uint32_t width=u32(8+0x10),height=u32(8+0x18);
    if(u32(0)!=client+0x3D20E8||width<320||width>16384||height<200||height>16384||
       u32(8+0x1c)!=0||a[8+0x24]!=0)return false;
    out.fov=f32(0x38);
    for(unsigned j=0;j<3;++j){
      out.origin[j]=f32(0x40+4*j);out.angles[j]=f32(0x4c+4*j);out.inputAngles[j]=anglesA[j];
    }
    uint32_t activeAgain=0,ptrAgain=0;
    if(!read(engine+0x45513C,activeAgain)||activeAgain!=6||
       !read(client+0x5034C4,ptrAgain)||ptrAgain!=viewPtr)return false;
    out.tick=GetTickCount64();
    return valid(out);
    }catch(...){close();return false;}
  }
};
}} // namespace dxvk::reflex2_alpha06
