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
#include <vector>
#include <cstdlib>

namespace baseline {
class MemProcDriver final : public ScatterDriver {
    HMODULE dll_{};
    VMM_HANDLE vmm_{};
    VMMDLL_SCATTER_HANDLE scatter_{};
    DWORD pid_{};
    Address base_{};
    std::string process_, module_;
    decltype(&VMMDLL_Initialize) initialize_{};
    decltype(&VMMDLL_Close) close_vmm_{};
    decltype(&VMMDLL_PidGetFromName) pid_lookup_{};
    decltype(&VMMDLL_ProcessGetModuleBaseU) module_lookup_{};
    decltype(&VMMDLL_Scatter_Initialize) scatter_initialize_{};
    decltype(&VMMDLL_Scatter_PrepareEx) prepare_{};
    decltype(&VMMDLL_Scatter_ExecuteRead) execute_{};
    decltype(&VMMDLL_Scatter_Clear) clear_{};
    decltype(&VMMDLL_Scatter_CloseHandle) close_scatter_{};
    decltype(&VMMDLL_MemReadEx) mem_read_ex_{};
    decltype(&VMMDLL_Map_GetVadU) map_vad_{};
    decltype(&VMMDLL_MemFree) mem_free_{};
    decltype(&VMMDLL_ConfigSet) config_set_{};
    bool cache_{}; // GOJI_CACHE=1: use the MemProcFS data cache instead of VMMDLL_FLAG_NOCACHE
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
        process_=process; module_=module;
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
            mem_read_ex_=load<decltype(mem_read_ex_)>("VMMDLL_MemReadEx");
            map_vad_=load<decltype(map_vad_)>("VMMDLL_Map_GetVadU");
            mem_free_=load<decltype(mem_free_)>("VMMDLL_MemFree");
            config_set_=load<decltype(config_set_)>("VMMDLL_ConfigSet");
            const auto sdk_log=sdk_path.u8string();
            // Library API parses argv from index zero; do not prepend an executable name.
            const char* args[]={"-printf","-v","-device",device.c_str(),"-memmap","auto","-logfile",sdk_log.c_str(),"-loglevel","f:6"};
            note("Initializing: -device "+device+" -memmap auto -printf -v -logfile <SDK log> -loglevel f:6");
            loaded();
            vmm_=initialize_(static_cast<DWORD>(sizeof(args)/sizeof(args[0])),args);
            loaded();
            if(!vmm_)throw std::runtime_error("MemProcFS initialization failed. Logs: "+log_folder.u8string());
            if(const char* e=std::getenv("GOJI_CACHE")) cache_ = e[0] != '0' && e[0] != '\0';
            if(cache_) {
                if(config_set_) {
                    if(const char* t=std::getenv("GOJI_CACHE_TICKS")) config_set_(vmm_,VMMDLL_OPT_CONFIG_READCACHE_TICKS,std::strtoull(t,nullptr,0));
                    if(const char* p=std::getenv("GOJI_CACHE_TICK_MS")) config_set_(vmm_,VMMDLL_OPT_CONFIG_TICK_PERIOD,std::strtoull(p,nullptr,0));
                }
                note("cache mode: ON (MemProcFS data cache, no NOCACHE)");
            } else note("cache mode: off (NOCACHE)");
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
    // Re-resolve the game process after it restarted (new PID / module base). Returns true when
    // the attached PID or module base changed so the caller can refresh its base and caches.
    bool reattach() {
        if (!vmm_ || !pid_lookup_ || !module_lookup_) return false;
        DWORD pid = 0;
        if (!pid_lookup_(vmm_, process_.c_str(), &pid) || !pid) return false;
        const Address base = module_lookup_(vmm_, pid, module_.c_str());
        if (!base || (pid == pid_ && base == base_)) return false;
        close();
        pid_ = pid;
        base_ = base;
        return true;
    }
    // Single synchronous read helper for diagnostics/offset discovery (read-only).
    // Not used by the acquisition worker, which keeps its scatter pipeline.
    bool read_memory(Address address, void* buffer, std::size_t size, std::size_t* received=nullptr,
                     bool cached=false) const noexcept {
        if (!vmm_ || !mem_read_ex_ || !buffer || size == 0 || size > 0x10000000) return false;
        DWORD got = 0;
        const BOOL ok = mem_read_ex_(vmm_, pid_, address, static_cast<PBYTE>(buffer),
                                     static_cast<DWORD>(size), &got,
                                     (cached || cache_) ? 0 : VMMDLL_FLAG_NOCACHE);
        const bool full = ok && got == size;
        if (received) *received = full ? size : 0;
        return full;
    }
    struct Region {
        Address start{};
        Address end{};
        bool heap{}, private_memory{}, image{}, stack{}, file{};
        DWORD protection{};
        std::string description;
    };
    // Virtual address descriptors of the target process (read-only query).
    std::vector<Region> regions() const {
        std::vector<Region> out;
        if (!vmm_ || !map_vad_ || !mem_free_) return out;
        VMMDLL_MAP_VAD* map = nullptr;
        if (!map_vad_(vmm_, pid_, TRUE, &map) || !map) return out;
        for (DWORD i = 0; i < map->cPage; ++i) {
            const auto& e = map->pMap[i];
            Region r;
            r.start = e.vaStart; r.end = e.vaEnd;
            r.heap = e.fHeap != 0; r.private_memory = e.fPrivateMemory != 0;
            r.image = e.fImage != 0; r.stack = e.fStack != 0; r.file = e.fFile != 0;
            r.protection = e.Protection;
            const char* text = e.uszText;
            if (text) r.description = text;
            out.push_back(std::move(r));
        }
        mem_free_(map);
        return out;
    }
    bool open() noexcept override {
        if(scatter_) return true;
        scatter_=scatter_initialize_(vmm_,pid_,cache_?0:VMMDLL_FLAG_NOCACHE);
        return scatter_!=nullptr;
    }
    bool prepare(Read& r) noexcept override {
        return scatter_ && prepare_(scatter_,r.address,r.size,r.data.data(),&r.received);
    }
    bool execute() noexcept override { return scatter_ && execute_(scatter_); }
    bool clear() noexcept override { return scatter_ && clear_(scatter_,pid_,cache_?0:VMMDLL_FLAG_NOCACHE); }
    void close() noexcept override { if(scatter_ && close_scatter_) close_scatter_(scatter_); scatter_=nullptr; }
};
}
