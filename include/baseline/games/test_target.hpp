#pragma once
#include "baseline/games/profile.hpp"
#include <cstddef>
#include <type_traits>
namespace baseline::test_target {
inline constexpr int capacity=512;
struct Record {Vec3 position;float health;std::uint32_t reserved{};std::array<Vec3,14> bones;};
struct Root {std::uint64_t data{};std::int32_t count{};std::array<std::uint8_t,20> reserved{};Matrix camera;};
static_assert(std::is_standard_layout_v<Record> && sizeof(Record)==368);
static_assert(offsetof(Record,health)==24 && offsetof(Record,bones)==32);
static_assert(offsetof(Root,camera)==32 && sizeof(Root)==96);
struct State {
    bool moving=false,mirrored=false,low_health=false,animating=false;
    int count=3;double time{},bone_time{};
    std::vector<Record> records()const{
        std::vector<Record> result(static_cast<std::size_t>(std::clamp(count,0,capacity)));
        int columns=static_cast<int>(std::ceil(std::sqrt(static_cast<double>(std::max(count,1)))));
        for(std::size_t i=0;i<result.size();++i){
            auto& row=result[i];
            double x=count<=3?(static_cast<int>(i)-1)*4.0:(static_cast<int>(i)%columns-(columns-1)*.5)*2.2;
            double z=count<=3?0:(static_cast<int>(i)/columns)*3.0;
            row.position={x+.35*(std::sin(time+i)-std::sin(static_cast<double>(i))),10,z};
            row.health=i==0&&low_health?25.f:100.f-static_cast<float>(i%3)*20.f;
            // All points are published in world coordinates. No engine matrices or synthetic render-time bones.
            const double swing=.28*std::sin(bone_time*3+i*.2);
            row.bones={Vec3{0,0,.9},Vec3{0,0,1.35},Vec3{0,0,1.6},Vec3{0,0,1.8},
                Vec3{-.3,0,1.5},Vec3{-.5,0,1.15+swing},Vec3{-.65,0,.9+swing},
                Vec3{.3,0,1.5},Vec3{.5,0,1.15-swing},Vec3{.65,0,.9-swing},
                Vec3{-.18,0,.48},Vec3{-.22,0,0},Vec3{.18,0,.48},Vec3{.22,0,0}};
            for(auto& b:row.bones){b.x+=row.position.x;b.y+=row.position.y;b.z+=row.position.z;}
        }
        return result;
    }
    Matrix camera()const{
        Matrix m;m.m={mirrored?-.10f:.10f,0,0,0, 0,0,.25f,-.3f, 0,.1f,0,0, 0,0,0,1};
        if(count>3){
            int columns=static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
            int rows=(count+columns-1)/columns;
            double width=(columns-1)*2.2+3.4,height=(rows-1)*3.0+3.0;
            m.m[0]=static_cast<float>((mirrored?-1.8:1.8)/width);
            m.m[6]=static_cast<float>(1.8/height);
            m.m[7]=static_cast<float>(-((rows-1)*1.5+.9)*m.m[6]);
        }
        return m;
    }
    void advance(double seconds){if(std::isfinite(seconds)&&seconds>0){auto delta=std::min(seconds,.05);if(moving)time+=delta;if(animating)bone_time+=delta;}}
    void key(char k){switch(k){
        case 'p':case 'P':moving=!moving;break;case 'b':case 'B':animating=!animating;break;
        case 'h':case 'H':low_health=!low_health;break;case 'c':case 'C':mirrored=!mirrored;break;
        case '0':count=0;break;case '1':count=1;break;case '3':count=3;break;
        case '4':count=32;break;case '5':count=128;break;case '6':count=512;break;
        case 'r':case 'R':*this=State{};break;default:break;
    }}
};
inline Json profile(std::uint64_t root_rva){return {
    {"schema_version",1},{"adapter","flat-records-v2"},{"process","GojiTest.exe"},{"module","GojiTest.exe"},
    {"build","goji-controlled-v2"},{"source","Own controlled test target; generated from compiled offsetof/sizeof"},{"ready",true},{"fixture",false},
    {"globals",{{"root_pointer_rva",root_rva}}},
    {"members",{{"root.array_data",offsetof(Root,data)},{"root.array_count",offsetof(Root,count)},{"root.view_projection",offsetof(Root,camera)},
      {"record.stride",sizeof(Record)},{"record.position_f64x3",offsetof(Record,position)},{"record.health_f32",offsetof(Record,health)},
      {"record.bones_f64x3",offsetof(Record,bones)}}},
    {"skeleton",{{"layout","goji-humanoid14-world-f64-v1"},{"names",bone_names},{"parents",bone_parents}}},
    {"coordinates",{{"head_height",1.8},{"up_axis","Z"},{"matrix","row-major; clip=M*[x,y,z,1]"}}},
    {"limits",{{"max_entities",capacity}}}};}
}
