#pragma once
#include <bit>
#include <cstddef>
#include "controls.hpp"
#include <vise_game.hpp>

namespace rb {
namespace U=vise::natives::HUD;
// Prefix of VISE Game UI ABI 1 through text_key_release. Request only
// the prefix, so hosts may extend the table. Both text calls are from
// core/include/vise/game_ui.hpp in the VISE SDK source tree.
struct TextApi {
    uint32_t size{},version{},available{},reserved{};
    void* ctx{};
    void* prior[55]{};
    vise_status_t (VISE_CALL *text_key)(void*,const char*,uint32_t*){};
    vise_status_t (VISE_CALL *text_key_release)(void*,uint32_t){};
    bool bind(){
        if(ctx&&text_key&&text_key_release)return true;
        using Get=int(VISE_CALL*)(void*,uint32_t);
        const auto mod=GetModuleHandleW(L"vise_core.dll");
        if(!mod)return false;
        auto get=std::bit_cast<Get>(GetProcAddress(mod,"vise_core_get_gameui_api"));
        TextApi copy{};
        if(!get||!get(&copy,sizeof(copy))||copy.size<sizeof(copy)||copy.version!=1||
           !copy.available||!copy.ctx||!copy.text_key||!copy.text_key_release)return false;
        *this=copy;return true;
    }
};
static_assert(offsetof(TextApi,text_key)==464&&sizeof(TextApi)==480);
enum class Command {None,Lower,Raise,Move,Hook};
using Invoker=vise::game::NativeInvoker;
struct NativePrompt {
    int id{};
    uint32_t label{};
    Command command{};
    bool valid(Invoker& n)const{return id&&n.call<bool>(U::_UI_PROMPT_IS_VALID,id);}
    bool pressed(Invoker& n)const{
        return valid(n)&&n.call<bool>(U::_UI_PROMPT_IS_PRESSED,id);
    }
    void clear(Invoker& n,TextApi& ui){
        if(valid(n)){
            n.invoke_void(U::_UI_PROMPT_SET_ENABLED,id,false);
            n.invoke_void(U::_UI_PROMPT_SET_VISIBLE,id,false);
            n.invoke_void(U::_UI_PROMPT_DELETE,id);
        }
        if(label&&ui.ctx)ui.text_key_release(ui.ctx,label);
        *this={};
    }
    bool sync(Invoker& n,TextApi& ui,Command next){
        if(command==next&&(!id||valid(n)))return true;
        clear(n,ui);
        if(next==Command::None)return true;
        if(!ui.bind())return false;
        const char* text=next==Command::Lower?"Lower bed":next==Command::Raise?"Raise bed":
            next==Command::Move?"Move bed":"Hook";
        if(ui.text_key(ui.ctx,text,&label)!=VISE_OK||!label){label=0;return false;}
        id=n.call<int>(U::_UI_PROMPT_REGISTER_BEGIN);
        if(!id){clear(n,ui);return false;}
        // VISE's own prompt builder uses types 7 and 17 for a contextual
        // script prompt with no world marker. Let the title draw the glyph.
        bool ok=n.invoke_void(U::_UI_PROMPT_SET_TYPE,id,7)&&n.invoke_void(U::_UI_PROMPT_SET_TYPE,id,17);
        ok=n.try_call<int>(U::_UI_PROMPT_SET_CONTROL_ACTION,id,next==Command::Hook?action::hook:action::arm).has_value()&&ok;
        ok=n.invoke_void(U::UI_PROMPT_SET_TEXT,id,label)&&ok;
        ok=n.invoke_void(U::_UI_PROMPT_SET_STANDARD_MODE,id,0)&&ok;
        ok=n.invoke_void(U::_UI_PROMPT_END_REGISTRATION,id)&&ok;
        ok=n.invoke_void(U::_UI_PROMPT_SET_ENABLED,id,true)&&ok;
        ok=n.invoke_void(U::_UI_PROMPT_SET_VISIBLE,id,true)&&ok;
        if(!ok){clear(n,ui);return false;}
        command=next;return true;
    }
};
struct Prompts {
    TextApi ui{};
    NativePrompt arm{},car{};
    float retry{};
    bool warning{};
    template<class Game>void update(Game& g,ArmHint h,bool offer,float dt){
        if(retry>0.f){
            retry-=dt;
            if(h==ArmHint::None)arm.clear(g.n,ui);
            if(!offer)car.clear(g.n,ui);
            return;
        }
        auto a=h==ArmHint::Lower?Command::Lower:h==ArmHint::Raise?Command::Raise:
               h==ArmHint::Move?Command::Move:Command::None;
        auto c=offer?Command::Hook:Command::None;
        bool ok=arm.sync(g.n,ui,a);
        ok=car.sync(g.n,ui,c)&&ok;
        if(!ok){
            if(!warning)g.log("Native prompts unavailable. Retrying on script tick");
            warning=true;retry=1.f;
        }else if(a!=Command::None||c!=Command::None)warning=false;
    }
    void clear(Invoker& n){arm.clear(n,ui);car.clear(n,ui);}
};
} // namespace rb
