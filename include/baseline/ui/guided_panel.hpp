#pragma once
#include "baseline/diagnostics/guided_capture.hpp"
#include "baseline/diagnostics/files.hpp"
#include "imgui.h"
#include <array>
#include <cstring>

namespace baseline::ui {
class GuidedPanel {
    struct Step {std::array<char,241> text{};int seconds=3;};
    std::filesystem::path root_,saved_path_;
    std::vector<Step> steps_;
    std::vector<diagnostics::Candidate> demo_candidates_;
    char build_[257]{},notes_[2049]{},annotation_[1025]{};
    int interval_=100,annotation_step_=1;
    bool allow_other_=false,demo_probes_=false;
    std::uint64_t saved_id_{},saved_revision_{},attempted_revision_{},prompt_id_{};
    std::size_t prompt_step_=~std::size_t{};
    std::string message_;
    void defaults(){steps_.clear();for(const auto& s:diagnostics::movement_protocol()){Step step;std::strncpy(step.text.data(),s.instruction.c_str(),240);step.seconds=static_cast<int>(s.duration_ms/1000);steps_.push_back(step);}}
public:
    bool visible=false;
    explicit GuidedPanel(std::filesystem::path root):root_(std::move(root)/"guided-captures"){defaults();}
    void save(diagnostics::GuidedCapture& capture,bool retry=false){
        const auto s=capture.status();if(!s.complete||s.revision==saved_revision_||(!retry&&s.revision==attempted_revision_))return;
        attempted_revision_=s.revision;
        try{
            auto document=capture.document();
            if(saved_id_!=s.id){
                std::filesystem::create_directories(root_);
                auto stem="guided-"+std::to_string(document.at("started_unix_ms").get<std::int64_t>());
                auto path=root_/(stem+".json");unsigned suffix=0;
                while(std::filesystem::exists(path))path=root_/(stem+"-"+std::to_string(++suffix)+".json");
                saved_path_=path;
            }
            diagnostics::write_document(saved_path_,document);saved_id_=s.id;saved_revision_=s.revision;message_="Report saved";
        }catch(const std::exception& e){message_=std::string("Report not saved: ")+e.what();}
    }
    void prompt(diagnostics::GuidedCapture& capture){
        const auto s=capture.status();if(!s.running||s.step>=s.step_count)return;
        auto* vp=ImGui::GetMainViewport();
        ImGui::SetNextWindowViewport(vp->ID);
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x+vp->WorkSize.x*.5f,vp->WorkPos.y+16),ImGuiCond_Always,ImVec2(.5f,0));
        ImGui::SetNextWindowSize(ImVec2(std::min(680.f,std::max(200.f,vp->WorkSize.x-24)),0));
        ImGui::SetNextWindowBgAlpha(.97f);
        ImGui::Begin("Guided capture prompt",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoDocking);
        ImGui::Text("STEP %zu / %zu  |  %.1f seconds",s.step+1,s.step_count,s.remaining_step_ms/1000.0);
        ImGui::TextWrapped("%s",s.instruction.c_str());
        ImGui::ProgressBar(static_cast<float>(std::min(s.elapsed_ms,s.total_ms))/static_cast<float>(s.total_ms),ImVec2(-1,8),"");
        if(!s.next.empty())ImGui::TextWrapped("Next: %s",s.next.c_str());
        ImGui::TextDisabled("Manual instructions; input is not monitored");
        ImGui::End();
        if(prompt_id_!=s.id||prompt_step_!=s.step){capture.annotate("prompt_presented",s.instruction,s.step);prompt_id_=s.id;prompt_step_=s.step;}
    }
    bool panel(diagnostics::GuidedCapture& capture,const std::vector<diagnostics::Candidate>&,bool connected,bool demo,const std::string& process,const std::string& module){
        if(!visible)return false;bool started=false;auto s=capture.status();
        if(!demo){ImGui::Begin("Guided capture",&visible);ImGui::TextWrapped("Guided capture is available in the synthetic demo only. Restart with RUN-DEMO.cmd to test timed prompts and reports.");ImGui::End();return false;}
        ImGui::SetNextWindowSize(ImVec2(780,740),ImGuiCond_FirstUseEver);
        ImGui::Begin("Guided capture",&visible);
        ImGui::TextWrapped("Record synthetic fixture diagnostics alongside timed instructions. No keyboard monitoring or input injection. Prompts test the schedule; fixture values do not respond to your actions.");
        if(demo)ImGui::TextWrapped("DEMO: synthetic values animate independently of your actions. Use this to check the capture workflow only.");
        ImGui::BeginDisabled(s.running);
        if(demo&&ImGui::Button("Use demo probes")){
            diagnostics::Candidate c;c.name="Fixture position";c.process=process;c.module=module;c.build="fixture";c.start=0x100;c.offsets={0,0};c.type=diagnostics::ValueType::Vec3F64;
            demo_candidates_={c};c.name="Fixture health";c.offsets={0,24};c.type=diagnostics::ValueType::F32;demo_candidates_.push_back(c);
            std::strcpy(build_,"fixture");demo_probes_=true;
        }
        if(demo)ImGui::Checkbox("Use synthetic fixture probes",&demo_probes_);
        ImGui::InputText("Current build (required)",build_,sizeof(build_));
        ImGui::InputTextMultiline("Session notes",notes_,sizeof(notes_),ImVec2(-1,55));
        ImGui::SliderInt("Requested interval (ms)",&interval_,100,1000);
        ImGui::TextWrapped("Actual sample times are recorded. Two fixed fixture probes, up to 24 steps and 180 seconds. Samples are sequential, not simultaneous.");
        if(ImGui::CollapsingHeader("Instructions and durations")){
            if(ImGui::Button("Reset movement protocol"))defaults();
            for(std::size_t i=0;i<steps_.size();++i){ImGui::PushID(static_cast<int>(i));
                ImGui::SetNextItemWidth(-1);ImGui::InputText("##instruction",steps_[i].text.data(),steps_[i].text.size());
                ImGui::SliderInt("Seconds",&steps_[i].seconds,1,60);ImGui::PopID();}
            if(steps_.size()<24&&ImGui::Button("Add step")){Step step;std::strcpy(step.text.data(),"Stand still");steps_.push_back(step);}
            ImGui::SameLine();if(steps_.size()>1&&ImGui::Button("Remove last step"))steps_.pop_back();
        }
        int duration=0;for(const auto& step:steps_)duration+=step.seconds;ImGui::Text("Schedule: %d seconds",duration);
        const bool unsaved=s.complete&&s.revision!=saved_revision_;
        ImGui::BeginDisabled(!connected||unsaved);
        if(ImGui::Button("Start guided capture"))try{
            diagnostics::GuidePlan plan;plan.build=build_;plan.notes=notes_;plan.source=demo?"synthetic fixture":process+" | "+module;plan.interval_ms=interval_;plan.allow_other_builds=allow_other_;
            if(demo&&demo_probes_)plan.candidates=demo_candidates_;
            else throw std::invalid_argument("Choose Use demo probes first");
            for(const auto& c:plan.candidates)if((!c.process.empty()&&c.process!=process)||(!c.module.empty()&&c.module!=module))throw std::invalid_argument("Candidate process/module differs from connection: "+c.name);
            for(const auto& step:steps_)plan.steps.push_back({step.text.data(),static_cast<std::uint32_t>(step.seconds*1000)});
            capture.start(std::move(plan));started=true;message_="Capture running";
        }catch(const std::exception& e){message_=e.what();}
        ImGui::EndDisabled();ImGui::EndDisabled();
        if(!connected)ImGui::TextWrapped("Connect to the synthetic demo first. Replay cannot be captured here.");
        if(unsaved){ImGui::TextWrapped("Save the previous report before starting another run.");if(ImGui::Button("Retry save"))save(capture,true);}
        if(s.running){ImGui::Text("Step %zu / %zu | %zu samples",std::min(s.step+1,s.step_count),s.step_count,s.samples);
            if(ImGui::Button("Stop and save"))capture.stop("stopped by user");ImGui::SameLine();
            if(ImGui::Button("Mark current step missed / interrupted"))capture.annotate("user_reported_interruption","User marked this step missed or interrupted",s.step);
        }
        if(s.complete){ImGui::Separator();ImGui::Text("%zu samples | %s",s.samples,s.reason.c_str());
            ImGui::SliderInt("Annotation step",&annotation_step_,1,static_cast<int>(s.step_count));
            ImGui::InputText("What happened?",annotation_,sizeof(annotation_));
            if(ImGui::Button("Add note to report")&&annotation_[0]){capture.annotate("user_note",annotation_,static_cast<std::size_t>(annotation_step_-1));annotation_[0]=0;}
        }
        if(saved_id_==s.id&&!saved_path_.empty()){ImGui::TextWrapped("%s",saved_path_.string().c_str());if(ImGui::Button("Copy report path"))ImGui::SetClipboardText(saved_path_.string().c_str());}
        ImGui::TextWrapped("%s",message_.c_str());ImGui::End();return started;
    }
};
}
