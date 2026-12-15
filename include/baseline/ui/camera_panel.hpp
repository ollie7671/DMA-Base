#pragma once
#include "baseline/diagnostics/camera_alignment.hpp"
#include "imgui.h"

namespace baseline::ui {
class CameraPanel {
    using Clock=std::chrono::steady_clock;
    diagnostics::Candidate source_;
    char root_[19]="0x36AE5348",chain_[160]="0x10 0x8 0x10";
    std::shared_ptr<const diagnostics::Inspection> sample_;
    std::optional<diagnostics::CameraPair> pair_;
    std::optional<Vec3> anchor_;
    std::uint64_t request_{},session_{};
    Clock::time_point due_{};
    bool streaming_{};
    float distance_=10;
    double manual_[3]{};
    std::string message_="Stopped",anchor_kind_;
    bool fresh()const{return streaming_&&sample_&&pair_&&diagnostics::camera_fresh(*sample_,Clock::now());}
    void clear(){sample_.reset();pair_.reset();anchor_.reset();request_=session_=0;anchor_kind_.clear();}
    void stop(diagnostics::InspectionChannel& channel){streaming_=false;channel.reset();clear();message_="Stopped; marker cleared";}
public:
    bool visible=false;
    CameraPanel(const std::string& process,const std::string& module){
        source_.name="Camera alignment pair";source_.process=process;source_.module=module;
        source_.build=process=="Marathon.exe"?"249529 (user supplied; verify installed build)":"unverified";
        source_.type=diagnostics::ValueType::CameraPairF32;
        if(process!="Marathon.exe"){root_[0]='0';root_[1]=0;chain_[0]=0;}
    }
    void tick(diagnostics::InspectionChannel& channel,bool connected){
        if(!connected){if(streaming_||sample_)stop(channel);return;}
        if(!streaming_)return;
        auto latest=channel.latest();
        if(latest&&(latest->session!=session_||latest->request!=request_)){
            if(latest->session!=session_){anchor_.reset();anchor_kind_.clear();}
            request_=latest->request;session_=latest->session;sample_=latest;
            try{pair_=diagnostics::camera_pair(*latest);message_="Pair received; screen alignment remains unverified";}
            catch(const std::exception& e){pair_.reset();anchor_.reset();message_=latest->error.empty()?e.what():latest->error;}
        }
        const auto now=Clock::now();
        if(now>=due_&&!channel.busy()){channel.submit(source_);due_=now+std::chrono::milliseconds(33);}
    }
    void panel(diagnostics::InspectionChannel& channel,bool connected){
        if(!visible)return;
        ImGui::SetNextWindowSize(ImVec2(720,660),ImGuiCond_FirstUseEver);
        if(!ImGui::Begin("Camera alignment diagnostic",&visible)){ImGui::End();return;}
        ImGui::TextWrapped("Candidate camera only. One 128-byte read contains view then projection; the game may update during a read. No entity data is used.");
        ImGui::TextWrapped("Convention: row-vector world * view * projection, camera -Z forward, depth 0..1. This convention is under test.");
        ImGui::Text("Process / module: %s / %s",source_.process.c_str(),source_.module.c_str());
        ImGui::TextWrapped("Preset build: %s",source_.build.c_str());
        ImGui::BeginDisabled(streaming_);
        ImGui::InputText("Root RVA",root_,sizeof(root_));ImGui::InputText("Pointer offsets",chain_,sizeof(chain_));
        ImGui::EndDisabled();
        ImGui::TextWrapped("The Marathon 249529 preset is suspected. Preserve the saved inspector candidates; this panel does not overwrite them.");
        ImGui::BeginDisabled(!connected);
        if(ImGui::Button(streaming_?"Stop camera check":"Start camera check")){
            if(streaming_)stop(channel);
            else try{source_.start=diagnostics::hex_address(root_);source_.offsets=diagnostics::parse_offsets(chain_);diagnostics::validate(source_);channel.reset();clear();streaming_=true;due_={};message_="Waiting for camera pair";}
            catch(const std::exception& e){message_=e.what();}
        }
        ImGui::EndDisabled();
        if(!connected)ImGui::TextWrapped("Connect in live inspection mode first. Camera check is unavailable during demo or replay.");
        ImGui::TextWrapped("%s",message_.c_str());
        if(sample_){
            ImGui::Text("Bytes: %u / %u | read %.3f ms | age %.1f ms",sample_->received,sample_->requested,sample_->elapsed_ms,std::chrono::duration<double,std::milli>(Clock::now()-sample_->sampled_at).count());
            ImGui::Text("Resolved: %s",diagnostics::hex(sample_->resolved).c_str());
        }
        if(streaming_&&!fresh())ImGui::TextColored(ImVec4(1,.5f,.2f,1),"Waiting, stale, or invalid: marker hidden");
        if(pair_)ImGui::Text("Camera origin: %.5f, %.5f, %.5f",pair_->origin.x,pair_->origin.y,pair_->origin.z);
        ImGui::Separator();
        ImGui::SliderFloat("Ray depth (game units)",&distance_,.1f,1000.f,"%.1f",ImGuiSliderFlags_Logarithmic);
        ImGui::TextWrapped("Rotation test: aim at a distinct stationary landmark and pin the ray marker. Turn gently without walking. Chosen depth is arbitrary, so walking cannot validate landmark depth.");
        ImGui::BeginDisabled(!fresh());
        if(ImGui::Button("Pin ray marker")){anchor_=diagnostics::ray_anchor(*pair_,distance_);anchor_kind_="ray at chosen depth; not measured landmark position";}
        ImGui::SameLine();
        if(ImGui::Button("Pin camera origin")){anchor_=pair_->origin;anchor_kind_="previous camera origin";}
        ImGui::EndDisabled();
        ImGui::TextWrapped("Origin test: pin at a recognizable position, step back, then look toward the old camera position at eye height. The point is not on the floor and starts behind the near plane.");
        ImGui::InputScalarN("Known world point",ImGuiDataType_Double,manual_,3);
        ImGui::BeginDisabled(!fresh()||!finite({manual_[0],manual_[1],manual_[2]}));
        if(ImGui::Button("Use known world point")){anchor_=Vec3{manual_[0],manual_[1],manual_[2]};anchor_kind_="user supplied world point";}
        ImGui::EndDisabled();
        ImGui::SameLine();if(ImGui::Button("Clear marker")){anchor_.reset();anchor_kind_.clear();}
        if(anchor_)ImGui::TextWrapped("Pinned %s: %.5f, %.5f, %.5f",anchor_kind_.c_str(),anchor_->x,anchor_->y,anchor_->z);
        ImGui::TextWrapped("Use the matching game resolution on your fuser display. F11 fullscreen, then Insert hides the menu and shows the marker. These keys require GojiWare focus. Insert returns here. Clear/re-pin after scene transitions.");
        if(ImGui::Button("Copy camera report")){
            diagnostics::Json report={{"build","GojiWare 0.5.6"},{"diagnostic","camera-alignment"},{"convention","row-vector view then projection; -Z forward; depth 0..1"},{"atomic_snapshot",false},{"fresh",fresh()},{"status",message_},{"anchor_kind",anchor_kind_}};
            if(sample_)report["sample"]=diagnostics::encode(*sample_);
            if(pair_){report["view"]=pair_->view;report["projection"]=pair_->projection;report["origin"]={pair_->origin.x,pair_->origin.y,pair_->origin.z};}
            if(anchor_)report["anchor"]={anchor_->x,anchor_->y,anchor_->z};
            auto* vp=ImGui::GetMainViewport();report["viewport"]={vp->Size.x,vp->Size.y};
            if(fresh()&&anchor_)if(auto p=diagnostics::project_anchor(*pair_,*anchor_,vp->Size.x,vp->Size.y))report["screen_point"]={p->x,p->y};
            ImGui::SetClipboardText(report.dump(2).c_str());
        }
        ImGui::End();
    }
    void overlay(ImGuiViewport* vp){
        if(!streaming_)return;
        auto* draw=ImGui::GetForegroundDrawList(vp);
        const bool ready=fresh();
        draw->AddText(ImVec2(vp->Pos.x+12,vp->Pos.y+36),IM_COL32(255,200,80,255),ready?"CAMERA CHECK - diagnostic marker":"CAMERA CHECK - stale/invalid; marker hidden");
        if(!ready||!anchor_)return;
        if(auto p=diagnostics::project_anchor(*pair_,*anchor_,vp->Size.x,vp->Size.y)){
            ImVec2 pos(vp->Pos.x+static_cast<float>(p->x),vp->Pos.y+static_cast<float>(p->y));
            const auto cyan=IM_COL32(35,210,255,255);
            draw->AddCircle(pos,9,cyan,24,2);draw->AddLine(ImVec2(pos.x-14,pos.y),ImVec2(pos.x+14,pos.y),cyan,2);draw->AddLine(ImVec2(pos.x,pos.y-14),ImVec2(pos.x,pos.y+14),cyan,2);
            draw->AddText(ImVec2(pos.x+17,pos.y+10),cyan,"PINNED TEST POINT");
        }else draw->AddText(ImVec2(vp->Pos.x+12,vp->Pos.y+60),IM_COL32(255,200,80,255),"Pinned point outside view / clip range");
    }
};
}
