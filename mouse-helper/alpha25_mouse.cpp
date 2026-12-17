// Alpha02 optional, separate process. Only relative mouse motion while the
// exact launched game PID is foreground and the hardware cursor is hidden.
// Shared memory holds cumulative counts, never a disk log of input.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <string>
#include <limits>
#include "rtx_reflex2_alpha11.h"
#include "alpha25_focus_policy.h"
using dxvk::reflex2_alpha10::RawSample;
namespace clock10=dxvk::reflex2_alpha10;
namespace {
DWORD target=0;
HANDLE game=nullptr, mapping=nullptr, lock=nullptr;
using Feed11=dxvk::reflex2_alpha11::Feed;
Feed11* shared=nullptr;
Feed11 stream{};
RawSample local{};
Alpha25Focus focus25{};
bool acceptsInput25=false;
uint64_t graceUs25=45000;
uint64_t epochTransitions25=0, mouseSuppressed25=0;
void updateFocus() {
  DWORD pid=0;
  const HWND foreground=GetForegroundWindow();
  const bool sameGame=foreground && GetWindowThreadProcessId(foreground,&pid) && pid==target;
  CURSORINFO ci{sizeof(CURSORINFO)};
  const bool cursorHidden=sameGame && GetCursorInfo(&ci) && !(ci.flags&CURSOR_SHOWING);
  const uint64_t now=clock10::nowUs();
  const uint32_t active=focus25.update(sameGame,cursorHidden,now,graceUs25)?1u:0u;
  // During a momentary cursor-visible glitch, KEEP epoch continuity but do
  // NOT collect menu/overlay mouse movement. Leaving game foreground always
  // disables immediately; prolonged cursor-visible periods disable too.
  acceptsInput25=bool(active)&&cursorHidden;
  if(active!=local.active) {
    ++epochTransitions25;++local.epoch;local.active=active;
    local.x=local.y=0;local.events=0;local.lastEvent=0;
  }
  local.tick=now;
}
void publish() {
  stream.store(local);
  DWORD r=WaitForSingleObject(lock,0);
  if(r==WAIT_OBJECT_0 || r==WAIT_ABANDONED) {
    *shared=stream;ReleaseMutex(lock);
  }
}
LRESULT CALLBACK wndproc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  if(msg==WM_INPUT) {
    updateFocus();
    if(local.active && !acceptsInput25)++mouseSuppressed25;
    if(local.active && acceptsInput25) {
      RAWINPUT raw{};UINT size=sizeof(raw);
      const UINT got=GetRawInputData(reinterpret_cast<HRAWINPUT>(lp),RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER));
      if(got!=UINT(-1) && got>=sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE) &&
         raw.header.dwType==RIM_TYPEMOUSE && !(raw.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)) {
        const auto dx=raw.data.mouse.lLastX,dy=raw.data.mouse.lLastY;
        if(dx || dy) {
          local.tick=clock10::nowUs();
          local.x+=dx;local.y+=dy;++local.events;local.lastEvent=local.tick;
        }
      }
    }
    publish();
    return DefWindowProcW(w,msg,wp,lp);
  }
  if(msg==WM_TIMER) {
    if(WaitForSingleObject(game,0)!=WAIT_TIMEOUT) {PostQuitMessage(0);return 0;}
    updateFocus();publish();
    static uint64_t lastReport25=0;
    if(local.tick>=lastReport25 && local.tick-lastReport25>=5000000ULL){
      lastReport25=local.tick;
      std::printf("ALPHA25_MOUSE_STATUS blips=%llu epochs=%llu suppressed_menu_packets=%llu active=%u\n",
        static_cast<unsigned long long>(focus25.recoveredBlips),
        static_cast<unsigned long long>(epochTransitions25),
        static_cast<unsigned long long>(mouseSuppressed25),local.active);
      std::fflush(stdout);
    }
    return 0;
  }
  if(msg==WM_CLOSE) {PostQuitMessage(0);return 0;}
  return DefWindowProcW(w,msg,wp,lp);
}
}
int wmain(int argc,wchar_t** argv) {
  if(argc!=3)return 2;
  wchar_t* end=nullptr;
  const unsigned long parsed=std::wcstoul(argv[1],&end,10);
  if(!parsed || !end || *end)return 2;
  target=static_cast<DWORD>(parsed);
  local.magic=clock10::kMagic;
  if(!clock10::nowUs())return 8;
  const std::wstring name=argv[2];
  const std::wstring prefix=L"Local\\PortalRTXReflex2Alpha14-";
  if(name.rfind(prefix,0)!=0 || name.size()!=prefix.size()+32 ||
     name.find_first_not_of(L"0123456789abcdef",prefix.size())!=std::wstring::npos)return 2;
  wchar_t graceText[16]{};
  const DWORD graceLen=GetEnvironmentVariableW(L"PORTALRTX_ALPHA25_FOCUS_GRACE_MS",graceText,16);
  if(graceLen>0 && graceLen<16){
    wchar_t* endGrace=nullptr;
    const unsigned long n=std::wcstoul(graceText,&endGrace,10);
    if(endGrace==graceText+graceLen && n<=75)graceUs25=n*1000ULL;
  }
  game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,target);
  if(!game)return 3;
  wchar_t path[32768]{};DWORD len=32768;
  if(!QueryFullProcessImageNameW(game,0,path,&len))return 3;
  const wchar_t* base=std::wcsrchr(path,L'\\');
  if(_wcsicmp(base?base+1:path,L"hl2.exe")!=0 && _wcsicmp(base?base+1:path,L"portalrtx.exe")!=0)return 3;
  mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Feed11),name.c_str());
  if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)return 4;
  lock=CreateMutexW(nullptr,FALSE,(name+L"-lock").c_str());
  if(!lock || GetLastError()==ERROR_ALREADY_EXISTS)return 4;
  shared=static_cast<Feed11*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(Feed11)));
  if(!shared)return 4;
  updateFocus();publish();
  HINSTANCE instance=GetModuleHandleW(nullptr);
  WNDCLASSW wc{};wc.lpfnWndProc=wndproc;wc.hInstance=instance;wc.lpszClassName=L"PortalRTXReflex2Alpha14Mouse";
  if(!RegisterClassW(&wc))return 5;
  HWND w=CreateWindowExW(0,wc.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,instance,nullptr);
  if(!w)return 5;
  RAWINPUTDEVICE rid{1,2,RIDEV_INPUTSINK,w}; // Mouse only, in this separate process.
  if(!RegisterRawInputDevices(&rid,1,sizeof(rid)))return 6;
  if(!SetTimer(w,1,10,nullptr))return 6;
  std::printf("ALPHA25_MOUSE_HELPER=READY focus_grace_ms=%llu no_motion_synthesis=1\n",
    static_cast<unsigned long long>(graceUs25/1000ULL));std::fflush(stdout);
  MSG msg{};int rc=0;
  for(;;) {const BOOL r=GetMessageW(&msg,nullptr,0,0);if(r<=0){if(r<0)rc=7;break;}DispatchMessageW(&msg);}
  std::printf("ALPHA25_MOUSE_FINAL recovered_cursor_blips=%llu epoch_transitions=%llu suppressed_menu_input=%llu\n",
    static_cast<unsigned long long>(focus25.recoveredBlips),
    static_cast<unsigned long long>(epochTransitions25),
    static_cast<unsigned long long>(mouseSuppressed25));std::fflush(stdout);
  local.active=0;++local.epoch;local.x=local.y=0;local.tick=clock10::nowUs();publish();
  KillTimer(w,1);RAWINPUTDEVICE remove{1,2,RIDEV_REMOVE,nullptr};
  RegisterRawInputDevices(&remove,1,sizeof(remove));DestroyWindow(w);
  UnmapViewOfFile(shared);CloseHandle(lock);CloseHandle(mapping);CloseHandle(game);
  return rc;
}
