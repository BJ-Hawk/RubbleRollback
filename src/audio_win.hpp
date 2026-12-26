// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "hydraulics.hpp"
#include <windows.h>
#include <combaseapi.h>
#include <xaudio2.h>
#include <bit>
#include <cwchar>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"user32.lib")

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace rb::hydraulics {
inline Clip resource(HMODULE mod,unsigned id){
    auto r=FindResourceW(mod,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
    auto h=r?LoadResource(mod,r):nullptr;
    return h?pcm(LockResource(h),SizeofResource(mod,r)):Clip{};
}
inline Clips sounds(HMODULE mod){return {resource(mod,101),resource(mod,102)};}

inline float volume(){
    // The ASI itself may be a hot-reload copy in a temporary directory.
    const auto core=GetModuleHandleW(L"vise_core.dll");
    wchar_t file[MAX_PATH]{};
    const DWORD len=core?GetModuleFileNameW(core,file,MAX_PATH):0;
    if(!len||len>=MAX_PATH)return .60f;
    const auto last=std::wcsrchr(file,L'\\');
    constexpr wchar_t name[]=L"plugins\\RubbleRollback.ini";
    if(!last||last-file+1+std::size(name)>MAX_PATH)return .60f;
    std::memcpy(last+1,name,sizeof(name));
    const auto percent=GetPrivateProfileIntW(L"Audio",L"HydraulicsVolume",60,file);
    return std::clamp(static_cast<int>(percent),0,100)*.01f;
}

// All access is on the VISE script tick or after that tick is unregistered.
// XAudio2 only reads the buffers. It never calls into a hot-unloaded ASI.
struct Output {
    HMODULE library{};
    CO_MTA_USAGE_COOKIE cookie{};
    IXAudio2* engine{};
    IXAudio2MasteringVoice* master{};
    IXAudio2SourceVoice* voice{};
    static constexpr unsigned count=4, frames=sampleRate/50;
    std::array<std::array<int16_t,frames*2>,count> buffers{};
    unsigned head{};
    Clips clips{};
    Mixer mixer{};
    uint32_t owner{};
    float gain{-1.f};
    bool failed{};

    void quiet(){
        if(voice){voice->DestroyVoice();voice=nullptr;}
        if(engine&&owner)engine->StopEngine();
        owner=0;head=0;mixer={};
    }
    void close(){
        quiet();
        if(master){master->DestroyVoice();master=nullptr;}
        if(engine){engine->Release();engine=nullptr;}
        if(library){FreeLibrary(library);library=nullptr;}
        if(cookie){CoDecrementMTAUsage(cookie);cookie=nullptr;}
        clips={};failed=false;gain=-1.f;
    }
    bool open(){
        clips=sounds(reinterpret_cast<HMODULE>(&__ImageBase));
        if(!clips.valid()||FAILED(CoIncrementMTAUsage(&cookie)))return false;
        library=LoadLibraryExW(L"xaudio2_9.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!library)return false;
        using Create=HRESULT(WINAPI*)(IXAudio2**,UINT32,XAUDIO2_PROCESSOR);
        auto create=std::bit_cast<Create>(GetProcAddress(library,"XAudio2Create"));
        return create&&SUCCEEDED(create(&engine,0,XAUDIO2_DEFAULT_PROCESSOR))&&
               SUCCEEDED(engine->CreateMasteringVoice(&master));
    }
    bool update(uint32_t serial,Mix mix){
        if(!serial&&!owner)return true;
        if(owner&&serial&&owner!=serial)quiet();
        if(!engine){
            if(!open())return false;
        }else if(!voice&&FAILED(engine->StartEngine()))return false;
        if(!voice){
            const WAVEFORMATEX format{WAVE_FORMAT_PCM,2,sampleRate,4*sampleRate,4,16,0};
            if(FAILED(engine->CreateSourceVoice(&voice,&format,XAUDIO2_VOICE_NOPITCH,1.f))||
               FAILED(voice->Start()))return false;
        }
        XAUDIO2_VOICE_STATE state{};
        voice->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
        // No script ticks during pause or a long stall. Never play stale
        // motion on resume, including a delayed pressure release.
        if(!state.BuffersQueued){
            if(!serial){quiet();return true;}
            mixer={};owner=0;
        }
        if(serial)owner=serial;
        mixer.drive(serial,mix);
        // At most 80 ms queued. If the game stops ticking, the pump goes
        // silent by itself. Only reuse slots XAudio2 has finished reading.
        for(unsigned i=state.BuffersQueued;i<count&&mixer.owner;++i){
            auto& block=buffers[head];
            const int n=mixer.render(clips,block);
            if(!n)return false;
            XAUDIO2_BUFFER out{};
            out.AudioBytes=static_cast<UINT32>(n*4);
            out.pAudioData=reinterpret_cast<const BYTE*>(block.data());
            if(!mixer.owner)out.Flags=XAUDIO2_END_OF_STREAM;
            if(FAILED(voice->SubmitSourceBuffer(&out)))return false;
            head=(head+1)%count;
        }
        return true;
    }
};

inline bool foreground(){
    DWORD process{};
    const auto window=GetForegroundWindow();
    return window&&GetWindowThreadProcessId(window,&process)&&process==GetCurrentProcessId();
}
} // namespace rb::hydraulics
