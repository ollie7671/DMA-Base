#pragma once
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
/*
 * GojiWare "Godzilla" theme.
 *
 * Palette and widget proportions are refined from the reference
 * ImguiMenu framework (dark blue-gray surfaces, 16px window rounding,
 * 8px cards, pill switches, accent sliders). The two Godzilla signatures
 * stay: Atomic blue and Evolved pink. Everything here is presentation
 * only: no acquisition or input calls.
 */
namespace baseline::ui::goji {
inline ImVec4 rgb(int r,int g,int b,float a=1.f){return ImVec4(r/255.f,g/255.f,b/255.f,a);}
namespace palette {
inline ImVec4 background(){return rgb(25,25,32);}
inline ImVec4 bar(){return rgb(17,17,22);}
inline ImVec4 child(){return rgb(20,20,27);}
inline ImVec4 rect(){return rgb(28,29,38);}
inline ImVec4 line(){return rgb(54,55,66);}
inline ImVec4 text(){return rgb(255,255,255);}
inline ImVec4 text_inactive(){return rgb(132,132,156);}
inline ImVec4 section_on(){return rgb(77,79,95);}
inline ImVec4 widgets_active(){return rgb(35,35,46);}
inline ImVec4 widgets_inactive(){return rgb(47,47,63);}
inline ImVec4 widgets_background(){return rgb(28,28,39);}
inline ImVec4 red(){return rgb(255,122,124);}
}

inline ImVec4 accent(bool evolved){return evolved?ImVec4(.98f,.27f,.65f,1):ImVec4(.15f,.77f,1,1);}
inline ImVec4 lerp(const ImVec4& a,const ImVec4& b,float t){t=std::clamp(t,0.f,1.f);return ImVec4(a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t);}
inline ImU32 u32(const ImVec4& c){return ImGui::ColorConvertFloat4ToU32(c);}
inline ImU32 with_alpha(const ImVec4& c,float a){return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x,c.y,c.z,c.w*std::clamp(a,0.f,1.f)));}
inline ImVec4 accent_now(){return ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab);}

inline void theme(bool evolved){
    auto& s=ImGui::GetStyle();
    s.WindowRounding=16;s.ChildRounding=8;s.FrameRounding=6;s.PopupRounding=12;s.GrabRounding=100;s.ScrollbarRounding=100;s.TabRounding=6;
    s.WindowPadding={16,16};s.FramePadding={10,6};s.ItemSpacing={10,8};s.ItemInnerSpacing={8,6};
    s.ScrollbarSize=5;s.WindowBorderSize=1;s.ChildBorderSize=1;s.FrameBorderSize=0;s.PopupBorderSize=1;
    auto* c=s.Colors;auto a=accent(evolved);
    c[ImGuiCol_Text]=palette::text();c[ImGuiCol_TextDisabled]=palette::text_inactive();
    c[ImGuiCol_WindowBg]=palette::background();c[ImGuiCol_ChildBg]=palette::child();
    c[ImGuiCol_PopupBg]=palette::background();
    c[ImGuiCol_Border]=palette::rect();c[ImGuiCol_BorderShadow]={0,0,0,0};
    c[ImGuiCol_FrameBg]=palette::widgets_background();c[ImGuiCol_FrameBgHovered]=palette::widgets_active();c[ImGuiCol_FrameBgActive]=palette::section_on();
    c[ImGuiCol_Button]=palette::widgets_background();c[ImGuiCol_ButtonHovered]=palette::widgets_active();c[ImGuiCol_ButtonActive]=palette::section_on();
    c[ImGuiCol_Header]=palette::widgets_active();c[ImGuiCol_HeaderHovered]=palette::section_on();c[ImGuiCol_HeaderActive]=palette::section_on();
    c[ImGuiCol_CheckMark]=a;c[ImGuiCol_SliderGrab]=a;c[ImGuiCol_SliderGrabActive]=ImVec4(1,1,1,1);
    c[ImGuiCol_Separator]=palette::line();c[ImGuiCol_TitleBg]=palette::bar();c[ImGuiCol_TitleBgActive]=palette::bar();c[ImGuiCol_TitleBgCollapsed]=palette::bar();
    c[ImGuiCol_Tab]=palette::widgets_background();c[ImGuiCol_TabHovered]=palette::widgets_active();c[ImGuiCol_TabSelected]=palette::widgets_active();
    c[ImGuiCol_TabSelectedOverline]=a;c[ImGuiCol_TabDimmed]=palette::bar();c[ImGuiCol_TabDimmedSelected]=palette::widgets_background();
    c[ImGuiCol_ScrollbarBg]=ImVec4(0,0,0,0);c[ImGuiCol_ScrollbarGrab]=palette::section_on();c[ImGuiCol_ScrollbarGrabHovered]=a;c[ImGuiCol_ScrollbarGrabActive]=a;
    c[ImGuiCol_ResizeGrip]=palette::widgets_inactive();c[ImGuiCol_ResizeGripHovered]=a;c[ImGuiCol_ResizeGripActive]=a;
    c[ImGuiCol_TableHeaderBg]=palette::widgets_background();c[ImGuiCol_TableBorderStrong]=palette::rect();c[ImGuiCol_TableBorderLight]=palette::widgets_active();
    c[ImGuiCol_TableRowBg]={0,0,0,0};c[ImGuiCol_TableRowBgAlt]=ImVec4(1,1,1,0.02f);
    c[ImGuiCol_TextSelectedBg]=ImVec4(a.x,a.y,a.z,0.30f);c[ImGuiCol_NavCursor]=a;c[ImGuiCol_ModalWindowDimBg]=ImVec4(0,0,0,0.45f);
}

