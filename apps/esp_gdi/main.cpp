#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "baseline/games/fixture.hpp"
#include "baseline/games/adapter.hpp"
#include "baseline/games/skeleton_feed.hpp"
#ifdef BASELINE_WITH_MEMPROCFS
#include "baseline/platform/memprocfs.hpp"
#endif
#include <atomic>
#include <thread>
#include <iostream>

namespace {
baseline::Mailbox mailbox;
std::atomic<bool> running{true};
bool fullscreen=false;
RECT previous{};
LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM key,LPARAM data) {
    if(message==WM_ERASEBKGND) return 1;
    if(message==WM_TIMER) { InvalidateRect(window,nullptr,FALSE); return 0; }
    if(message==WM_KEYDOWN) {
        if(key==VK_ESCAPE) { DestroyWindow(window); return 0; }
        if(key==VK_F11) {
            fullscreen=!fullscreen;
            if(fullscreen) {
                GetWindowRect(window,&previous);
                MONITORINFO info{sizeof(MONITORINFO)}; GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info);
                SetWindowLongPtrW(window,GWL_STYLE,WS_POPUP|WS_VISIBLE);
                SetWindowPos(window,HWND_TOPMOST,info.rcMonitor.left,info.rcMonitor.top,
                    info.rcMonitor.right-info.rcMonitor.left,info.rcMonitor.bottom-info.rcMonitor.top,SWP_FRAMECHANGED);
            } else {
                SetWindowLongPtrW(window,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
                SetWindowPos(window,HWND_NOTOPMOST,previous.left,previous.top,previous.right-previous.left,
                    previous.bottom-previous.top,SWP_FRAMECHANGED);
            }
            return 0;
        }
    }
    if(message==WM_PAINT) {
        PAINTSTRUCT ps; HDC screen=BeginPaint(window,&ps);
        RECT rect; GetClientRect(window,&rect); const int w=rect.right,h=rect.bottom;
        if(w>0 && h>0) {
            HDC buffer=CreateCompatibleDC(screen); HBITMAP bitmap=CreateCompatibleBitmap(screen,w,h);
            if(buffer && bitmap) {
                auto old_bitmap=SelectObject(buffer,bitmap);
                FillRect(buffer,&rect,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
                SetBkMode(buffer,TRANSPARENT); SetTextColor(buffer,RGB(110,245,190));
                auto old_font=SelectObject(buffer,GetStockObject(DEFAULT_GUI_FONT));
                auto snapshot=mailbox.latest();
                std::string status="Waiting for first snapshot...";
                if(snapshot) {
                    const double age=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-snapshot->captured).count();
                    status=snapshot->status+" | "+std::to_string(snapshot->entities.size())+" entities | age "+std::to_string(static_cast<int>(age))+" ms";
                    if(snapshot->world_ready && age<500) {
                        auto old_brush=SelectObject(buffer,GetStockObject(HOLLOW_BRUSH));
                        HPEN bone_pen=CreatePen(PS_SOLID,2,RGB(58,199,255)); auto old_bone_pen=SelectObject(buffer,bone_pen);
                        for(const auto& entity:snapshot->entities) {
                            if(entity.bones.size()==baseline::bone_parents.size())
                                for(std::size_t i=1;i<baseline::bone_parents.size();++i) {
                                    auto a=baseline::project(entity.bones[i],snapshot->view_projection,w,h);
                                    auto b=baseline::project(entity.bones[baseline::bone_parents[i]],snapshot->view_projection,w,h);
                                    if(!a||!b) continue;
                                    MoveToEx(buffer,static_cast<int>(a->x),static_cast<int>(a->y),nullptr);
                                    LineTo(buffer,static_cast<int>(b->x),static_cast<int>(b->y));
                                }
                        }
                        SelectObject(buffer,old_bone_pen); DeleteObject(bone_pen);
                        HPEN pen=CreatePen(PS_SOLID,1,RGB(110,245,190)); auto old_pen=SelectObject(buffer,pen);
                        for(const auto& entity:snapshot->entities) {
                            auto head=baseline::project(entity.head,snapshot->view_projection,w,h);
                            auto feet=baseline::project(entity.feet,snapshot->view_projection,w,h);
                            if(!head||!feet) continue;
                            const int height=static_cast<int>(std::abs(head->y-feet->y)); if(height<2) continue;
                            const int x=static_cast<int>(feet->x),top=static_cast<int>(std::min(head->y,feet->y));
                            Rectangle(buffer,x-height/4,top,x+height/4,top+height);
                            auto label=entity.label+" HP "+std::to_string(static_cast<int>(std::clamp(entity.health,0.f,1000000.f)));
                            TextOutA(buffer,x-height/4,top-18,label.c_str(),static_cast<int>(label.size()));
                        }
                        SelectObject(buffer,old_brush); SelectObject(buffer,old_pen); DeleteObject(pen);
                    } else if(age>=500) status+=" | STALE: boxes hidden";
                }
                TextOutA(buffer,12,12,status.c_str(),static_cast<int>(status.size()));
                const char* hint="F11: fullscreen fuser view | Esc: close";
                TextOutA(buffer,12,32,hint,lstrlenA(hint));
                BitBlt(screen,0,0,w,h,buffer,0,0,SRCCOPY);
                SelectObject(buffer,old_font); SelectObject(buffer,old_bitmap);
            }
            if(bitmap) DeleteObject(bitmap); if(buffer) DeleteDC(buffer);
        }
        EndPaint(window,&ps); return 0;
    }
    if(message==WM_DESTROY) { running=false; KillTimer(window,1); PostQuitMessage(0); return 0; }
    return DefWindowProcW(window,message,key,data);
}
}
int main(int argc,char** argv) {
    if(argc<3 || (std::string(argv[1])!="--demo" && std::string(argv[1])!="--live")) {
        std::cerr<<"Usage: esp_window.exe --demo profiles/demo.json\n       esp_window.exe --live profile.json C:\\MemProcFS\n"; return 2;
    }
    try {
        const bool demo=std::string(argv[1])=="--demo";
        if((demo && argc!=3)||(!demo && argc!=4)) throw std::runtime_error("Invalid argument count");
        const auto profile=baseline::load_profile(argv[2]);
        if(!profile.ready || profile.fixture!=demo) throw std::runtime_error("Mode/profile mismatch or unconfigured template");
#ifndef BASELINE_WITH_MEMPROCFS
        if(!demo) throw std::runtime_error("Rebuild with BASELINE_WITH_MEMPROCFS=ON for live mode");
#endif
        const std::string folder=demo?"":argv[3];
        const auto instance=GetModuleHandleW(nullptr);
        WNDCLASSW wc{}; wc.lpfnWndProc=window_proc; wc.hInstance=instance; wc.lpszClassName=L"DMABaselineESP";
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if(!RegisterClassW(&wc)) throw std::runtime_error("Cannot register ESP window");
        HWND window=CreateWindowW(wc.lpszClassName,L"DMA Baseline ESP",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
            CW_USEDEFAULT,CW_USEDEFAULT,1280,720,nullptr,nullptr,instance,nullptr);
        if(!window) throw std::runtime_error("Cannot create ESP window");
        if(!SetTimer(window,1,16,nullptr)) { DestroyWindow(window); throw std::runtime_error("Cannot create repaint timer"); }
        std::thread acquisition([=] {
            try {
                std::unique_ptr<baseline::ScatterDriver> driver;
                baseline::FixtureDriver* fixture=nullptr;
                baseline::Address base=0x100000;
                if(demo) { auto f=std::make_unique<baseline::FixtureDriver>(); fixture=f.get(); driver=std::move(f); }
#ifdef BASELINE_WITH_MEMPROCFS
                else { auto live=std::make_unique<baseline::MemProcDriver>(folder,profile.process,profile.module); base=live->module_base(); driver=std::move(live); }
#endif
                baseline::Backend backend(std::move(driver)); auto adapter=baseline::make_adapter(profile);
                const auto start=std::chrono::steady_clock::now();
                while(running) {
                    auto tick=std::chrono::steady_clock::now();
                    if(fixture) baseline::seed_demo(*fixture,std::chrono::duration<double>(tick-start).count());
                    auto snapshot=adapter->sample(backend,base);
                    if(!demo) {
                        // Same read-only skeleton feed as GojiWare: actor heap sweep -> 14-joint skeletons.
                        static baseline::skeleton::FeedState skel_state;
                        baseline::skeleton::feed_step(snapshot,backend,skel_state,base,snapshot.status);
                        snapshot.captured=std::chrono::steady_clock::now();
                    }
                    if(demo) snapshot.status="DEMO - synthetic entities | "+snapshot.status;
                    mailbox.publish(std::move(snapshot));
                    std::this_thread::sleep_until(tick+std::chrono::milliseconds(16));
                }
            } catch(const std::exception& e) { baseline::Snapshot s; s.status=e.what(); mailbox.publish(std::move(s)); }
        });
        MSG msg; int result;
        while((result=GetMessageW(&msg,nullptr,0,0))>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        running=false; acquisition.join(); return result<0?1:0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
