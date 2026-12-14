#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include <stdexcept>
#include <string>
#include <vector>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
namespace baseline::ui {
using Microsoft::WRL::ComPtr;
inline void checked(HRESULT hr,const char* action) {
    if(FAILED(hr)) throw std::runtime_error(std::string(action)+" failed (HRESULT "+std::to_string(static_cast<unsigned long>(hr))+")");
}
struct Display { std::string device; RECT area{},work{}; bool primary{}; };
inline std::vector<Display> displays() {
    std::vector<Display> out;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR m,HDC,LPRECT,LPARAM p)->BOOL {
        MONITORINFOEXW info{}; info.cbSize=sizeof(info);
        if(GetMonitorInfoW(m,&info)) {
            std::wstring name=info.szDevice;
            reinterpret_cast<std::vector<Display>*>(p)->push_back({std::string(name.begin(),name.end()),info.rcMonitor,info.rcWork,(info.dwFlags&MONITORINFOF_PRIMARY)!=0});
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&out));
    return out;
}
class Dx11Host {
    HWND window_{}; ATOM window_class_{};
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> swap_;
    ComPtr<ID3D11RenderTargetView> target_;
    UINT resize_width_{},resize_height_{};
    RECT restore_{};
    bool fullscreen_{},quit_{},minimized_{};
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
        auto* self=reinterpret_cast<Dx11Host*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(msg==WM_NCCREATE) {
            self=static_cast<Dx11Host*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if(ImGui::GetCurrentContext()&&ImGui_ImplWin32_WndProcHandler(w,msg,wp,lp)) return 1;
        if(self) {
            if(msg==WM_CLOSE) { self->quit_=true; return 0; }
            if(msg==WM_SIZE) {
                self->minimized_=wp==SIZE_MINIMIZED;
                if(!self->minimized_) { self->resize_width_=LOWORD(lp); self->resize_height_=HIWORD(lp); }
                return 0;
            }
            if(msg==WM_DPICHANGED) {
                auto* r=reinterpret_cast<RECT*>(lp);
                SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE); return 0;
            }
        }
        if(msg==WM_SYSCOMMAND&&(wp&0xfff0)==SC_KEYMENU) return 0;
        return DefWindowProcW(w,msg,wp,lp);
    }
    void make_target() {
        ComPtr<ID3D11Texture2D> back;
        checked(swap_->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())),"Get swapchain buffer");
        checked(device_->CreateRenderTargetView(back.Get(),nullptr,target_.GetAddressOf()),"Create render target");
    }
    void cleanup() noexcept {
        if(context_) { context_->ClearState(); context_->Flush(); }
        target_.Reset(); swap_.Reset(); context_.Reset(); device_.Reset();
        if(window_) { DestroyWindow(window_); window_=nullptr; }
        if(window_class_) { UnregisterClassW(L"DMABaseDesktop",GetModuleHandleW(nullptr)); window_class_=0; }
    }
public:
    Dx11Host() {
        try {
            ImGui_ImplWin32_EnableDpiAwareness();
            WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);
            wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"DMABaseDesktop";
            window_class_=RegisterClassExW(&wc);if(!window_class_) throw std::runtime_error("Window class registration failed");
            window_=CreateWindowExW(0,wc.lpszClassName,L"DMA Base",WS_OVERLAPPEDWINDOW,
                CW_USEDEFAULT,CW_USEDEFAULT,1440,900,nullptr,nullptr,wc.hInstance,this);
            if(!window_) throw std::runtime_error("Window creation failed");
            DXGI_SWAP_CHAIN_DESC sd{};sd.BufferCount=2;sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
            sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.OutputWindow=window_;sd.SampleDesc.Count=1;
            sd.Windowed=TRUE;sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
            const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_0};
            auto hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,levels,2,D3D11_SDK_VERSION,
                &sd,swap_.GetAddressOf(),device_.GetAddressOf(),nullptr,context_.GetAddressOf());
            if(hr==DXGI_ERROR_UNSUPPORTED) {
                swap_.Reset();device_.Reset();context_.Reset();
                hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,levels,2,D3D11_SDK_VERSION,
                    &sd,swap_.GetAddressOf(),device_.GetAddressOf(),nullptr,context_.GetAddressOf());
            }
            checked(hr,"Create DirectX 11 device");
            ComPtr<IDXGIFactory> factory; checked(swap_->GetParent(IID_PPV_ARGS(factory.GetAddressOf())),"Get DXGI factory");
            checked(factory->MakeWindowAssociation(window_,DXGI_MWA_NO_ALT_ENTER),"Disable automatic Alt+Enter");
            make_target();ShowWindow(window_,SW_SHOWDEFAULT);UpdateWindow(window_);
        } catch(...) { cleanup();throw; }
    }
    ~Dx11Host() { cleanup(); }
    Dx11Host(const Dx11Host&)=delete;
    Dx11Host& operator=(const Dx11Host&)=delete;
    HWND window()const{return window_;}
    ID3D11Device* device()const{return device_.Get();}
    ID3D11DeviceContext* context()const{return context_.Get();}
    bool pump() {
        MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if(msg.message==WM_QUIT) quit_=true;
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        return !quit_;
    }
    bool minimized()const{return minimized_;}
    void close(){quit_=true;}
    void place(const Display& d,bool fullscreen) {
        if(fullscreen&&!fullscreen_) GetWindowRect(window_,&restore_);
        SetWindowLongPtrW(window_,GWL_STYLE,(fullscreen?WS_POPUP:WS_OVERLAPPEDWINDOW)|WS_VISIBLE);
        RECT r;
        if(fullscreen) r=d.area;
        else if(fullscreen_) {
            const LONG width=std::min(restore_.right-restore_.left,d.work.right-d.work.left);
            const LONG height=std::min(restore_.bottom-restore_.top,d.work.bottom-d.work.top);
            r={d.work.left+20,d.work.top+20,d.work.left+std::max(640L,width),d.work.top+std::max(480L,height)};
        } else {
            RECT current;GetWindowRect(window_,&current);
            auto width=std::min(current.right-current.left,d.work.right-d.work.left);
            auto height=std::min(current.bottom-current.top,d.work.bottom-d.work.top);
            r={d.work.left,d.work.top,d.work.left+width,d.work.top+height};
        }
        fullscreen_=fullscreen;
        SetWindowPos(window_,HWND_NOTOPMOST,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED|SWP_SHOWWINDOW);
    }
    void begin_render() {
        if(resize_width_&&resize_height_) {
            context_->OMSetRenderTargets(0,nullptr,nullptr);target_.Reset();
            checked(swap_->ResizeBuffers(0,resize_width_,resize_height_,DXGI_FORMAT_UNKNOWN,0),"Resize swapchain");
            resize_width_=resize_height_=0;make_target();
        }
        auto* target=target_.Get();context_->OMSetRenderTargets(1,&target,nullptr);
        const float clear[]={0,0,0,1};context_->ClearRenderTargetView(target,clear);
    }
    HRESULT present(bool vsync){auto hr=swap_->Present(vsync?1:0,0);checked(hr,"Present frame");return hr;}
};
}
