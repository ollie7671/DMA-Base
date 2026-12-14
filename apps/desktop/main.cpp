#include "baseline/ui/dx11_host.hpp"
#include "baseline/ui/settings.hpp"
#include "baseline/games/fixture.hpp"
#include "baseline/core/report.hpp"
#include "backends/imgui_impl_dx11.h"
#ifdef BASELINE_WITH_MEMPROCFS
#include "baseline/platform/memprocfs.hpp"
#endif
#include <atomic>
#include <thread>
#include <iostream>
#include <cstring>
#include <shlobj.h>

namespace {
using Clock=std::chrono::steady_clock;
using namespace baseline;
using namespace baseline::ui;
class Acquisition {
    std::atomic<bool> running_{false};
    std::thread thread_;
public:
    Mailbox mailbox;
    ~Acquisition(){stop();}
    bool running()const{return running_;}
    void stop(){running_=false;if(thread_.joinable())thread_.join();mailbox.publish(Snapshot{});}
    void start(Profile profile,bool demo,std::string folder) {
        stop();running_=true;
        try { thread_=std::thread([this,profile=std::move(profile),demo,folder=std::move(folder)] {
            try {
                std::unique_ptr<ScatterDriver> driver;FixtureDriver* fixture=nullptr;Address base=0x100000;
                if(demo){auto d=std::make_unique<FixtureDriver>();fixture=d.get();driver=std::move(d);}
#ifdef BASELINE_WITH_MEMPROCFS
                else {auto d=std::make_unique<MemProcDriver>(folder,profile.process,profile.module);base=d->module_base();driver=std::move(d);}
#else
                else throw std::runtime_error("Live mode was not compiled into this executable");
#endif
                Backend backend(std::move(driver));FlatRecordAdapter adapter(profile);auto start=Clock::now();
                while(running_){
                    auto tick=Clock::now();if(fixture)seed_demo(*fixture,std::chrono::duration<double>(tick-start).count());
                    auto snapshot=adapter.sample(backend,base);if(demo)snapshot.status="DEMO | "+snapshot.status;
                    mailbox.publish(std::move(snapshot));std::this_thread::sleep_until(tick+std::chrono::milliseconds(16));
                }
            }catch(const std::exception& e){Snapshot s;s.status=e.what();mailbox.publish(std::move(s));}
            running_=false;
        }); }catch(...){running_=false;throw;}
    }
};
struct ImGuiSession {
    bool win32{},dx11{};
    explicit ImGuiSession(Dx11Host& host,const char* ini) {
        IMGUI_CHECKVERSION();ImGui::CreateContext();
        try {
            auto& io=ImGui::GetIO();io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard|ImGuiConfigFlags_DockingEnable|ImGuiConfigFlags_ViewportsEnable;
            io.ConfigDpiScaleFonts=true;io.ConfigDpiScaleViewports=true;io.IniFilename=ini;
            ImGui::StyleColorsDark();auto& style=ImGui::GetStyle();style.WindowRounding=4;style.FrameRounding=4;
            style.Colors[ImGuiCol_CheckMark]=ImVec4(.35f,.9f,.69f,1);
            style.Colors[ImGuiCol_SliderGrab]=ImVec4(.35f,.9f,.69f,1);
            win32=ImGui_ImplWin32_Init(host.window());if(!win32)throw std::runtime_error("ImGui Win32 initialization failed");
            dx11=ImGui_ImplDX11_Init(host.device(),host.context());if(!dx11)throw std::runtime_error("ImGui DX11 initialization failed");
        }catch(...){cleanup();throw;}
    }
    void cleanup(){if(dx11)ImGui_ImplDX11_Shutdown();if(win32)ImGui_ImplWin32_Shutdown();if(ImGui::GetCurrentContext())ImGui::DestroyContext();}
    ~ImGuiSession(){cleanup();}
};
std::filesystem::path config_root(){
    PWSTR path=nullptr;if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path))){
        std::filesystem::path root(path);CoTaskMemFree(path);return root/L"DMA-Base";
    }throw std::runtime_error("Cannot locate LocalAppData for settings");
}
std::string key_name(int key){
    if(key>=VK_F1&&key<=VK_F12)return "F"+std::to_string(key-VK_F1+1);
    if(key==VK_INSERT)return "Insert";if(key==VK_HOME)return "Home";if(key==VK_END)return "End";return "Pause";
}
void key_picker(const char* label,int& key,int other1,int other2){
    if(ImGui::BeginCombo(label,key_name(key).c_str())){
        constexpr int keys[]={VK_INSERT,VK_HOME,VK_END,VK_PAUSE,VK_F1,VK_F2,VK_F3,VK_F4,VK_F5,VK_F6,VK_F7,VK_F8,VK_F9,VK_F10,VK_F11,VK_F12};
        for(int k:keys){ImGui::BeginDisabled(k==other1||k==other2);if(ImGui::Selectable(key_name(k).c_str(),key==k))key=k;ImGui::EndDisabled();}
        ImGui::EndCombo();
    }
}
bool process_focused(){DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);return pid==GetCurrentProcessId();}
class Keys {
    std::array<bool,256> down_{};
public:
    std::array<bool,256> poll(bool allow){std::array<bool,256> pressed{};for(int k=0;k<256;++k){bool d=(GetAsyncKeyState(k)&0x8000)!=0;pressed[k]=allow&&d&&!down_[k];down_[k]=d;}return pressed;}
};
void entities(const Snapshot* s,const Settings& cfg,bool enabled,ImDrawList* draw,ImVec2 origin,ImVec2 size){
    if(!enabled||!s||!s->world_ready||std::chrono::duration<double,std::milli>(Clock::now()-s->captured).count()>cfg.stale_ms)return;
    draw->PushClipRect(origin,ImVec2(origin.x+size.x,origin.y+size.y),true);
    auto color=[](const std::array<float,4>& c){return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0],c[1],c[2],c[3]));};
    for(const auto& e:s->entities){
        auto head=project(e.head,s->view_projection,size.x,size.y),feet=project(e.feet,s->view_projection,size.x,size.y);
        if(!head||!feet)continue;
        float height=static_cast<float>(std::abs(head->y-feet->y));if(height<2)continue;
        ImVec2 a(origin.x+static_cast<float>(feet->x)-height*.25f,origin.y+static_cast<float>(std::min(head->y,feet->y)));
        ImVec2 b(a.x+height*.5f,a.y+height);
        if(cfg.boxes)draw->AddRect(a,b,color(cfg.box_color),0,0,1.5f);
        if(cfg.labels){auto label=e.label+" | "+std::to_string(static_cast<int>(std::clamp(e.health,0.f,1000000.f)))+" HP";draw->AddText(ImVec2(a.x,a.y-ImGui::GetFontSize()-3),color(cfg.text_color),label.c_str());}
    }
    draw->PopClipRect();
}
void panel(const char* name,ImVec2 pos,ImVec2 size){
    auto* vp=ImGui::GetMainViewport();ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x+pos.x,vp->WorkPos.y+pos.y),ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(size,ImGuiCond_FirstUseEver);
    ImGui::Begin(name);
}
}
int main(int argc,char** argv){
    try{
        wchar_t executable[32768]{};if(!GetModuleFileNameW(nullptr,executable,32768))throw std::runtime_error("Cannot locate executable");
        auto base=std::filesystem::path(executable).parent_path();
        bool demo=true;std::filesystem::path profile_path=base/"profiles/demo.json";std::string runtime;
        if(argc>1){
            std::string mode=argv[1];if(mode=="--demo"&&argc==3){profile_path=argv[2];}
            else if(mode=="--live"&&argc==4){demo=false;profile_path=argv[2];runtime=argv[3];}
            else throw std::runtime_error("Usage: dma_base.exe [--demo profile.json | --live profile.json C:\\MemProcFS]");
        }
        const auto profile=load_profile(profile_path.string());
        if(!profile.ready||profile.fixture!=demo)throw std::runtime_error("Profile is unconfigured or does not match selected mode");
        const auto root=config_root();Presets presets(root/"presets");Settings cfg;std::string notice;
        if(std::filesystem::exists(presets.root()/"default.json"))try{cfg=presets.load("default");}catch(const std::exception& e){notice=e.what();}
        const std::string ini=(root/"layout.ini").string();
        Dx11Host host;ImGuiSession session(host,ini.c_str());Acquisition acquisition;acquisition.start(profile,demo,runtime);
        auto monitors=displays();bool place=true,menu=true,enabled=true;Keys keys;
        char preset_name[49]="default";auto names=presets.list();std::array<float,180> frames{};size_t frame_index=0;
        auto last=Clock::now();double present_ms=0,draw_ms=0;
        while(host.pump()){
            auto tick=Clock::now();frames[frame_index++%frames.size()]=static_cast<float>(std::chrono::duration<double,std::milli>(tick-last).count());last=tick;
            if(host.minimized()){std::this_thread::sleep_for(std::chrono::milliseconds(50));continue;}
            auto pressed=keys.poll(process_focused()&&!ImGui::GetIO().WantTextInput);
            if(pressed[cfg.menu_key])menu=!menu;
            if(pressed[cfg.fullscreen_key]){cfg.fullscreen=!cfg.fullscreen;place=true;}
            if(pressed[cfg.esp_key])enabled=!enabled;
            if(place&&!monitors.empty()){
                auto found=std::find_if(monitors.begin(),monitors.end(),[&](const Display& d){return d.device==cfg.monitor_device;});
                if(found==monitors.end())found=std::find_if(monitors.begin(),monitors.end(),[](const Display& d){return d.primary;});
                if(found==monitors.end())found=monitors.begin();
                cfg.monitor_device=found->device;host.place(*found,cfg.fullscreen);place=false;
            }
            ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ImGui::NewFrame();ImGui::PushFont(nullptr,cfg.font_px);
            auto snapshot=acquisition.mailbox.latest();
            if(menu){
                ImGui::DockSpaceOverViewport();
                panel("Connection",{16,16},{430,210});
                ImGui::TextUnformatted(demo?"DEMO: synthetic entities":"LIVE: flat-record adapter");
                ImGui::TextWrapped("%s",snapshot?snapshot->status.c_str():"Waiting for snapshot");
                if(ImGui::Button(acquisition.running()?"Disconnect":"Connect")){
                    if(acquisition.running())acquisition.stop();else acquisition.start(profile,demo,runtime);
                }
                ImGui::SameLine();ImGui::Checkbox("Show entities",&enabled);
                ImGui::TextWrapped("%s: menu | %s: fullscreen | %s: entities",key_name(cfg.menu_key).c_str(),key_name(cfg.fullscreen_key).c_str(),key_name(cfg.esp_key).c_str());
                ImGui::TextWrapped("Hotkeys apply while this app is focused.");ImGui::End();
                panel("Appearance",{16,240},{430,290});
                ImGui::Checkbox("Boxes",&cfg.boxes);ImGui::SameLine();ImGui::Checkbox("Labels",&cfg.labels);
                ImGui::ColorEdit4("Boxes",cfg.box_color.data());ImGui::ColorEdit4("Text",cfg.text_color.data());
                ImGui::SliderFloat("Font size",&cfg.font_px,10,40,"%.0f px");
                ImGui::Checkbox("VSync (main window)",&cfg.vsync);ImGui::BeginDisabled(cfg.vsync);
                ImGui::SliderInt("Frame cap",&cfg.fps_limit,30,240);ImGui::EndDisabled();
                ImGui::SliderInt("Hide stale after ms",&cfg.stale_ms,50,5000);
                ImGui::TextWrapped("Panels can dock or detach. Hide the menu for a black fuser view.");ImGui::End();
                panel("Profiles and keys",{16,545},{430,300});
                if(ImGui::BeginCombo("Saved presets",preset_name)){
                    for(const auto& name:names)if(ImGui::Selectable(name.c_str(),name==preset_name)){std::strncpy(preset_name,name.c_str(),48);preset_name[48]=0;}
                    ImGui::EndCombo();
                }
                ImGui::InputText("Preset name",preset_name,sizeof(preset_name));
                if(ImGui::Button("Save / replace"))try{presets.save(preset_name,cfg);names=presets.list();notice="Saved "+std::string(preset_name);}catch(const std::exception& e){notice=e.what();}
                ImGui::SameLine();if(ImGui::Button("Load"))try{cfg=presets.load(preset_name);place=true;notice="Loaded "+std::string(preset_name);}catch(const std::exception& e){notice=e.what();}
                ImGui::TextWrapped("%s",notice.c_str());
                key_picker("Menu",cfg.menu_key,cfg.fullscreen_key,cfg.esp_key);
                key_picker("Fullscreen",cfg.fullscreen_key,cfg.menu_key,cfg.esp_key);
                key_picker("Entities",cfg.esp_key,cfg.menu_key,cfg.fullscreen_key);ImGui::End();
                panel("Entity preview",{465,16},{910,490});
                ImVec2 origin=ImGui::GetCursorScreenPos(),size=ImGui::GetContentRegionAvail();size.x=std::max(size.x,1.f);size.y=std::max(size.y,1.f);
                auto* draw=ImGui::GetWindowDrawList();draw->AddRectFilled(origin,ImVec2(origin.x+size.x,origin.y+size.y),IM_COL32(0,0,0,255));
                entities(snapshot.get(),cfg,enabled,draw,origin,size);ImGui::Dummy(size);ImGui::End();
                panel("Performance",{465,525},{490,320});
                ImGui::Text("%.1f FPS | previous draw %.2f ms",ImGui::GetIO().Framerate,draw_ms);
                ImGui::Text("Previous Present: %.2f ms",present_ms);
                ImGui::PlotLines("Frame ms",frames.data(),static_cast<int>(frames.size()),static_cast<int>(frame_index%frames.size()),nullptr,0,50,ImVec2(0,70));
                if(snapshot){
                    auto age=std::chrono::duration<double,std::milli>(Clock::now()-snapshot->captured).count();
                    ImGui::Text("%zu entities | snapshot age %.1f ms",snapshot->entities.size(),age);
                    if(age>cfg.stale_ms)ImGui::TextUnformatted("STALE: entities hidden");
                    ImGui::Text("Scatter handles opened: %llu",static_cast<unsigned long long>(snapshot->telemetry.handles_opened));
                    ImGui::Text("Scatter handles closed: %llu",static_cast<unsigned long long>(snapshot->telemetry.handles_closed));
                    if(ImGui::Button("Copy report")) {
                        auto data=report(*snapshot);data["build"]="DMA Base 0.3.0";data["mode"]=demo?"synthetic demo":"live";
                        data["draw_fps"]=ImGui::GetIO().Framerate;data["draw_ms"]=draw_ms;data["present_ms"]=present_ms;data["snapshot_age_ms"]=age;
                        ImGui::SetClipboardText(data.dump(2).c_str());
                    }
                    if(ImGui::TreeNode("Acquisition totals")) {
                        constexpr const char* phase_names[]={"Discovery","Position","Details","Camera"};
                        for(unsigned i=0;i<4;++i){const auto& c=snapshot->telemetry.phases[i];
                            ImGui::Text("%s: %llu batches, %llu failed",phase_names[i],static_cast<unsigned long long>(c.batches),static_cast<unsigned long long>(c.failed));
                            ImGui::Text("  execute %.2f ms | %llu bytes",c.execute_ms,static_cast<unsigned long long>(c.received_bytes));}
                        ImGui::TreePop();
                    }
                }
                ImGui::TextWrapped("FPS and timings are measured locally. Demo throughput does not predict DMA throughput.");ImGui::End();
                panel("Displays",{975,525},{400,320});
                if(ImGui::Button("Refresh displays")){monitors=displays();place=true;}
                for(const auto& d:monitors){
                    auto label=d.device+"  "+std::to_string(d.area.right-d.area.left)+" x "+std::to_string(d.area.bottom-d.area.top);
                    if(ImGui::RadioButton(label.c_str(),cfg.monitor_device==d.device)){cfg.monitor_device=d.device;place=true;}
                }
                if(ImGui::Checkbox("Fullscreen fuser view",&cfg.fullscreen))place=true;
                if(ImGui::Button("Hide menu"))menu=false;
                ImGui::TextWrapped("Save a preset named default to restore these settings at launch. Dock layout is saved separately.");
                if(ImGui::Button("Close application"))host.close();ImGui::End();
            }else{
                auto* vp=ImGui::GetMainViewport();entities(snapshot.get(),cfg,enabled,ImGui::GetBackgroundDrawList(vp),vp->Pos,vp->Size);
            }
            ImGui::PopFont();ImGui::Render();auto draw_start=Clock::now();host.begin_render();ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            ImGui::UpdatePlatformWindows();ImGui::RenderPlatformWindowsDefault();draw_ms=std::chrono::duration<double,std::milli>(Clock::now()-draw_start).count();
            auto before_present=Clock::now();auto hr=host.present(cfg.vsync);present_ms=std::chrono::duration<double,std::milli>(Clock::now()-before_present).count();
            if(hr==DXGI_STATUS_OCCLUDED)std::this_thread::sleep_for(std::chrono::milliseconds(30));
            else if(!cfg.vsync)std::this_thread::sleep_until(tick+std::chrono::microseconds(1000000/cfg.fps_limit));
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';MessageBoxA(nullptr,e.what(),"DMA Base",MB_OK|MB_ICONERROR);return 1;}
}