/* Rounded card. Pair every visible card_begin() with card_end(). */
inline bool card_begin(const char* title,ImVec2 size=ImVec2(0,0),ImGuiWindowFlags flags=0){
    if(title&&*title){
        ImGui::PushStyleColor(ImGuiCol_Text,palette::text_inactive());
        ImGui::TextUnformatted(title);
        ImGui::PopStyleColor();
        ImVec2 p=ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(p.x,std::max(0.f,p.y-4.f)));
    }
    ImGui::PushStyleColor(ImGuiCol_ChildBg,palette::child());
    ImGui::PushStyleColor(ImGuiCol_Border,palette::rect());
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,8.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12,10));
    ImGui::PushID(title?title:"card");
    bool open=ImGui::BeginChild("##card",size,ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,flags);
    return open;
}
inline void card_end(){
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

inline bool toggle(const char* label,bool& value){
    ImGui::PushID(label);
    const float h=38.f;
    const float w=std::max(ImGui::GetContentRegionAvail().x,80.f);
    const ImVec2 pos=ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##switch",ImVec2(w,h));
    bool changed=false;
    if(ImGui::IsItemClicked()){value=!value;changed=true;}
    // Keyboard activation uses the same widget and stays local to this application.
    if(ImGui::IsItemFocused()&&(ImGui::IsKeyPressed(ImGuiKey_Space)||ImGui::IsKeyPressed(ImGuiKey_Enter))){value=!value;changed=true;}
    const ImGuiID id=ImGui::GetItemID();
    auto* storage=ImGui::GetStateStorage();
    float t=storage->GetFloat(id,value?1.f:0.f);
    t+=(static_cast<float>(value)-t)*std::min(1.f,ImGui::GetIO().DeltaTime*16.f);
    storage->SetFloat(id,t);
    auto* d=ImGui::GetWindowDrawList();
    const ImVec4 acc=accent_now();
    const ImVec4 text=lerp(palette::text_inactive(),palette::text(),t);
    d->AddText(ImVec2(pos.x,pos.y+(h-ImGui::GetFontSize())*.5f),u32(text),label);
    const float tw=30.f,th=20.f;
    const ImVec2 r0(pos.x+w-tw,pos.y+(h-th)*.5f),r1(r0.x+tw,r0.y+th);
    d->AddRectFilled(r0,r1,u32(palette::widgets_background()),th*.5f);
    if(t>0.001f)d->AddRectFilled(r0,r1,with_alpha(acc,0.12f*t),th*.5f);
    d->AddCircleFilled(ImVec2(r0.x+10.f+t*10.f,r0.y+th*.5f),7.f,u32(lerp(palette::widgets_inactive(),acc,t)));
    if(ImGui::IsItemFocused())d->AddRect(r0,ImVec2(r0.x+tw,r1.y),u32(acc),th*.5f,0,1.5f);
    d->AddLine(ImVec2(pos.x,pos.y+h-1.f),ImVec2(pos.x+w,pos.y+h-1.f),with_alpha(palette::widgets_active(),0.65f),1.f);
    ImGui::PopID();
    return changed;
}

template<class T,class L,class H>
inline bool slider(const char* name,T& value,L lo_in,H hi_in,const char* fmt="%.2f"){
    const double dlo=static_cast<double>(lo_in),dhi=static_cast<double>(hi_in);
    ImGui::PushID(name);
    const float h=38.f;
    const float w=std::max(ImGui::GetContentRegionAvail().x,140.f);
    const float track_w=std::clamp(w*0.36f,110.f,190.f);
    const float track_h=6.f;
    const ImVec2 pos=ImGui::GetCursorScreenPos();
    const ImVec2 track(pos.x+w-track_w-4.f,pos.y+(h-track_h)*.5f);
    ImGui::InvisibleButton("##slider",ImVec2(w,h));
    const bool hovered=ImGui::IsItemHovered();
    const bool held=ImGui::IsItemActive();
    double v=static_cast<double>(value);
    bool changed=false;
    if(held&&dhi>dlo){
        float t=std::clamp((ImGui::GetIO().MousePos.x-(track.x+6.f))/(track_w-12.f),0.f,1.f);
        double next=dlo+t*(dhi-dlo);
        if(next!=v){v=next;changed=true;}
    }else if(ImGui::IsItemFocused()&&dhi>dlo){
        double step=(dhi-dlo)*0.01;
        if(ImGui::IsKeyPressed(ImGuiKey_LeftArrow)){v=std::max(dlo,v-step);changed=true;}
        if(ImGui::IsKeyPressed(ImGuiKey_RightArrow)){v=std::min(dhi,v+step);changed=true;}
    }
    if(changed){v=std::clamp(v,dlo,dhi);value=static_cast<T>(v);}
    const float t=dhi>dlo?static_cast<float>((static_cast<double>(value)-dlo)/(dhi-dlo)):0.f;
    auto* d=ImGui::GetWindowDrawList();
    const ImVec4 acc=accent_now();
    const ImVec4 label=lerp(palette::text_inactive(),palette::text(),hovered||held?0.75f:0.f);
    d->AddText(ImVec2(pos.x,pos.y+(h-ImGui::GetFontSize())*.5f),u32(label),name);
    char buf[64];std::snprintf(buf,sizeof(buf),fmt,static_cast<double>(value));
    const ImVec2 vs=ImGui::CalcTextSize(buf);
    d->AddText(ImVec2(track.x-vs.x-12.f,pos.y+(h-vs.y)*.5f),u32(palette::text()),buf);
    d->AddRectFilled(track,ImVec2(track.x+track_w,track.y+track_h),u32(palette::widgets_background()),track_h*.5f);
    const float knob=track.x+6.f+t*(track_w-12.f);
    d->AddRectFilled(track,ImVec2(std::max(knob,track.x+track_h),track.y+track_h),u32(acc),track_h*.5f);
    d->AddCircleFilled(ImVec2(knob,track.y+track_h*.5f),6.f,IM_COL32(255,255,255,255));
    if(ImGui::IsItemFocused())d->AddCircle(ImVec2(knob,track.y+track_h*.5f),8.f,u32(acc),24,1.5f);
    d->AddLine(ImVec2(pos.x,pos.y+h-1.f),ImVec2(pos.x+w,pos.y+h-1.f),with_alpha(palette::widgets_active(),0.65f),1.f);
    ImGui::PopID();
    return changed;
}

inline bool search_field(const char* hint,char* buffer,std::size_t size,float width){
    ImGui::PushStyleColor(ImGuiCol_FrameBg,palette::widgets_background());
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,palette::widgets_active());
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive,palette::widgets_active());
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,6.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(12,6));
    ImGui::SetNextItemWidth(width);
    bool changed=ImGui::InputTextWithHint("##search",hint,buffer,size);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
    return changed;
}

