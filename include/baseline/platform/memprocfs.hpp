#pragma once
#ifndef _WIN32
#error The live MemProcFS adapter in this baseline targets Windows x64.
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// MinGW omits this optional SAL annotation used by the official SDK header.
#if defined(__MINGW32__) && !defined(_Check_return_opt_)
#define _Check_return_opt_
#endif
#include <vmmdll.h>
#include "baseline/core/memory.hpp"
#include <filesystem>
#include <string>
#include <fstream>

namespace baseline {
class MemProcDriver final : public ScatterDriver {
    HMODULE dll_{};
    VMM_HANDLE vmm_{};
    VMMDLL_SCATTER_HANDLE scatter_{};
    DWORD pid_{};
    Address base_{};
    decltype(&VMMDLL_Initialize) initialize_{};
    decltype(&VMMDLL_Close) close_vmm_{};
    decltype(&VMMDLL_PidGetFromName) pid_lookup_{};
    decltype(&VMMDLL_ProcessGetModuleBaseU) module_lookup_{};
    decltype(&VMMDLL_Scatter_Initialize) scatter_initialize_{};
    decltype(&VMMDLL_Scatter_PrepareEx) prepare_{};
    decltype(&VMMDLL_Scatter_ExecuteRead) execute_{};
    decltype(&VMMDLL_Scatter_Clear) clear_{};
    decltype(&VMMDLL_Scatter_CloseHandle) close_scatter_{};
    template<class F> F load(const char* name) {
        auto p=GetProcAddress(dll_,name);
        if(!p) throw std::runtime_error(std::string("Missing MemProcFS export: ")+name);
        return reinterpret_cast<F>(p);
    }
    void cleanup() noexcept {
        close();
        if(vmm_ && close_vmm_) close_vmm_(vmm_);
        vmm_=nullptr;
        if(dll_) FreeLibrary(dll_);
        dll_=nullptr;
    }
public:
    MemProcDriver(const std::filesystem::path& folder, const std::string& process,
                  const std::string& module, const std::string& device="fpga") {
        static_assert(sizeof(void*)==8,"Use an x64 build");
        const auto path=std::filesystem::absolute(folder/"vmm.dll");
        const auto log_folder=std::filesystem::temp_directory_path()/"GojiWare";
        std::filesystem::create_directories(log_folder);
        const auto session=std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64());
        const auto startup_path=log_folder/("startup-"+session+".txt");
        const auto sdk_path=log_folder/("memprocfs-"+session+".log");
        std::ofstream startup(startup_path,std::ios::out);
        if(!startup)throw std::runtime_error("Cannot create startup log: "+startup_path.u8string());
        auto note=[&](const std::string& text){startup<<text<<'\n';startup.flush();};
        note("GojiWare 0.5.2 initialization");
        note("Runtime requested: "+path.u8string());
        note("Working directory: "+std::filesystem::current_path().u8string());
        note("Process: "+process+"; module: "+module);
        note("SDK log: "+sdk_path.u8string());
        auto loaded=[&]{for(const wchar_t* name:{L"vmm.dll",L"leechcore.dll",L"FTD3XX.dll",L"FTD3XXWU.dll"}){
            HMODULE handle=GetModuleHandleW(name);wchar_t location[32768]{};
            if(handle&&GetModuleFileNameW(handle,location,32768))note("Loaded: "+std::filesystem::path(location).u8string());
            else note("Not loaded: "+std::filesystem::path(name).u8string());
        }};
        dll_=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if(!dll_){auto error=GetLastError();note("LoadLibraryEx failed: "+std::to_string(error));throw std::runtime_error("Cannot load vmm.dll/dependencies; Windows error "+std::to_string(error)+". Log: "+startup_path.u8string());}
        try {
            initialize_=load<decltype(initialize_)>("VMMDLL_Initialize");
            close_vmm_=load<decltype(close_vmm_)>("VMMDLL_Close");
            pid_lookup_=load<decltype(pid_lookup_)>("VMMDLL_PidGetFromName");
            module_lookup_=load<decltype(module_lookup_)>("VMMDLL_ProcessGetModuleBaseU");
            scatter_initialize_=load<decltype(scatter_initialize_)>("VMMDLL_Scatter_Initialize");
            prepare_=load<decltype(prepare_)>("VMMDLL_Scatter_PrepareEx");
            execute_=load<decltype(execute_)>("VMMDLL_Scatter_ExecuteRead");
            clear_=load<decltype(clear_)>("VMMDLL_Scatter_Clear");
            close_scatter_=load<decltype(close_scatter_)>("VMMDLL_Scatter_CloseHandle");
            const auto sdk_log=sdk_path.u8string();
            // Library API parses argv from index zero; do not prepend an executable name.
            const char* args[]={"-printf","-v","-device",device.c_str(),"-memmap","auto","-logfile",sdk_log.c_str(),"-loglevel","f:6"};
            note("Initializing: -device "+device+" -memmap auto -printf -v -logfile <SDK log> -loglevel f:6");
            loaded();
            vmm_=initialize_(static_cast<DWORD>(sizeof(args)/sizeof(args[0])),args);
            loaded();
            if(!vmm_)throw std::runtime_error("MemProcFS initialization failed. Logs: "+log_folder.u8string());
            note("MemProcFS initialized; looking up process");
            if(!pid_lookup_(vmm_,process.c_str(),&pid_)) throw std::runtime_error("Process not found: "+process);
            base_=module_lookup_(vmm_,pid_,module.c_str());
            if(!base_) throw std::runtime_error("Module not found: "+module);
            note("Connected: PID "+std::to_string(pid_)+"; module base (decimal) "+std::to_string(base_));
        } catch(const std::exception& e) {note(std::string("ERROR: ")+e.what());cleanup();throw;}
          catch(...) {note("ERROR: unknown initialization exception");cleanup();throw;}
    }
    MemProcDriver(const MemProcDriver&)=delete;
    MemProcDriver& operator=(const MemProcDriver&)=delete;
    ~MemProcDriver() override { cleanup(); }
    Address module_base() const { return base_; }
    DWORD pid() const { return pid_; }
    bool open() noexcept override {
        if(scatter_) return true;
        scatter_=scatter_initialize_(vmm_,pid_,VMMDLL_FLAG_NOCACHE);
        return scatter_!=nullptr;
    }
    bool prepare(Read& r) noexcept override {
        return scatter_ && prepare_(scatter_,r.address,r.size,r.data.data(),&r.received);
    }
    bool execute() noexcept override { return scatter_ && execute_(scatter_); }
    bool clear() noexcept override { return scatter_ && clear_(scatter_,pid_,VMMDLL_FLAG_NOCACHE); }
    void close() noexcept override { if(scatter_ && close_scatter_) close_scatter_(scatter_); scatter_=nullptr; }
};
}
