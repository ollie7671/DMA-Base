#pragma once
#include "baseline/games/profile.hpp"
#include <cstddef>
#include <type_traits>
namespace baseline::test_target {
struct Record {Vec3 position;float health;std::uint32_t reserved{};};
struct Root {std::uint64_t data{};std::int32_t count{};std::array<std::uint8_t,20> reserved{};Matrix camera;};
static_assert(std::is_standard_layout_v<Record> && sizeof(Record)==32);
static_assert(offsetof(Record,health)==24 && offsetof(Root,camera)==32 && sizeof(Root)==96);
struct State {
    bool moving=false,mirrored=false,low_health=false;
    int count=3;double time{};
    std::array<Record,3> records()const{
        std::array<Record,3> result{};
        for(int i=0;i<3;++i)result[i]={{(i-1)*4.0+std::sin(time+i)-std::sin(static_cast<double>(i)),10,0},i==0&&low_health?25.f:100.f-i*20.f,0};
        return result;
    }
    Matrix camera()const{Matrix m;m.m={mirrored?-.10f:.10f,0,0,0, 0,0,.25f,-.3f, 0,.1f,0,0, 0,0,0,1};return m;}
    void advance(double seconds){if(moving&&std::isfinite(seconds)&&seconds>0)time+=std::min(seconds,.05);}
    void key(char k){switch(k){case 'p':case 'P':moving=!moving;break;case 'h':case 'H':low_health=!low_health;break;case 'c':case 'C':mirrored=!mirrored;break;case '0':count=0;break;case '1':count=1;break;case '3':count=3;break;case 'r':case 'R':*this=State{};break;default:break;}}
};
inline Json profile(std::uint64_t root_rva){return {
    {"schema_version",1},{"adapter","flat-records-v1"},{"process","GojiTest.exe"},{"module","GojiTest.exe"},
    {"build","goji-controlled-v1"},{"source","Own controlled test target; generated from compiled offsetof/sizeof"},{"ready",true},{"fixture",false},
    {"globals",{{"root_pointer_rva",root_rva}}},
    {"members",{{"root.array_data",offsetof(Root,data)},{"root.array_count",offsetof(Root,count)},{"root.view_projection",offsetof(Root,camera)},
      {"record.stride",sizeof(Record)},{"record.position_f64x3",offsetof(Record,position)},{"record.health_f32",offsetof(Record,health)}}},
    {"coordinates",{{"head_height",1.8},{"up_axis","Z"},{"matrix","row-major; clip=M*[x,y,z,1]"}}},
    {"limits",{{"max_entities",3}}}};}
}
