#pragma once
#include "baseline/aim/simulation.hpp"
#include "baseline/aim/presets.hpp"
#include "baseline/ui/settings.hpp"
#include "baseline/ui/goji_theme.hpp"
namespace baseline::ui {
class AimPanel {
    aim::LabConfig cfg_;
    aim::Simulation sim_;
    std::filesystem::path root_;
    char name_[49]="default";
    std::string notice_;
    bool latched_=false,ads_=false,key_down_prev_=false;
public:
    explicit AimPanel(std::filesystem::path root):root_(std::move(root)/"aim-presets"){
        std::filesystem::create_directories(root_);
        if(std::filesystem::exists(root_/"default.json"))try{cfg_=aim::decode(diagnostics::read_document(root_/"default.json",65536));cfg_.aim.enabled=false;}catch(const std::exception& e){notice_=e.what();}
    }
    void suspend(){latched_=false;sim_.suspend();}
    void draw(double frame_ms,bool focused){
        auto before=aim::encode(cfg_);auto& c=cfg_.aim;
        bool wide=ImGui::GetContentRegionAvail().x>850;
        ImGui::BeginChild("aim-controls",ImVec2(wide?360.f:0,wide?0.f:460.f),ImGuiChildFlags_Borders);
        goji::heading("VIRTUAL AIM LAB","Synthetic bones / preview output only");
        goji::toggle("Enable virtual controller",c.enabled);
        int bone=static_cast<int>(c.bone);if(ImGui::Combo("Selected bone",&bone,"Head\0Chest\0Pelvis\0Neck\0Right shoulder\0Left shoulder\0Closest one\0"))c.bone=static_cast<aim::Bone>(bone);
        int priority=static_cast<int>(c.priority);if(ImGui::Combo("Priority",&priority,"Closest to reticle\0Shortest distance\0"))c.priority=static_cast<aim::Priority>(priority);
        ImGui::Combo("Activation",&cfg_.activation,"Hold\0Toggle\0Always (lab)\0");
        ImGui::Text("Local key: %s",aim::vk_name(cfg_.key));
        goji::toggle("Snaplines",cfg_.snaplines);goji::toggle("FOV circle",cfg_.fov_circle);
        goji::toggle("Keep target lock",c.lock_target);goji::toggle("Visibility (fixture flag)",c.require_visible);goji::toggle("Skip friendly",c.skip_friendly);
        goji::slider("Acquisition cone",c.acquire_deg,.1,45,"%.1f deg");c.release_deg=std::max(c.release_deg,c.acquire_deg);c.deadzone_deg=std::min(c.deadzone_deg,c.acquire_deg);
        goji::slider("Release cone",c.release_deg,c.acquire_deg,60,"%.1f deg");
        goji::slider("Dead zone",c.deadzone_deg,0,std::min(2.0,c.acquire_deg),"%.3f deg");
        goji::slider("Maximum range",c.max_distance,1,200,"%.0f units");
        if(ImGui::CollapsingHeader("Response",ImGuiTreeNodeFlags_DefaultOpen)){
            goji::slider("Smoothing X half-life",c.half_life_ms,0,500,"%.0f ms");goji::slider("Smoothing Y half-life",c.half_life_y_ms,0,500,"%.0f ms");goji::slider("Strength",c.strength,0,1);
            goji::slider("Speed X",c.max_speed_deg_s,1,720,"%.0f deg/s");goji::slider("Speed Y",c.max_speed_y_deg_s,1,720,"%.0f deg/s");goji::slider("Angular acceleration limit",c.max_accel_deg_s2,1,10000,"%.0f deg/s2");
            ImGui::SliderInt("Counts / tick",&c.max_counts,1,512);goji::slider("Stale threshold",c.stale_ms,1,1000,"%.0f ms");
        }
        if(ImGui::CollapsingHeader("Sensitivity calibration",ImGuiTreeNodeFlags_DefaultOpen)){
            ImGui::SliderInt("DPI",&c.dpi,100,6400);goji::slider("Hip sensitivity",c.hip_cm360,1,150,"%.1f cm / 360");goji::slider("ADS sensitivity",c.ads_cm360,1,150,"%.1f cm / 360");
            goji::slider("Vertical ratio",c.vertical_ratio,.1,3);goji::toggle("Invert vertical counts",c.invert_y);
            goji::slider("Hip camera FOV",cfg_.hip_fov,30,140,"%.0f deg");goji::slider("ADS camera FOV",cfg_.ads_fov,10,140,"%.0f deg");
        }
        if(ImGui::CollapsingHeader("Aim presets")){
            ImGui::InputText("Name",name_,sizeof(name_));
            auto path=[&]{if(!valid_name(name_))throw std::invalid_argument("Use a valid preset name");return root_/(std::string(name_)+".json");};
            if(ImGui::Button("Save / replace"))try{diagnostics::write_document(path(),aim::encode(cfg_));notice_="Saved aim preset";}catch(const std::exception& e){notice_=e.what();}
            ImGui::SameLine();if(ImGui::Button("Load"))try{cfg_=aim::decode(diagnostics::read_document(path(),65536));suspend();notice_="Loaded aim preset";}catch(const std::exception& e){notice_=e.what();}
            ImGui::TextWrapped("%s",notice_.c_str());
        }
        ImGui::EndChild();if(wide)ImGui::SameLine();
        ImGui::BeginChild("aim-scene",ImVec2(0,0),ImGuiChildFlags_Borders);
        goji::heading("SIMULATION ONLY","No game data, MAKCU or system mouse output");
        ImGui::Checkbox("Moving targets",&sim_.moving);ImGui::SameLine();ImGui::Checkbox("Simulated ADS",&ads_);
        ImGui::Checkbox("Occlude target 1",&sim_.occluded);ImGui::SameLine();ImGui::Checkbox("Missing selected bone",&sim_.missing_bone);
        ImGui::Checkbox("Stale scene",&sim_.stale);ImGui::SameLine();if(ImGui::Button("Reset camera")){sim_.reset();latched_=false;}
        if(before!=aim::encode(cfg_))suspend();
        bool allow=focused&&!ImGui::GetIO().WantTextInput;
        bool key_down=false, key_pressed=false;
#ifdef _WIN32
        {const bool d=(GetAsyncKeyState(cfg_.key)&0x8000)!=0;key_pressed=d&&!key_down_prev_;key_down=d;key_down_prev_=d;}
#endif
        if(!allow)latched_=false;
        if(allow&&cfg_.activation==1&&key_pressed)latched_=!latched_;
        bool active=allow&&(cfg_.activation==2||(cfg_.activation==1?latched_:key_down));
        ImVec2 size=ImGui::GetContentRegionAvail();size.y=std::max(240.f,size.y-140);size.x=std::max(1.f,size.x);
        sim_.camera.width=size.x;sim_.camera.height=size.y;sim_.camera.horizontal_fov=ads_?cfg_.ads_fov:cfg_.hip_fov;
        sim_.advance(frame_ms,c,active,allow,ads_);
        auto p=ImGui::GetCursorScreenPos();auto* d=ImGui::GetWindowDrawList();d->PushClipRect(p,ImVec2(p.x+size.x,p.y+size.y),true);
        d->AddRectFilled(p,ImVec2(p.x+size.x,p.y+size.y),IM_COL32(6,10,16,255),6);
        for(float x=0;x<size.x;x+=40)d->AddLine(ImVec2(p.x+x,p.y),ImVec2(p.x+x,p.y+size.y),IM_COL32(17,27,38,255));
        for(float y=0;y<size.y;y+=40)d->AddLine(ImVec2(p.x,p.y+y),ImVec2(p.x+size.x,p.y+y),IM_COL32(17,27,38,255));
        ImVec2 center(p.x+size.x/2,p.y+size.y/2);auto color=ImGui::GetColorU32(ImGuiCol_SliderGrab);
        if(cfg_.fov_circle)d->AddCircle(center,static_cast<float>(aim::ring_radius(sim_.camera,c.acquire_deg)),color,96,1.2f);
        if(cfg_.fov_circle)d->AddCircle(center,static_cast<float>(aim::ring_radius(sim_.camera,c.release_deg)),IM_COL32(72,86,108,180),96);
        d->AddLine(ImVec2(center.x-7,center.y),ImVec2(center.x+7,center.y),IM_COL32_WHITE);d->AddLine(ImVec2(center.x,center.y-7),ImVec2(center.x,center.y+7),IM_COL32_WHITE);
        for(const auto& t:sim_.scene(c).targets){
            std::array<std::optional<ImVec2>,aim::bone_count> projected;
            for(unsigned b=0;b<aim::bone_count;++b)if(t.bones[b]){auto q=aim::measure(sim_.camera,*t.bones[b]);if(q)projected[b]=ImVec2(p.x+static_cast<float>(q->x),p.y+static_cast<float>(q->y));}
            const std::array<std::array<unsigned,2>,5> edges={{{0,3},{3,1},{1,2},{3,4},{3,5}}};
            for(const auto& edge:edges)if(projected[edge[0]]&&projected[edge[1]])d->AddLine(*projected[edge[0]],*projected[edge[1]],t.friendly?IM_COL32(111,138,150,255):color,2);
            for(unsigned b=0;b<aim::bone_count;++b){if(!t.bones[b])continue;auto q=aim::measure(sim_.camera,*t.bones[b]);if(!q)continue;
                ImVec2 point(p.x+static_cast<float>(q->x),p.y+static_cast<float>(q->y));ImU32 tc=t.friendly?IM_COL32(111,138,150,255):t.visible?color:IM_COL32(110,75,100,255);
                d->AddCircleFilled(point,b==static_cast<unsigned>(sim_.output.bone)?4.f:2.f,tc);
                if(b==0){auto label=std::string(t.friendly?"Friendly ":"Target ")+std::to_string(t.id);d->AddText(ImVec2(point.x+9,point.y-18),tc,label.c_str());}
                if(t.id==sim_.output.target&&b==static_cast<unsigned>(sim_.output.bone)){d->AddCircle(point,8,IM_COL32_WHITE);if(cfg_.snaplines)d->AddLine(center,point,IM_COL32(255,82,173,170));}
            }
        }
        d->PopClipRect();ImGui::Dummy(size);
        ImGui::Text("%s | target %llu | %s",aim::status_name(sim_.output.status),static_cast<unsigned long long>(sim_.output.target),aim::bone_name(sim_.output.bone));
        ImGui::Text("Frame counts: X %+d / Y %+d | %d logical ticks",sim_.frame_dx,sim_.frame_dy,sim_.frame_ticks);
        ImGui::Text("Angular error %.3f deg | camera %.2f / %.2f",sim_.output.error.angle,sim_.camera.yaw,sim_.camera.pitch);
        auto calibration=aim::calibration(c,ads_);ImGui::Text("%.6f deg/count | dropped wall time %.1f ms",calibration.yaw_per_count,sim_.dropped_ms);
        if(ImGui::Button("Copy virtual report")){auto j=aim::encode(cfg_);j["mode"]="synthetic only";j["status"]=aim::status_name(sim_.output.status);j["target"]=sim_.output.target;j["error_deg"]=sim_.output.error.angle;j["frame_counts"]={sim_.frame_dx,sim_.frame_dy};j["ticks"]=sim_.ticks;j["device_output"]=false;ImGui::SetClipboardText(j.dump(2).c_str());}
        ImGui::EndChild();
    }
};
}
