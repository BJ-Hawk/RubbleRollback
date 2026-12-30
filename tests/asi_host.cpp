#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vise.hpp>
#include <vise_natives.hpp>
#include <cstdio>
#include <string_view>
#include <cassert>
#include <cstring>
#include <vector>
static vise_tick_fn tick{};
static vise_hud_fn hud{};
static vise_key_fn key{};
static vise_target_image_info_v1 image{};
using Attach=int(*)(uintptr_t,uintptr_t,uint32_t,int,bool);
static Attach submit{};
using Handoff=void(*)(const void*);
static Handoff transfer{};
static int transferred{};
static void originalTransfer(const void* packet){
    assert(packet);++transferred;
}
static int originalPut(uintptr_t truck,uintptr_t car,uint32_t force,int slot,bool contact){
    assert(truck==11&&car==22&&force==1&&slot==0&&!contact);return 123;
}
static int nativeCount=0,playerChecks=0;
static float arm=0;
template<typename Fn> Fn load(HMODULE dll,const char* name){
    FARPROC f=GetProcAddress(dll,name);
    assert(f);Fn fn;static_assert(sizeof(fn)==sizeof(f));std::memcpy(&fn,&f,sizeof(fn));return fn;
}
int main(int argc,char** argv){
    const char* path=argc>1?argv[1]:".\\RubbleRollback.asi";
    HMODULE dll=LoadLibraryA(path);assert(dll);
    auto init=load<vise_plugin_entry_fn>(dll,"vise_plugin_init");
    auto stop=load<vise_plugin_shutdown_fn>(dll,"vise_plugin_shutdown");
    vise_host_api_v1 api{};
    api.size=sizeof(api);api.abi_major=VISE_ABI_MAJOR;api.abi_minor=VISE_ABI_MINOR;
    api.log=[](void*,vise_log_level_t,vise_str_view_t s){std::printf("%.*s\n",static_cast<int>(s.len),s.data);};
    api.register_tick=[](void*,vise_tick_fn cb,void*,vise_handle_t* h){assert(!tick);tick=cb;*h={1,1};return VISE_OK;};
    api.unregister_tick=[](void*,vise_handle_t h){assert(h.id==1);tick=nullptr;return VISE_OK;};
    api.register_hud=[](void*,vise_hud_fn cb,void*,vise_handle_t* h){assert(!hud);hud=cb;*h={2,1};return VISE_OK;};
    api.unregister_hud=[](void*,vise_handle_t h){assert(h.id==2);hud=nullptr;return VISE_OK;};
    api.register_key=[](void*,vise_key_fn cb,void*,vise_handle_t* h){assert(!key);key=cb;*h={3,1};return VISE_OK;};
    api.unregister_key=[](void*,vise_handle_t h){assert(h.id==3);key=nullptr;return VISE_OK;};
    api.query_capability=[](void*,vise_str_view_t,int32_t* b){*b=1;return VISE_OK;};
    api.target_image=[](void*,vise_target_image_info_v1* info){*info=image;return VISE_OK;};
    api.register_hook=[](void*,const vise_hook_desc_v1* desc,vise_handle_t* h){
        assert(desc&&desc->size==sizeof(*desc));
        if(desc->target_rva==0x0388a040){
            const unsigned char expected[]{0x48,0x81,0xec,0xb8,0,0,0,0x48,0x8b,0x41,8,0x48,0x8d,0x54,0x24,0x20};
            assert(!transfer&&desc->expected_len==sizeof(expected)&&!std::memcmp(expected,desc->expected,sizeof(expected)));
            transfer=std::bit_cast<Handoff>(desc->detour);*desc->original=std::bit_cast<void*>(&originalTransfer);
            *h={6,1};return VISE_OK;
        }
        unsigned char sig[]{0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,8,1,0,0};
        assert(desc->expected_len==sizeof(sig)&&!std::memcmp(sig,desc->expected,sizeof(sig)));
        assert(!submit&&desc->target_rva==0x01b2bcc0);
        submit=std::bit_cast<Attach>(desc->detour);*desc->original=std::bit_cast<void*>(&originalPut);*h={5,1};
        return VISE_OK;
    };
    api.unregister_hook=[](void*,vise_handle_t h){
        if(h.id==6){assert(transfer);transfer=nullptr;return VISE_OK;}
        assert(submit&&h.id==5);submit=nullptr;return VISE_OK;
    };
    api.invoke_native=[](void*,uint64_t call,vise_native_ctx_v1* ctx){
        ++nativeCount;
        if(call==vise::natives::PAD::GET_CONTROL_NORMAL){
            assert(ctx->arg_count==2&&ctx->args[0]==0);
            assert(ctx->args[1]==0x231477f0u);
            ctx->return_count=1; std::memcpy(&ctx->returns[0],&arm,4);return VISE_OK;
        }
        assert(call==vise::natives::PLAYER::PLAYER_PED_ID);
        ++playerChecks;return VISE_ERR_UNAVAILABLE;
    };
    vise_plugin_info_v1 info{};
    image.size=sizeof(image);image.coff_timestamp=0x6AF783D4;image.image_size=184995840;
    image.build=vise::view("1.0.2.1");
    assert(init(&api,&info)==VISE_ERR_NOT_SUPPORTED);assert(!tick&&!hud);
    // Data-only signature fixture, never executed. No running game needed.
    std::vector<unsigned char> sample(0x057d0000);
    image.base_address=reinterpret_cast<uintptr_t>(sample.data());
    assert(init(&api,&info)==VISE_ERR_NOT_SUPPORTED);assert(!tick&&!hud);
    constexpr unsigned char va[]={0x56,0x48,0x83,0xec,0x20,0xe8,0x76,0x22,0x70,0xff,0x48,0x85,0xc0,0x74,0x1e,0x48};
    constexpr unsigned char fr[]={0x56,0x48,0x83,0xec,0x20,0x0f,0xb6,0x41,0x30,0x48,0x89,0xce,0x24,0xfe,0x3c,0x02};
    std::memcpy(sample.data()+0x00d35050,va,sizeof(va));std::memcpy(sample.data()+0x04e258f0,fr,sizeof(fr));
    assert(init(&api,&info)==VISE_ERR_NOT_SUPPORTED);assert(!tick&&!hud);
    constexpr unsigned char motion[]={0x48,0x83,0xec,0x58,0x8a,0x84,0x24,0x80,0,0,0,0x4c,0x8d,0x54,0x24,0x40};
    constexpr unsigned char reset[]={0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x4c,0x8b,0x81,0xd8,1,0,0,0x31,0xc0};
    std::memcpy(sample.data()+0x04e2a370,motion,sizeof(motion));
    std::memcpy(sample.data()+0x04e2c4e0,reset,sizeof(reset));
    assert(init(&api,&info)==VISE_ERR_NOT_SUPPORTED);
    constexpr unsigned char lampSig[]={0x89,0xc8,0x25,0,0,0x3e,0,0x3d,0,0,4,0,0x75,0x3a,0x81,0xe1};
    std::memcpy(sample.data()+0x04e9dbe0,lampSig,sizeof(lampSig));
    // A changed carrier path must disable both pickup callbacks, but
    // must not break the independent bed controls.
    assert(init(&api,&info)==VISE_OK);
    assert(tick&&!submit);stop(&api);
    constexpr unsigned char sensor[]{0x42,0x80,0x7c,0x2d,0x38,1,0x0f,0x85,0xda,0xfe,0xff,0xff};
    constexpr unsigned char call[]{0x44,0x0f,0xb6,0x40,0x39,0x48,0x8b,0x54,0x24,0x70,0x48,0x89,0xd9,0x45,0x89,0xf9,0xc6,0x44,0x24,0x20,1,0xe8,0xcc,0x90,0x77,0};
    constexpr unsigned char script[]{0x48,0x89,0xf9,0x48,0x89,0xc2,0x41,0xb8,1,0,0,0,0x41,0x89,0xf1,0xc6,0x44,0x24,0x20,0,0xe8,0x83,0xeb,6,0xfd};
    constexpr unsigned char align[]{0x42,0x80,0xbc,0x2e,0x90,0,0,0,0,0x75,0x4f,0x41,0xf6,0x84,0x24,0x29,2,0,0,2,0x75,0x44};
    constexpr unsigned char fromContact[]{0x41,0x80,0xbe,0xb5,0,0,0,0,0x75,0x6e};
    std::memcpy(sample.data()+0x13b2917,sensor,sizeof(sensor));
    std::memcpy(sample.data()+0x13b2bda,call,sizeof(call));
    std::memcpy(sample.data()+0x4abd124,script,sizeof(script));
    std::memcpy(sample.data()+0x38876a2,align,sizeof(align));
    std::memcpy(sample.data()+0x57c30a7,fromContact,sizeof(fromContact));
    constexpr unsigned char loader[]{0x89,0xc8,0x25,0,0,0x3e,0,0x3d,0,0,4,0,0x75,0x23,0x81,0xe1};
    constexpr unsigned char cable[]{0x89,0xc8,0x25,0,0,0x3e,0,0x3d,0,0,8,0,0x75,0x3a,0x81,0xe1};
    std::memcpy(sample.data()+0x4e4f2e0,loader,sizeof(loader));
    std::memcpy(sample.data()+0x53c0100,cable,sizeof(cable));
    // Unknown parked attachment layout leaves only the original Hook callback active.
    assert(init(&api,&info)==VISE_OK);assert(submit&&!transfer);stop(&api);
    constexpr unsigned char sockets[]{0xe8,0xa3,0x20,0x2a,0xfe,0x84,0xc0,0x0f,0x84,0x4d,5,0,0};
    constexpr unsigned char queue[]{0x4c,0x89,0xbc,0x24,0x30,1,0,0,0x48,0x89,0xb4,0x24,0x38,1,0,0,
        0xc5,0xf8,0x29,0x84,0x24,0x40,1,0,0,0x48,0x89,0x44,0x24,0x30,0x48,0x8d,5,0x47,1,0,0};
    constexpr unsigned char packet[]{0xc5,0xf8,0x28,0x41,0x30,0xc5,0xf8,0x29,0x42,0x20,0xc5,0xf8,0x28,0x41,0x40,
        0xc5,0xf8,0x29,0x42,0x30,0xc5,0xf8,0x28,0x41,0x10,0xc5,0xf8,0x29,0x42,0x40,0xc5,0xf8,0x28,0x41,0x20,
        0xc5,0xf8,0x29,0x42,0x50,0xc5,0xf8,0x29,0x4a,0x70,0xc7,0x42,0x60,2,0,0,0,0x48,0x8b,9,0xe8,0x63,0x50,0x25,0xfd};
    std::memcpy(sample.data()+0x3889a58,sockets,sizeof(sockets));
    std::memcpy(sample.data()+0x3889ed4,queue,sizeof(queue));
    std::memcpy(sample.data()+0x388a091,packet,sizeof(packet));
    // Even with matching code, reject unknown sizes below, between and above the two layouts.
    auto rejected=[&](){
        assert(init(&api,&info)==VISE_ERR_NOT_SUPPORTED);
        assert(!tick&&!submit&&!transfer&&!hud&&!key);
    };
    for(auto size:{184991744u,184999936u,185024512u}){
        image.image_size=size;
        rejected();
    }
    // Legacy and Vodka Native both require the same build stamp and mandatory signatures.
    for(auto size:{184995840u,185020416u}){
        image.image_size=size;
        ++image.coff_timestamp;rejected();--image.coff_timestamp;
        sample[0x04e9dbe0]^=1;rejected();sample[0x04e9dbe0]^=1;
        assert(init(&api,&info)==VISE_OK);assert(tick&&submit&&transfer);
        stop(&api);assert(!tick&&!submit&&!transfer);
    }
    assert(init(&api,&info)==VISE_OK);assert(submit&&transfer);
    alignas(16) uintptr_t unrelated[10]{22,11};transfer(unrelated);assert(transferred==1);
    assert(submit(11,22,1,0,false)==123);
    assert(std::string_view(info.version.data,info.version.len)=="0.9.5");
    for(unsigned id:{101u,102u}){
        const auto r=FindResourceW(dll,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
        assert(r&&SizeofResource(dll,r)>20000);
        const auto header=LockResource(LoadResource(dll,r));
        assert(header&&!std::memcmp(header,"RIFF",4));
    }
    assert(tick&&!hud);assert(std::string_view(info.name.data,info.name.len)=="RubbleRollback");
    assert(init(&api,&info)==VISE_ERR_ALREADY_REGISTERED);
    for(int i=0;i<120;++i){tick(nullptr,1./60.);assert(!hud);}
    assert(nativeCount==playerChecks&&!key&&playerChecks>=3&&playerChecks<=4);
    arm=.10f;for(int i=0;i<60;++i)tick(nullptr,1./60.);
    arm=1.f;for(int i=0;i<18;++i)tick(nullptr,1./60.);
    arm=-1.f;for(int i=0;i<30;++i)tick(nullptr,1./60.);
    arm=1.f;for(int i=0;i<15;++i)tick(nullptr,1./60.);
    assert(playerChecks>=6&&playerChecks<=7&&nativeCount==playerChecks);
    stop(&api);assert(!tick&&!hud&&!key&&!submit&&!transfer);
    api.register_hook=nullptr;api.unregister_hook=nullptr;
    assert(init(&api,&info)==VISE_OK);
    assert(tick&&!hud&&!key&&!submit&&!transfer);
    stop(&api);assert(!tick&&!hud&&!key&&!submit);
    assert(FreeLibrary(dll));puts("Binary lifecycle, build guards, no off-seat PAD queries, no HUD overlay or keyboard listener, shutdown passed");
}