inline void heading(const char* title,const char* subtitle){
    const float base=ImGui::GetFontSize();
    ImGui::PushFont(nullptr,base+5.f);
    ImGui::TextColored(accent_now(),"%s",title);
    ImGui::PopFont();
    if(subtitle&&*subtitle)ImGui::TextColored(palette::text_inactive(),"%s",subtitle);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
}

enum class Icon { Visuals,Aim,Connection,Settings,Performance,Diagnostics,Misc,Palette };
inline void draw_icon(ImDrawList* d,Icon icon,ImVec2 c,float s,ImU32 col){
    const float t=std::max(1.4f,s*0.11f);
    switch(icon){
    case Icon::Visuals:{ // eye
        ImVec2 pts[11];
        for(int i=0;i<=10;++i){float x=-s+2.f*s*i/10.f;float y=-std::sin(3.14159265f*i/10.f)*s*0.55f;pts[i]=ImVec2(c.x+x,c.y+y);}
        d->AddPolyline(pts,11,col,0,t);
        for(int i=0;i<=10;++i){float x=-s+2.f*s*i/10.f;float y=std::sin(3.14159265f*i/10.f)*s*0.55f;pts[i]=ImVec2(c.x+x,c.y+y);}
        d->AddPolyline(pts,11,col,0,t);
        d->AddCircleFilled(c,s*0.30f,col);
        break;}
    case Icon::Aim: // crosshair
        d->AddCircle(c,s*0.62f,col,24,t);
        d->AddLine(ImVec2(c.x-s,c.y),ImVec2(c.x-s*0.34f,c.y),col,t);
        d->AddLine(ImVec2(c.x+s*0.34f,c.y),ImVec2(c.x+s,c.y),col,t);
        d->AddLine(ImVec2(c.x,c.y-s),ImVec2(c.x,c.y-s*0.34f),col,t);
        d->AddLine(ImVec2(c.x,c.y+s*0.34f),ImVec2(c.x,c.y+s),col,t);
        break;
    case Icon::Connection: // linked nodes
        d->AddCircle(ImVec2(c.x-s*0.32f,c.y),s*0.44f,col,20,t);
        d->AddCircle(ImVec2(c.x+s*0.32f,c.y),s*0.44f,col,20,t);
        d->AddLine(ImVec2(c.x-s*0.2f,c.y),ImVec2(c.x+s*0.2f,c.y),col,t);
        break;
    case Icon::Settings: // gear
        d->AddCircle(c,s*0.34f,col,20,t);
        d->AddCircle(c,s*0.62f,col,24,t);
        for(int i=0;i<8;++i){
            float a=3.14159265f*2.f*i/8.f;
            ImVec2 u(std::cos(a),std::sin(a));
            d->AddLine(ImVec2(c.x+u.x*s*0.62f,c.y+u.y*s*0.62f),ImVec2(c.x+u.x*s*0.94f,c.y+u.y*s*0.94f),col,t);
        }
        break;
    case Icon::Performance: { // pulse
        const ImVec2 pts[]={ImVec2(c.x-s,c.y+s*0.1f),ImVec2(c.x-s*0.5f,c.y+s*0.1f),ImVec2(c.x-s*0.25f,c.y-s*0.5f),ImVec2(c.x+s*0.05f,c.y+s*0.7f),ImVec2(c.x+s*0.35f,c.y-s*0.15f),ImVec2(c.x+s*0.6f,c.y+s*0.1f),ImVec2(c.x+s,c.y+s*0.1f)};
        d->AddPolyline(pts,7,col,0,t);break;}
    case Icon::Diagnostics: // bug
        d->AddCircleFilled(ImVec2(c.x,c.y-s*0.1f),s*0.42f,col);
        d->AddCircleFilled(ImVec2(c.x,c.y+s*0.55f),s*0.48f,col);
        for(int i=-1;i<=1;++i){
            d->AddLine(ImVec2(c.x-s*0.55f,c.y+s*0.1f*i),ImVec2(c.x-s,c.y+s*0.3f*i-s*0.15f),col,t);
            d->AddLine(ImVec2(c.x+s*0.55f,c.y+s*0.1f*i),ImVec2(c.x+s,c.y+s*0.3f*i-s*0.15f),col,t);
        }
        d->AddLine(ImVec2(c.x,c.y-s*0.6f),ImVec2(c.x,c.y-s),col,t);
        break;
    case Icon::Misc: // sliders
        for(int i=0;i<3;++i){
            float y=c.y-s*0.55f+i*s*0.55f;
            d->AddLine(ImVec2(c.x-s,y),ImVec2(c.x+s,y),col,t);
            float kx=c.x+(i==0?-s*0.35f:i==1?s*0.4f:-s*0.1f);
            d->AddCircleFilled(ImVec2(kx,y),s*0.26f,col);
        }
        break;
    case Icon::Palette: // crest / theme
        d->AddQuadFilled(ImVec2(c.x,c.y-s),ImVec2(c.x+s*0.8f,c.y),ImVec2(c.x,c.y+s),ImVec2(c.x-s*0.8f,c.y),col);
        d->AddQuadFilled(ImVec2(c.x,c.y-s*0.45f),ImVec2(c.x+s*0.34f,c.y),ImVec2(c.x,c.y+s*0.45f),ImVec2(c.x-s*0.34f,c.y),u32(palette::background()));
        break;
    }
}

