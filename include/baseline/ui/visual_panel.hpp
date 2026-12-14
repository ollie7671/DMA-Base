#pragma once
#include "baseline/visuals/settings.hpp"
#include "baseline/ui/goji_theme.hpp"
#include "baseline/ui/settings.hpp"
namespace baseline::ui {
class VisualPanel {
    visuals::Settings cfg_;
    std::filesystem::path root_;
    char preset_[49]="default";
    std::string notice_;
    int tab_=0;
    double time_{};
    float relay_x_{},relay_y_{};
    static ImU32 rarity(visuals::Rarity r){constexpr ImU32 colors[]={IM_COL32(180,190,200,255),IM_COL32(90,220,155,255),IM_COL32(55,175,255,255),IM_COL32(224,95,255,255),IM_COL32(255,190,70,255)};auto i=static_cast<unsigned>(r);return colors[i<5?i:0];}
    static ImU32 color(const std::array<float,4>& c){return ImGui::ColorConvertFloat4ToU32({c[0],c[1],c[2],c[3]});}
    void actor_controls(visuals::ActorStyle& s,bool player){
        goji::toggle("ESP toggle",s.enabled);goji::toggle("Box",s.box);
        int box=s.corner?1:0;if(ImGui::Combo("Box type",&box,"Full\0Corner\0"))s.corner=box==1;
        ImGui::SliderFloat("Box thickness",&s.box_thickness,1,5,"%.1f px");
        ImGui::BeginDisabled();bool pending=false;goji::toggle("Visible (coming soon)",pending);ImGui::EndDisabled();
        if(player){goji::toggle("Shell icons",s.shell_icons);goji::toggle("Shell names",s.shell_names);}
        goji::toggle("Name",s.name);goji::toggle("Distance",s.distance);goji::toggle("Health",s.health);goji::toggle("Shield",s.shield);goji::toggle("Skeleton",s.skeleton);
        ImGui::SliderFloat("Skeleton thickness",&s.skeleton_thickness,1,5,"%.1f px");
        if(player)goji::toggle("Backpack rarity",s.backpack);
        ImGui::ColorEdit4("ESP color",s.color.data(),ImGuiColorEditFlags_NoInputs);
        if(ImGui::Button("Use theme color")){auto a=ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab);s.color={a.x,a.y,a.z,1};}
    }
    void paint(const visuals::Frame& f,ImVec2 p,ImVec2 size){
        auto* d=ImGui::GetWindowDrawList();d->PushClipRect(p,ImVec2(p.x+size.x,p.y+size.y),true);
        d->AddRectFilled(p,ImVec2(p.x+size.x,p.y+size.y),IM_COL32(5,9,15,255),6);
        auto point=[&](visuals::Vec3 v)->std::optional<ImVec2>{auto m=aim::measure(f.camera,v);if(!m)return {};return ImVec2(p.x+static_cast<float>(m->x),p.y+static_cast<float>(m->y));};
        if(tab_<2)for(const auto& a:f.actors){
            if(static_cast<int>(a.kind)!=tab_)continue;const auto& s=a.kind==visuals::Kind::Player?cfg_.players:cfg_.ai;if(!s.enabled)continue;
            auto head=point(a.head),feet=point(a.feet);if(!head||!feet)continue;
            float h=std::abs(feet->y-head->y);if(h<2)continue;ImVec2 tl(head->x-h*.28f,head->y-4),br(head->x+h*.28f,feet->y+3);auto c=color(s.color);
            if(s.box){if(s.corner)goji::corners(d,tl,br,c,s.box_thickness);else d->AddRect(tl,br,c,0,0,s.box_thickness);}
            if(s.skeleton)for(const auto& segment:a.skeleton){auto start=point(segment.a),end=point(segment.b);if(start&&end)d->AddLine(*start,*end,c,s.skeleton_thickness);}
            if(s.name)d->AddText(ImVec2(tl.x,tl.y-22),IM_COL32_WHITE,a.name.c_str());
            float below=br.y+6;
            auto text=[&](const std::string& t,ImU32 col){d->AddText(ImVec2(tl.x,below),col,t.c_str());below+=ImGui::GetFontSize()+3;};
            if(s.distance&&a.distance)text(std::to_string(static_cast<int>(*a.distance))+" units",IM_COL32(187,202,219,255));
            if(s.health&&a.health){float value=static_cast<float>(std::clamp(*a.health/100.0,0.0,1.0));d->AddRectFilled({tl.x-7,tl.y},{tl.x-3,br.y},IM_COL32(31,40,52,255));d->AddRectFilled({tl.x-7,br.y-(br.y-tl.y)*value},{tl.x-3,br.y},IM_COL32(85,235,160,255));text(std::to_string(static_cast<int>(*a.health))+" HP",IM_COL32(85,235,160,255));}
            if(s.shield&&a.shield){float value=static_cast<float>(std::clamp(*a.shield/100.0,0.0,1.0));d->AddRectFilled({tl.x-13,tl.y},{tl.x-9,br.y},IM_COL32(31,40,52,255));d->AddRectFilled({tl.x-13,br.y-(br.y-tl.y)*value},{tl.x-9,br.y},IM_COL32(70,170,255,255));text(std::to_string(static_cast<int>(*a.shield))+" shield",IM_COL32(70,170,255,255));}
            if(s.shell_names&&a.shell_name)text(*a.shell_name,c);
            if(s.shell_icons&&a.shell_icon){ImVec2 icon(br.x+8,tl.y);d->AddRectFilled(icon,{icon.x+24,icon.y+24},c,4);d->AddText({icon.x+6,icon.y+2},IM_COL32(5,9,15,255),a.shell_icon->c_str());}
            if(s.backpack&&a.backpack)text(std::string("Backpack: ")+visuals::rarity_name(*a.backpack),rarity(*a.backpack));
        }
        if(tab_==2){
            for(const auto& item:f.loot)if(visuals::accepts(item,cfg_)){auto q=point(item.position);if(!q)continue;auto c=rarity(item.rarity);d->AddCircleFilled(*q,4,c);std::string label=item.name+" / "+visuals::rarity_name(item.rarity);d->AddText({q->x+8,q->y},c,label.c_str());}
            if(cfg_.radar&&f.radar_origin){
                float r=std::min(95.f,std::min(size.x,size.y)*.26f);ImVec2 center(p.x+size.x-r-18,p.y+r+32);
                d->AddCircleFilled(center,r,IM_COL32(12,24,34,245));d->AddCircle(center,r,ImGui::GetColorU32(ImGuiCol_SliderGrab),64);d->AddLine({center.x-r,center.y},{center.x+r,center.y},IM_COL32(40,65,80,255));d->AddLine({center.x,center.y-r},{center.x,center.y+r},IM_COL32(40,65,80,255));
                for(const auto& a:f.actors){double x=a.feet.x-f.radar_origin->x,z=a.feet.z-f.radar_origin->z;if(std::hypot(x,z)>cfg_.radar_range)continue;d->AddCircleFilled({center.x+static_cast<float>(x/cfg_.radar_range)*r,center.y-static_cast<float>(z/cfg_.radar_range)*r},4,a.kind==visuals::Kind::Player?IM_COL32(38,196,255,255):IM_COL32(250,69,166,255));}
                d->AddCircleFilled(center,3,IM_COL32_WHITE);d->AddText({center.x-r,center.y-r-24},IM_COL32_WHITE,"RADAR / fixed axes");
            }
        }
        d->PopClipRect();ImGui::Dummy(size);
    }
public:
    explicit VisualPanel(std::filesystem::path root):root_(std::move(root)/"feature-presets"){
        std::filesystem::create_directories(root_);if(std::filesystem::exists(root_/"default.json"))try{cfg_=visuals::decode(diagnostics::read_document(root_/"default.json",65536));cfg_.virtual_passthrough=false;}catch(const std::exception& e){notice_=e.what();}
    }
    // true requests the legacy adapter snapshot view; false means fixture view was drawn.
    bool draw(double elapsed){
        goji::heading("VISUALS","Players / AI / world");
        if(ImGui::BeginTabBar("visual-tabs")){
            const char* tabs[]={"Players","AI","World","Adapter snapshot"};
            for(int i=0;i<4;++i)if(ImGui::BeginTabItem(tabs[i])){tab_=i;ImGui::EndTabItem();}ImGui::EndTabBar();
        }
        if(tab_==3)return true;
        ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab),"SYNTHETIC FEATURE LAB");
        ImGui::TextWrapped("Mock data. Live adapters must supply shell, shield, skeleton, rarity and world fields.");
        bool wide=ImGui::GetContentRegionAvail().x>700;
        ImGui::BeginChild("feature-controls",{wide?330.f:0,wide?0.f:450.f},ImGuiChildFlags_Borders);
        if(tab_<2)actor_controls(tab_==0?cfg_.players:cfg_.ai,tab_==0);
        else{
            goji::toggle("Loot",cfg_.loot);ImGui::Combo("Minimum rarity",&cfg_.min_rarity,"Common\0Uncommon\0Rare\0Epic\0Legendary\0");ImGui::Combo("Loot type",&cfg_.loot_type,"All\0Weapon\0Armor\0Medical\0Material\0");
            goji::toggle("Server list",cfg_.servers);goji::toggle("Radar",cfg_.radar);goji::slider("Radar range",cfg_.radar_range,5,100,"%.0f units");
            ImGui::TextWrapped("Server rows are fixtures. No network server discovery is performed.");
        }
        ImGui::Separator();ImGui::TextDisabled("FEATURE PRESET");ImGui::InputText("Name",preset_,sizeof(preset_));
        auto path=[&]{if(!valid_name(preset_))throw std::invalid_argument("Invalid preset name");return root_/(std::string(preset_)+".json");};
        if(ImGui::Button("Save / replace"))try{diagnostics::write_document(path(),visuals::encode(cfg_));notice_="Saved feature preset";}catch(const std::exception& e){notice_=e.what();}
        ImGui::SameLine();if(ImGui::Button("Load"))try{cfg_=visuals::decode(diagnostics::read_document(path(),65536));notice_="Loaded feature preset";}catch(const std::exception& e){notice_=e.what();}
        ImGui::TextWrapped("%s",notice_.c_str());ImGui::EndChild();if(wide)ImGui::SameLine();
        ImGui::BeginChild("feature-preview",{0,0},ImGuiChildFlags_Borders);ImGui::TextUnformatted(tab_==2?"WORLD PREVIEW":"ENTITY PREVIEW");
        ImVec2 size=ImGui::GetContentRegionAvail();size.x=std::max(1.f,size.x);size.y=std::max(300.f,size.y-(tab_==2&&cfg_.servers?150.f:0.f));
        if(std::isfinite(elapsed))time_+=std::clamp(elapsed,0.0,50.0)/1000.0;
        auto f=visuals::fixture(time_,size.x,size.y);paint(f,ImGui::GetCursorScreenPos(),size);
        if(tab_==2&&cfg_.servers){ImGui::TextDisabled("MOCK SERVER LIST");if(ImGui::BeginTable("servers",4,ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg)){for(const char* h:{"Name","Region","Players","Ping"})ImGui::TableSetupColumn(h);ImGui::TableHeadersRow();for(const auto& server:f.servers){ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted(server.name.c_str());ImGui::TableNextColumn();ImGui::TextUnformatted(server.region.c_str());ImGui::TableNextColumn();ImGui::Text("%u / %u",server.population,server.capacity);ImGui::TableNextColumn();ImGui::Text("%u ms",server.ping_ms);}ImGui::EndTable();}}
        ImGui::EndChild();return false;
    }
    void misc(bool focused){
        goji::heading("INPUT PASSTHROUGH","Virtual report relay / no device connection");
        goji::toggle("Enable virtual passthrough",cfg_.virtual_passthrough);
        ImGui::TextWrapped("Use arrow keys while this page is focused. Counts pass through the virtual relay and move only the dot below. A physical source/MAKCU route is not connected.");
        visuals::InputReport input;bool allow=focused&&!ImGui::GetIO().WantTextInput;
        if(allow){if(ImGui::IsKeyDown(ImGuiKey_RightArrow))input.dx+=3;if(ImGui::IsKeyDown(ImGuiKey_LeftArrow))input.dx-=3;if(ImGui::IsKeyDown(ImGuiKey_DownArrow))input.dy+=3;if(ImGui::IsKeyDown(ImGuiKey_UpArrow))input.dy-=3;}
        auto output=visuals::virtual_relay(input,cfg_.virtual_passthrough,allow);relay_x_=std::clamp(relay_x_+static_cast<float>(output.dx),-150.f,150.f);relay_y_=std::clamp(relay_y_+static_cast<float>(output.dy),-100.f,100.f);
        ImGui::Text("Input %+d / %+d -> virtual output %+d / %+d",input.dx,input.dy,output.dx,output.dy);
        auto p=ImGui::GetCursorScreenPos();auto* d=ImGui::GetWindowDrawList();d->AddRectFilled(p,{p.x+340,p.y+240},IM_COL32(5,9,15,255),6);d->AddCircleFilled({p.x+170+relay_x_,p.y+120+relay_y_},6,ImGui::GetColorU32(ImGuiCol_SliderGrab));ImGui::Dummy({340,240});
        if(ImGui::Button("Reset virtual pointer"))relay_x_=relay_y_=0;
    }
};
}
