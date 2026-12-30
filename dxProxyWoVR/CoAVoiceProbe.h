#pragma once
#include <windows.h>
#include <string>
#include <fstream>

namespace CoAVoiceProbe {
inline bool once() {
    wchar_t exe[32768];
    DWORD n=GetModuleFileNameW(nullptr,exe,32768);
    if (!n || n>=32768) return false;
    std::wstring base(exe,n);
    auto slash=base.find_last_of(L"\\/");
    if (slash==std::wstring::npos) return false;
    base.resize(slash+1);
    std::wstring dir=base+L"CoAVoice\\";
    if (GetFileAttributesW((dir+L"probe.enabled").c_str())==INVALID_FILE_ATTRIBUTES)
        return false;
    std::ofstream log((dir+L"probe.log").c_str(),std::ios::out|std::ios::trunc);
    if (!log) return false;
    log<<"CoAVoice probe pid="<<GetCurrentProcessId()<<" bits="<<sizeof(void*)*8<<std::endl;
    for(auto name : {L"en-ru-uk.tzf",L"silero_vad.onnx"}) {
        WIN32_FILE_ATTRIBUTE_DATA info={};
        if (!GetFileAttributesExW((dir+name).c_str(),GetFileExInfoStandard,&info)
            || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !info.nFileSizeLow) {
            log<<"MODEL MISSING OR EMPTY"<<std::endl;
            return false;
        }
        log<<"Model file bytes="<<info.nFileSizeLow<<std::endl;
    }
    log<<"Checking library (no capture)"<<std::endl;
    HMODULE lib=LoadLibraryExW((dir+L"CoAVoicePause.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) {
        DWORD e=GetLastError();
        log<<"LOAD ERROR "<<e<<std::endl;
        return false;
    }
    bool found=GetProcAddress(lib,"cv_run")!=nullptr;
    log<<(found?"cv_run OK":"cv_run MISSING")<<std::endl;
    if (!FreeLibrary(lib)) { log<<"RELEASE ERROR"<<std::endl; return false; }
    if (found) log<<"PROBE PASS"<<std::endl;
    return found;
}
inline void check() noexcept {
    static const bool done=[]() noexcept {
        try { return once(); } catch (...) { return false; }
    }();
    (void)done;
}
}
