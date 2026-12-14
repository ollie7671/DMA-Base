#pragma once
#include "imgui.h"
#include <algorithm>
namespace baseline::ui::goji {
inline ImVec4 accent(bool evolved){return evolved?ImVec4(.98f,.27f,.65f,1):ImVec4(.15f,.77f,1,1);}
inline void theme(bool evolved){
    auto& s=ImGui::GetStyle();s.WindowRounding=10;s.ChildRounding=8;s.FrameRounding=5;s.PopupRounding=6;s.GrabRounding=8;
    s.WindowPadding={18,18};s.FramePadding={10,7};s.ItemSpacing={12,12};s.ScrollbarSize=10;s.WindowBorderSize=1;s.ChildBorderSize=1;
    auto* c=s.Colors;auto a=accent(evolved);
    c[ImGuiCol_Text]={.89f,.93f,.97f,1};c[ImGuiCol_TextDisabled]={.43f,.50f,.58f,1};
    c[ImGuiCol_WindowBg]={.025f,.032f,.045f,1};c[ImGuiCol_ChildBg]={.035f,.044f,.06f,1};c[ImGuiCol_PopupBg]={.05f,.06f,.08f,1};
    c[ImGuiCol_Border]={.10f,.13f,.17f,1};c[ImGuiCol_FrameBg]={.065f,.08f,.105f,1};c[ImGuiCol_FrameBgHovered]={.10f,.15f,.19f,1};c[ImGuiCol_FrameBgActive]={.13f,.19f,.24f,1};
    c[ImGuiCol_Button]={.07f,.10f,.14f,1};c[ImGuiCol_ButtonHovered]={a.x*.3f,a.y*.3f,a.z*.3f,1};c[ImGuiCol_ButtonActive]={a.x*.5f,a.y*.5f,a.z*.5f,1};
    c[ImGuiCol_Header]=c[ImGuiCol_ButtonHovered];c[ImGuiCol_HeaderHovered]=c[ImGuiCol_ButtonActive];c[ImGuiCol_HeaderActive]=c[ImGuiCol_ButtonActive];
    c[ImGuiCol_CheckMark]=a;c[ImGuiCol_SliderGrab]=a;c[ImGuiCol_SliderGrabActive]={1,1,1,1};
    c[ImGuiCol_Separator]=c[ImGuiCol_Border];c[ImGuiCol_TitleBg]=c[ImGuiCol_WindowBg];c[ImGuiCol_TitleBgActive]=c[ImGuiCol_ChildBg];c[ImGuiCol_TabSelected]=c[ImGuiCol_Header];
}
inline bool toggle(const char* label,bool& value){
    ImGui::PushID(label);auto pos=ImGui::GetCursorScreenPos();float h=ImGui::GetFrameHeight(),w=ImGui::GetContentRegionAvail().x;
    ImGui::InvisibleButton("switch",ImVec2(std::max(w,70.f),h));bool changed=ImGui::IsItemClicked();if(changed)value=!value;
    auto* d=ImGui::GetWindowDrawList();d->AddText(ImVec2(pos.x,pos.y+(h-ImGui::GetFontSize())/2),ImGui::GetColorU32(ImGuiCol_Text),label);
    float th=18,tw=34;ImVec2 p(pos.x+w-tw,pos.y+(h-th)/2);
    d->AddRectFilled(p,ImVec2(p.x+tw,p.y+th),ImGui::GetColorU32(value?ImGuiCol_SliderGrab:ImGuiCol_FrameBg),th/2);
    d->AddCircleFilled(ImVec2(p.x+(value?tw-th/2:th/2),p.y+th/2),6,IM_COL32(236,246,255,255));
    if(ImGui::IsItemFocused())d->AddRect(pos,ImVec2(pos.x+w,pos.y+h),ImGui::GetColorU32(ImGuiCol_SliderGrab),4);
    // Keyboard activation uses the same widget and stays local to this application.
    if(ImGui::IsItemFocused()&&(ImGui::IsKeyPressed(ImGuiKey_Space)||ImGui::IsKeyPressed(ImGuiKey_Enter))){value=!value;changed=true;}
    ImGui::PopID();return changed;
}
inline bool slider(const char* name,double& value,double lo,double hi,const char* fmt="%.2f"){
    ImGui::TextUnformatted(name);ImGui::SetNextItemWidth(-1);ImGui::PushID(name);bool r=ImGui::SliderScalar("##value",ImGuiDataType_Double,&value,&lo,&hi,fmt);ImGui::PopID();return r;
}
inline void heading(const char* title,const char* subtitle){ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab),"%s",title);ImGui::TextDisabled("%s",subtitle);ImGui::Separator();}
inline void corners(ImDrawList* d,ImVec2 a,ImVec2 b,ImU32 color,float thickness){
    float x=(b.x-a.x)*.22f,y=(b.y-a.y)*.14f;
    for(int i=0;i<4;++i){ImVec2 p(i&1?b.x:a.x,i&2?b.y:a.y);float sx=i&1?-1.f:1.f,sy=i&2?-1.f:1.f;
        d->AddLine(p,ImVec2(p.x+sx*x,p.y),color,thickness);d->AddLine(p,ImVec2(p.x,p.y+sy*y),color,thickness);}
}
}
