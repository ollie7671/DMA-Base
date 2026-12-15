#pragma once
#include "baseline/diagnostics/recording.hpp"
#include "baseline/ui/settings.hpp"
#include "imgui.h"
#include <cstring>
namespace baseline::ui {
namespace diag=baseline::diagnostics;
struct DiagnosticWorkspace {
    std::filesystem::path root;
    std::vector<diag::Candidate> candidates;
    char name[65]="Demo position",address[19]="0x100",offsets[160]="0 0";
    char process[257]{},module[257]{},build[257]{},source[513]{},notes[4097]{},evidence[4097]{};
    bool relative=true,watch=false,visible=false,capture_active=false,replay_visible=false;
    int type=6,state=0;
    char capture_name[49]="capture";
    std::string message;
    diag::Recording capture;
    std::optional<diag::Replay> replay;
    std::vector<std::string> recordings;
    std::string selected_recording;
    float speed=1;
    std::chrono::steady_clock::time_point capture_start{},last_capture{},last_watch{};
    std::uint64_t last_inspection{},last_inspection_session{};
    template<std::size_t N> static void copy(char(&out)[N],const std::string& s){auto n=std::min(N-1,s.size());std::memcpy(out,s.data(),n);out[n]=0;}
    DiagnosticWorkspace(std::filesystem::path directory,const std::string& p,const std::string& m,const std::string& b):root(std::move(directory)){
        std::filesystem::create_directories(root/"recordings");copy(process,p);copy(module,m);copy(build,b);
        try{if(std::filesystem::exists(root/"candidates.json"))candidates=diag::load_candidates(root/"candidates.json");refresh();}catch(const std::exception& e){message=e.what();}
    }
    void refresh(){recordings.clear();for(const auto& e:std::filesystem::directory_iterator(root/"recordings"))if(e.is_regular_file()&&e.path().extension()==".json"&&valid_name(e.path().stem().string()))recordings.push_back(e.path().stem().string());std::sort(recordings.begin(),recordings.end());}
    diag::Candidate edited()const{
        diag::Candidate c;c.name=name;c.process=process;c.module=module;c.build=build;c.source=source;c.notes=notes;c.evidence=evidence;c.module_relative=relative;c.start=diag::hex_address(address);c.offsets=diag::parse_offsets(offsets);c.type=static_cast<diag::ValueType>(type);c.state=state==1?"validated":state==2?"rejected":"suspected";diag::validate(c);return c;
    }
    void edit(const diag::Candidate& c){copy(name,c.name);copy(process,c.process);copy(module,c.module);copy(build,c.build);copy(source,c.source);copy(notes,c.notes);copy(evidence,c.evidence);relative=c.module_relative;copy(address,diag::hex(c.start));std::string chain;for(auto offset:c.offsets){if(!chain.empty())chain+=' ';chain+=diag::hex(offset);}copy(offsets,chain);type=static_cast<int>(c.type);state=c.state=="validated"?1:c.state=="rejected"?2:0;watch=false;}
    void collect(const std::shared_ptr<const Snapshot>& s,const std::shared_ptr<const diag::Inspection>& inspected){
        if(!capture_active)return;
        auto now=std::chrono::steady_clock::now();
        try{
            if(s&&now-last_capture>=std::chrono::milliseconds(100)){
                auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(now-capture_start).count();auto age=std::max<std::int64_t>(0,std::chrono::duration_cast<std::chrono::milliseconds>(now-s->captured).count());
                if(!capture.append(*s,static_cast<std::uint64_t>(elapsed),static_cast<std::uint64_t>(age))){capture_active=false;message="Capture limit reached; save the recording.";}last_capture=now;
            }
            if(inspected&&(inspected->request!=last_inspection||inspected->session!=last_inspection_session)){
                if(!capture.append(*inspected)){capture_active=false;message="Inspection capture limit reached; save the recording.";}
                last_inspection=inspected->request;last_inspection_session=inspected->session;
            }
        }catch(const std::exception& e){capture_active=false;message=e.what();}
    }
    void inspector(diag::InspectionChannel& channel,bool connected){
        if(!visible)return;
        ImGui::SetNextWindowSize(ImVec2(700,740),ImGuiCond_FirstUseEver);
        ImGui::Begin("Memory inspection and candidates",&visible);
        ImGui::TextWrapped("Read-only, little-endian x64 values. Requests run on the acquisition worker. Addresses and offsets are hexadecimal.");
        if(ImGui::BeginCombo("Saved candidate",name)){
            for(const auto& c:candidates)if(ImGui::Selectable(c.name.c_str(),c.name==name))edit(c);
            ImGui::EndCombo();
        }
        ImGui::InputText("Name",name,sizeof(name));ImGui::InputText("Process",process,sizeof(process));ImGui::InputText("Module",module,sizeof(module));
        ImGui::InputText("Build (user supplied)",build,sizeof(build));ImGui::InputText("Source / dump hash",source,sizeof(source));
        ImGui::Checkbox("Module-relative start",&relative);ImGui::InputText(relative?"Start RVA (hex)":"Absolute start (hex)",address,sizeof(address));
        ImGui::InputText("Pointer offsets (hex, spaces)",offsets,sizeof(offsets));
        ImGui::TextWrapped("Each offset: read a pointer at the current address, then add the offset. Empty offsets read the start directly. Maximum eight hops.");
        const char* types[]={"u32","i32","u64","f32","f64","vec3f32","vec3f64","pointer","mat4f32","camera_pair_f32"};ImGui::Combo("Interpret as",&type,types,IM_ARRAYSIZE(types));
        const char* states[]={"Suspected","User marked validated","Rejected"};ImGui::Combo("Evidence status",&state,states,3);
        ImGui::InputTextMultiline("Notes",notes,sizeof(notes),ImVec2(-1,65));ImGui::InputTextMultiline("Validation evidence",evidence,sizeof(evidence),ImVec2(-1,65));
        if(ImGui::Button("Save / replace candidate"))try{
            auto c=edited();auto next=candidates;auto found=std::find_if(next.begin(),next.end(),[&](const auto& v){return v.name==c.name;});if(found==next.end())next.push_back(c);else *found=c;
            diag::save_candidates(root/"candidates.json",next);candidates=std::move(next);message="Candidate saved. Validation status is your recorded assessment.";
        }catch(const std::exception& e){message=e.what();}
        ImGui::SameLine();if(ImGui::Button("Reload candidates"))try{candidates=diag::load_candidates(root/"candidates.json");message="Candidates reloaded";}catch(const std::exception& e){message=e.what();}
        bool allowed=connected&&!replay;ImGui::BeginDisabled(!allowed||channel.busy());bool sample=ImGui::Button("Sample once");ImGui::EndDisabled();
        ImGui::SameLine();ImGui::BeginDisabled(!allowed);ImGui::Checkbox("Watch every 250 ms",&watch);ImGui::EndDisabled();
        if(!allowed)watch=false;
        auto now=std::chrono::steady_clock::now();if(allowed&&(sample||(watch&&now-last_watch>=std::chrono::milliseconds(250)))&&!channel.busy())try{channel.submit(edited());last_watch=now;}catch(const std::exception& e){watch=false;message=e.what();}
        if(channel.busy())ImGui::TextUnformatted("Read pending...");
        if(auto result=channel.latest()){
            ImGui::Separator();ImGui::Text("Sample: %s | %s",result->candidate.name.c_str(),diag::type_name(result->candidate.type));
            ImGui::Text("Module %s | resolved %s",diag::hex(result->module_base).c_str(),diag::hex(result->resolved).c_str());
            ImGui::Text("Session %llu | request %llu | %.3f ms",static_cast<unsigned long long>(result->session),static_cast<unsigned long long>(result->request),result->elapsed_ms);
            ImGui::Text("UTC Unix ms: %lld",static_cast<long long>(result->unix_ms));
            ImGui::Text("Bytes %u / %u",result->received,result->requested);
            ImGui::TextWrapped("%s",result->value_ok?result->value.c_str():result->error.c_str());
            if(result->candidate.type==diag::ValueType::Mat4F32)ImGui::TextWrapped("16 floats in memory order, grouped four per line. Matrix role and row/column convention are unverified.");
            std::ostringstream bytes;bytes<<std::hex<<std::setfill('0');for(auto b:result->bytes)bytes<<std::setw(2)<<static_cast<unsigned>(b)<<' ';ImGui::TextWrapped("Raw: %s",bytes.str().c_str());
            if(ImGui::Button("Copy inspection JSON"))ImGui::SetClipboardText(diag::encode(*result).dump(2).c_str());
        }
        ImGui::TextWrapped("%s",message.c_str());ImGui::End();
    }
    // Returns true when a replay was loaded; caller must stop acquisition immediately.
    bool recording_panel(const std::string& source_label){
        if(!replay_visible)return false;bool loaded=false;
        ImGui::SetNextWindowSize(ImVec2(650,560),ImGuiCond_FirstUseEver);ImGui::Begin("Recording and replay",&replay_visible);
        ImGui::TextWrapped("Capture samples at up to 10 Hz: 600 frames, 32,768 total entity records, 128 inspection samples. Replay never connects to a device.");
        ImGui::BeginDisabled(replay.has_value());
        if(!capture_active){if(ImGui::Button("New capture")){capture=diag::Recording(source_label);capture_start=std::chrono::steady_clock::now();last_capture={};last_inspection=last_inspection_session=0;capture_active=true;message="Recording selected diagnostics";}}
        else if(ImGui::Button("Stop capture"))capture_active=false;
        ImGui::EndDisabled();ImGui::Text("%zu frames | %zu inspection samples",capture.frames().size(),capture.inspections().size());
        ImGui::InputText("Recording name",capture_name,sizeof(capture_name));ImGui::BeginDisabled(capture_active);
        if(ImGui::Button("Save / replace recording"))try{if(!valid_name(capture_name))throw std::invalid_argument("Use a simple filename: letters, digits, spaces, - or _");diag::write_document(root/"recordings"/(std::string(capture_name)+".json"),capture.document());selected_recording=capture_name;refresh();message="Saved recording";}catch(const std::exception& e){message=e.what();}
        ImGui::EndDisabled();ImGui::Separator();
        if(ImGui::Button("Refresh recordings"))try{refresh();}catch(const std::exception& e){message=e.what();}
        if(ImGui::BeginCombo("Recording",selected_recording.c_str())){for(const auto& name:recordings)if(ImGui::Selectable(name.c_str(),name==selected_recording))selected_recording=name;ImGui::EndCombo();}
        ImGui::BeginDisabled(capture_active);
        if(ImGui::Button("Load replay (disconnects acquisition)"))try{
            if(!valid_name(selected_recording))throw std::invalid_argument("Select a recording first");auto next=diag::Recording::decode(diag::read_document(root/"recordings"/(selected_recording+".json")));
            if(next.frames().empty())throw std::invalid_argument("No snapshots to replay; inspection-only samples remain in the JSON file");replay.emplace(std::move(next));watch=false;loaded=true;message="Replay loaded and paused";
        }catch(const std::exception& e){message=e.what();}
        ImGui::EndDisabled();
        if(replay){
            ImGui::TextWrapped("REPLAY source: %s",replay->recording().source().c_str());
            if(ImGui::Button(replay->playing()?"Pause":"Play")){if(!replay->playing()&&replay->index()+1==replay->recording().frames().size())replay->seek(0);replay->play(!replay->playing());}
            ImGui::SameLine();if(ImGui::Button("Previous")){replay->play(false);if(replay->index())replay->seek(replay->index()-1);}
            ImGui::SameLine();if(ImGui::Button("Next")){replay->play(false);if(replay->index()+1<replay->recording().frames().size())replay->seek(replay->index()+1);}
            int frame=static_cast<int>(replay->index());if(ImGui::SliderInt("Frame",&frame,0,static_cast<int>(replay->recording().frames().size()-1))){replay->play(false);replay->seek(static_cast<std::size_t>(frame));}
            ImGui::SliderFloat("Speed",&speed,.25f,4.f,"%.2fx");
            ImGui::Text("Recorded time %llu ms | original snapshot age %llu ms",static_cast<unsigned long long>(replay->frame().elapsed_ms),static_cast<unsigned long long>(replay->frame().source_age_ms));
            if(ImGui::TreeNode("Recorded inspections")){for(std::size_t i=0;i<replay->recording().inspections().size();++i){const auto& entry=replay->recording().inspections()[i];ImGui::PushID(static_cast<int>(i));if(ImGui::TreeNode("Sample","Sample %zu",i+1)){ImGui::TextWrapped("%s",entry.dump(2).c_str());if(ImGui::Button("Copy sample"))ImGui::SetClipboardText(entry.dump(2).c_str());ImGui::TreePop();}ImGui::PopID();}ImGui::TreePop();}
            if(ImGui::Button("Exit replay")){replay.reset();message="Replay closed. Use Connect to resume acquisition.";}
        }
        ImGui::TextWrapped("Files: %s",(root/"recordings").string().c_str());ImGui::TextWrapped("%s",message.c_str());ImGui::End();return loaded;
    }
};
}
