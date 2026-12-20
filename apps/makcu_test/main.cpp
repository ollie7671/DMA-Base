#include "baseline/devices/makcu.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

int main(int argc,char** argv) {
    // No movement on connect. A move happens only with the explicit move command.
    if(argc!=3 && argc!=5 && argc!=4) {
        std::cerr<<"Usage: makcu_test.exe COM3 status\n       makcu_test.exe COM3 move 10 0\n       makcu_test.exe COM3 buttons 20\n"; return 2;
    }
    try {
        const std::string command=argv[2];
        if((command=="status" && argc!=3)||(command=="move" && argc!=5)||(command!="buttons"&&command!="status"&&command!="move"&&command!="presstest"))
            throw std::runtime_error("Invalid command");
        int x=0,y=0;
        if(command=="move") {
            std::size_t used=0; x=std::stoi(argv[3],&used); if(used!=std::string(argv[3]).size()) throw std::runtime_error("Invalid X");
            y=std::stoi(argv[4],&used); if(used!=std::string(argv[4]).size()) throw std::runtime_error("Invalid Y");
        }
        baseline::MakcuMouse mouse;
        if(!mouse.connect(argv[1])) throw std::runtime_error(mouse.error());
        std::cout<<"MAKCU connected: "<<mouse.connected()<<" port "<<mouse.port()<<std::endl;
        if(command=="move" && !mouse.move(x,y)) throw std::runtime_error(mouse.error());
        if(command=="presstest") {
            // Check whether the device's own km.left(1/0) output also shows up in the physical button
            // monitor (mask / catch): useful to verify the button parser without a hand on the mouse.
            std::cout<<"mask before="<<int(mouse.get_mask())<<std::endl;
            std::cout<<"down(Left)="<<mouse.down(baseline::Button::Left)<<std::endl;
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            bool st=false; mouse.state(baseline::Button::Left,st);
            std::cout<<"mask during="<<int(mouse.get_mask())<<" state(left)="<<st<<" catch(left)="<<mouse.catch_press(baseline::Button::Left)<<std::endl;
            std::cout<<"up(Left)="<<mouse.up(baseline::Button::Left)<<std::endl;
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            mouse.state(baseline::Button::Left,st);
            std::cout<<"mask after="<<int(mouse.get_mask())<<" state(left)="<<st<<" catch(left)="<<mouse.catch_press(baseline::Button::Left)<<std::endl;
        }
        if(command=="buttons") {
            // Poll the five hardware button states (SDK serial button monitor) for N seconds and
            // print every change with a millisecond timestamp; useful to verify button events.
            int seconds=8;
            if(argc==4) seconds=std::max(1,std::atoi(argv[3]));
            const baseline::Button btn[5]={baseline::Button::Left,baseline::Button::Right,baseline::Button::Middle,baseline::Button::Side1,baseline::Button::Side2};
            const char* name[5]={"left","right","middle","side1","side2"};
            const auto t0=std::chrono::steady_clock::now();
            std::array<bool,5> prev{};
            bool first=true;
            int catch_err=0, catch_ok=0;
            while(std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count() < seconds) {
                for(int i=0;i<5;++i) {
                    bool st=false;
                    const bool ok=mouse.state(btn[i],st);
                    if(first || st!=prev[i]) {
                        const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();
                        std::cout<<ms<<" ms  state("<<name[i]<<")="<<(ok?(st?"pressed":"released"):"ERR")<<" mask="<<int(mouse.get_mask())<<std::endl;
                        prev[i]=st;
                    }
                }
                first=false;
                // also poll the latched catch command (km.catch_*) for left / side1
                for(int i : {0, 3}) {
                    const int c=mouse.catch_press(btn[i]);
                    if(c==1) {
                        const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();
                        std::cout<<ms<<" ms  catch("<<name[i]<<")=pressed"<<std::endl;
                    }
                    if(c<0) ++catch_err; else ++catch_ok;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
            std::cout<<"catch ok="<<catch_ok<<" err="<<catch_err<<" final mask="<<int(mouse.get_mask())<<std::endl;
        }
        mouse.disconnect(); return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
