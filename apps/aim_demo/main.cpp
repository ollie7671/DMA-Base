#include "baseline/aim/simulation.hpp"
#include <iostream>
int main(){baseline::aim::Config c;c.enabled=true;baseline::aim::Simulation sim;sim.moving=false;for(int i=0;i<3000;++i)sim.tick(c,true,true,false);std::cout<<"GojiWare synthetic aim demo | no device output\nTarget: "<<sim.output.target<<" | remaining error: "<<sim.output.error.angle<<" deg\n";return sim.output.target&&sim.output.error.angle<.08?0:1;}