inline bool section_button(Icon icon,const char* label,bool active,const char* tooltip=nullptr){
    const ImVec2 size(35,35);
    const ImVec2 pos=ImGui::GetCursorScreenPos();
    ImGui::PushID(label);
    bool pressed=ImGui::InvisibleButton("##section",size);
    ImGui::PopID();
    const bool hovered=ImGui::IsItemHovered();
    const ImGuiID id=ImGui::GetItemID();
    auto* storage=ImGui::GetStateStorage();
    float t=storage->GetFloat(id,active?1.f:0.f);
    t+=(static_cast<float>(active)-t)*std::min(1.f,ImGui::GetIO().DeltaTime*14.f);
    storage->SetFloat(id,t);
    auto* d=ImGui::GetWindowDrawList();
    const ImVec4 acc=accent_now();
    if(t>0.01f||hovered)d->AddRectFilled(pos,ImVec2(pos.x+size.x,pos.y+size.y),with_alpha(palette::section_on(),t*0.34f+(hovered&&!active?0.18f:0.f)),6.f);
    ImVec4 col=lerp(palette::text_inactive(),palette::text(),t);
    if(hovered&&!active)col=lerp(col,palette::text(),0.55f);
    draw_icon(d,icon,ImVec2(pos.x+size.x*.5f,pos.y+size.y*.5f),14.f,u32(col));
    if(t>0.02f)d->AddRectFilled(ImVec2(pos.x-11.f,pos.y+8.f),ImVec2(pos.x-8.f,pos.y+size.y-8.f),with_alpha(acc,t),2.f);
    if(hovered&&tooltip)ImGui::SetTooltip("%s",tooltip);
    return pressed;
}

inline void corners(ImDrawList* d,ImVec2 a,ImVec2 b,ImU32 color,float thickness){
    float x=(b.x-a.x)*.22f,y=(b.y-a.y)*.14f;
    for(int i=0;i<4;++i){ImVec2 p(i&1?b.x:a.x,i&2?b.y:a.y);float sx=i&1?-1.f:1.f,sy=i&2?-1.f:1.f;
        d->AddLine(p,ImVec2(p.x+sx*x,p.y),color,thickness);d->AddLine(p,ImVec2(p.x,p.y+sy*y),color,thickness);}
}
}
