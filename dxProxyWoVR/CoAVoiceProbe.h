#pragma once
#include <windows.h>
#include <cstdio>
#include <string>
#include <atomic>
namespace CoAVoiceProbe {
using Sink=void (__cdecl *)(const char*,void*);
using Run=int (__cdecl *)(const char*,const char*,HANDLE,Sink,void*,char*,size_t);
struct Test {
    std::wstring dir;
    HANDLE timer=nullptr;
    HANDLE thread=nullptr;
    HMODULE owner=nullptr;
    FILE* log=nullptr;
    std::atomic<bool> cancelled{false};
    bool down=false,armed=false;
};
inline void __cdecl emit(const char* line,void* p) {
    auto& t=*static_cast<Test*>(p);
    if(t.cancelled.load()) return;
    if(!line) line="READY";
    std::fprintf(t.log,"%s\n",line);
    std::fflush(t.log);
}
inline std::string utf8(const std::wstring& path){
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path.c_str(),-1,nullptr,0,nullptr,nullptr);
    if(n<=0) return {};
    std::string r(n,'\0');
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path.c_str(),-1,&r[0],n,nullptr,nullptr))return {};
    r.resize(n-1);return r;
}
inline DWORD WINAPI worker(void* p){
    auto& t=*static_cast<Test*>(p);
    HMODULE lib=nullptr;
    int rc=-1;
    try {
        if(_wfopen_s(&t.log,(t.dir+L"voice-test.log").c_str(),L"wb")==0 && t.log){
            emit("START",p);
            auto model=utf8(t.dir+L"en-ru-uk.tzf");
            auto vad=utf8(t.dir+L"silero_vad.onnx");
            lib=LoadLibraryExW((t.dir+L"CoAVoicePause.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
            if(!lib){
                DWORD e=GetLastError();
                std::fprintf(t.log,"LOAD ERROR %lu\n",e);
            }else{
                auto run=reinterpret_cast<Run>(GetProcAddress(lib,"cv_run"));
                if(run && !model.empty() && !vad.empty() && !t.cancelled.load()){
                    char why[512]={};
                    rc=run(model.c_str(),vad.c_str(),t.timer,emit,p,why,sizeof why);
                    if(rc)std::fprintf(t.log,"ASR ERROR %s\n",why);
                }else std::fputs("Missing cv_run, invalid path or cancelled\n",t.log);
            }
        }
    }catch(...){rc=-2;}
    if(lib)FreeLibrary(lib);
    if(t.log){std::fprintf(t.log,"END %d\n",rc);std::fclose(t.log);t.log=nullptr;}
    FreeLibraryAndExitThread(t.owner,0);
    return 0;
}
inline Test* init(){
    wchar_t path[32768];
    DWORD n=GetModuleFileNameW(nullptr,path,32768);
    if(!n || n>=32768)return nullptr;
    std::wstring dir(path,n);
    auto slash=dir.find_last_of(L"\\/");
    if(slash==std::wstring::npos)return nullptr;
    dir.resize(slash+1);dir+=L"CoAVoice\\";
    if(GetFileAttributesW((dir+L"voice-test.enabled").c_str())==INVALID_FILE_ATTRIBUTES)return nullptr;
    // Process-lifetime state. No thread waits or destructors under loader lock.
    auto t=new Test; t->dir.swap(dir);return t;
}
inline void tick(Test& t){
    DWORD pid=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    bool focus=pid==GetCurrentProcessId();
    bool down=(GetAsyncKeyState(VK_F8)&0x8000)!=0;
    bool pressed=focus && down && !t.down && t.armed;
    t.down=down;
    if(focus && !down)t.armed=true;
    if(!focus)t.armed=false;
    if(t.thread){
        if(WaitForSingleObject(t.thread,0)==WAIT_OBJECT_0){
            CloseHandle(t.thread); CloseHandle(t.timer);
            t.thread=nullptr;t.timer=nullptr;
        }else if((pressed || !focus) && !t.cancelled.exchange(true)){
            LARGE_INTEGER instant={};instant.QuadPart=-1;
            SetWaitableTimer(t.timer,&instant,0,nullptr,nullptr,FALSE);
        }
        return;
    }
    if(!pressed)return;
    t.cancelled.store(false);
    t.timer=CreateWaitableTimerW(nullptr,TRUE,nullptr);
    if(!t.timer)return;
    LARGE_INTEGER due={};due.QuadPart=-300000000LL;
    if(SetWaitableTimer(t.timer,&due,0,nullptr,nullptr,FALSE) &&
       GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&worker),&t.owner)){
        t.thread=CreateThread(nullptr,0,worker,&t,0,nullptr);
        if(t.thread)return;
        FreeLibrary(t.owner);
    }
    CloseHandle(t.timer);t.timer=nullptr;
}
inline void check() noexcept{
    static std::atomic_flag busy=ATOMIC_FLAG_INIT;
    if(busy.test_and_set())return;
    try{static Test* t=init();if(t)tick(*t);}catch(...){}
    busy.clear();
}
}
