#include "baseline/devices/makcu.hpp"
#include <iostream>

int main(int argc,char** argv) {
    // No movement on connect. A move happens only with the explicit move command.
    if(argc!=3 && argc!=5) {
        std::cerr<<"Usage: makcu_test.exe COM3 status\n       makcu_test.exe COM3 move 10 0\n"; return 2;
    }
    try {
        const std::string command=argv[2];
        if((command=="status" && argc!=3)||(command=="move" && argc!=5)||(command!="status"&&command!="move"))
            throw std::runtime_error("Invalid command");
        int x=0,y=0;
        if(command=="move") {
            std::size_t used=0; x=std::stoi(argv[3],&used); if(used!=std::string(argv[3]).size()) throw std::runtime_error("Invalid X");
            y=std::stoi(argv[4],&used); if(used!=std::string(argv[4]).size()) throw std::runtime_error("Invalid Y");
        }
        baseline::MakcuMouse mouse;
        if(!mouse.connect(argv[1])) throw std::runtime_error(mouse.error());
        std::cout<<"MAKCU connected: "<<mouse.connected()<<'\n';
        if(command=="move" && !mouse.move(x,y)) throw std::runtime_error(mouse.error());
        mouse.disconnect(); return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
