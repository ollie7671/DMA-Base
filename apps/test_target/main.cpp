#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <conio.h>
#include "baseline/games/test_target.hpp"
#include "baseline/diagnostics/files.hpp"
#include <iostream>
#include <thread>
#include <atomic>
using namespace baseline;
namespace {test_target::Root published_root;std::array<test_target::Record,test_target::capacity> published_records;}
extern "C" {__declspec(dllexport) test_target::Root* GojiTestRoot=&published_root;}
static void publish(const test_target::State& state){
    auto rows=state.records();auto matrix=state.camera();
    // Volatile stores publish into this process for an external reader. There is
    // no remote process access, DMA API, network, device output or injection here.
    volatile test_target::Record* dst=published_records.data();
    for(unsigned i=0;i<rows.size();++i){dst[i].position.x=rows[i].position.x;dst[i].position.y=rows[i].position.y;dst[i].position.z=rows[i].position.z;dst[i].health=rows[i].health;dst[i].reserved=0;
        volatile Vec3* bones=reinterpret_cast<volatile Vec3*>(reinterpret_cast<volatile unsigned char*>(&dst[i])+offsetof(test_target::Record,bones));
        for(std::size_t b=0;b<rows[i].bones.size();++b){bones[b].x=rows[i].bones[b].x;bones[b].y=rows[i].bones[b].y;bones[b].z=rows[i].bones[b].z;}
    }
    volatile test_target::Root* root=&published_root;
    root->data=reinterpret_cast<std::uint64_t>(published_records.data());
    volatile float* camera=published_root.camera.m.data();for(unsigned i=0;i<16;++i)camera[i]=matrix.m[i];
    std::atomic_signal_fence(std::memory_order_seq_cst);root->count=state.count;
}
int main(int argc,char** argv){try{
    const auto base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const auto address=reinterpret_cast<std::uintptr_t>(&GojiTestRoot);
    if(address<base||address-base>0xffffffffULL)throw std::runtime_error("Root is outside module RVA range");
    const auto document=test_target::profile(address-base);const auto parsed=parse_profile(document);
    test_target::State state;publish(state);
    if(argc==2&&std::string(argv[1])=="--self-test"){
        if(parsed.fixture||!parsed.ready||parsed.root_rva!=address-base||GojiTestRoot->count!=3||published_records[0].health!=100)throw std::runtime_error("Target startup self-test failed");
        state.key('6');state.key('B');state.advance(.02);publish(state);
        if(GojiTestRoot->count!=512||parsed.stride!=sizeof(test_target::Record)||!parsed.bones||published_records[511].bones[3].z<=published_records[511].position.z)throw std::runtime_error("Skeleton publication self-test failed");
        std::cout<<"PASS: Windows root RVA, v2 generated profile and 512 skeletal records published locally\n";return 0;
    }
    if(argc!=1)throw std::runtime_error("Usage: GojiTest.exe [--self-test]");
    wchar_t name[32768]{};if(!GetModuleFileNameW(nullptr,name,32768))throw std::runtime_error("Cannot locate executable");
    auto folder=std::filesystem::path(name).parent_path();auto profile_path=folder/"goji-test-profile.json";
    diagnostics::write_document(profile_path,document);
    diagnostics::write_document(folder/"goji-test-session.json",{{"process","GojiTest.exe"},{"pid",GetCurrentProcessId()},{"module_base",base},{"root_pointer_rva",address-base},{"root_pointer_address",address},{"build","goji-controlled-v2"},{"profile",document}});
    SetConsoleTitleW(L"GojiWare controlled test target - MAIN PC");
    std::cout<<"GOJIWARE CONTROLLED TARGET - MAIN PC\nWrites only its own test data. Keep games closed for this test.\n\nPID: "<<GetCurrentProcessId()<<"\nModule base: 0x"<<std::hex<<base<<"\nRoot pointer RVA: 0x"<<address-base<<std::dec<<"\n\nCopy goji-test-profile.json to the SECOND PC's GojiWare folder.\nProfile: "<<profile_path.u8string()<<"\n\nStarts PAUSED: 3 entities at X=-4,0,4; HP=100,80,60.\nP = move/pause | H = first HP 100/25 | C = mirror camera\nB = animate/pause bones | 0/1/3 = count | 4 = 32 | 5 = 128 | 6 = 512 | R = reset | Q = quit\nUse these keys while THIS console is focused.\n\n";
    auto last=std::chrono::steady_clock::now(),next_print=last;
    while(true){bool quit=false;while(_kbhit()){int k=_getch();if(k==0||k==224){_getch();continue;}if(k=='q'||k=='Q')quit=true;else state.key(static_cast<char>(k));}if(quit)break;
        auto now=std::chrono::steady_clock::now();state.advance(std::chrono::duration<double>(now-last).count());last=now;publish(state);
        if(now>=next_print){auto rows=state.records();std::cout<<"\r"<<(state.moving?"MOVING":"PAUSED")<<" | count "<<state.count<<" | HP "<<(rows.empty()?0:rows[0].health)<<" | bones "<<(state.animating?"MOVING":"PAUSED")<<" | mirrored "<<state.mirrored<<" | X0 "<<(rows.empty()?0:rows[0].position.x)<<"                "<<std::flush;next_print=now+std::chrono::milliseconds(200);}
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    std::cout<<"\nTarget stopped. Disconnect the reader before restarting.\n";return 0;
}catch(const std::exception& e){std::cerr<<"ERROR: "<<e.what()<<"\nPress Enter to close.\n";if(argc==1)std::cin.get();return 1;}}
