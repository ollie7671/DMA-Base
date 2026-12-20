#include "baseline/games/adapter.hpp"
#include "baseline/games/fixture.hpp"
#include "baseline/core/camera.hpp"
#include "baseline/core/vp_stabilize.hpp"
#include "baseline/diagnostics/camera_alignment.hpp"
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>

#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F> void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}CHECK(caught);}

using namespace baseline;

static Json document() {
    return {
        {"schema_version",1},
        {"adapter","chained-records-v1"},
        {"process","FixtureHost.exe"},
        {"module","FixtureHost.exe"},
        {"build","synthetic-chained-v1"},
        {"source","portable unit test fixture"},
        {"ready",true},
        {"fixture",true},
        {"camera",{{"root_rva","0x100"},{"hops",Json::array({"0x10","0x8"})},{"view_offset","0x10"},{"projection_offset","0x50"}}},
        {"world",{{"root_rva","0x200"},{"hops",Json::array({"0x300"})},{"array_data","0x10"},{"array_count","0x18"},
            {"array_storage","pointers"},{"array_stride","0x8"},
            {"position",{{"pointer_offset","0x3a0"},{"offset","0x158"},{"type","f64x3"}}},
            {"health",{{"offset","0x100"},{"type","f32"}}}}},
        {"coordinates",{{"head_height",1.8},{"up_axis","Z"}}},
        {"limits",{{"max_entities",512},{"max_scan",64}}}
    };
}
static std::array<float,32> camera_data(bool rotated=false) {
    std::array<float,32> d{};
    d[0]=d[5]=d[10]=d[15]=1; d[12]=-10; d[13]=-20; d[14]=-30;
    d[16]=.827272f; d[21]=1.470706f; d[26]=-1.0000026f; d[27]=-1; d[30]=-.1500004f;
    if(rotated) { d[0]=0; d[2]=-1; d[8]=1; d[10]=0; d[12]=-30; d[13]=-20; d[14]=10; }
    return d;
}
static void seed_camera(FixtureDriver& d,const std::array<float,32>& camera) {
    d.put<Address>(0x100100,0x200000);
    d.put<Address>(0x200010,0x300000);
    d.put<Address>(0x300008,0x400000);
    d.put(0x400010,camera);
}
static void seed_world(FixtureDriver& d,const std::vector<Address>& actors) {
    d.put<Address>(0x100200,0x500000);
    d.put<Address>(0x500300,0x600000);
    d.put<Address>(0x600010,0x700000);
    d.put<std::int32_t>(0x600018,static_cast<std::int32_t>(actors.size()));
    for(std::size_t i=0;i<actors.size();++i) d.put<Address>(0x700000+i*8,actors[i]);
}
static std::vector<Address> seed_three_actors(FixtureDriver& d) {
    const std::vector<Address> actors{0x800000,0x820000,0x840000};
    const Vec3 positions[3]={{10,20,20},{11,20,20},{9,20,20}};
    const float health[3]={95.f,70.f,40.f};
    for(std::size_t i=0;i<actors.size();++i) {
        const Address component=0x900000+static_cast<Address>(i)*0x1000;
        d.put<Address>(actors[i]+0x3a0,component);
        d.put(component+0x158,positions[i]);
        d.put<float>(actors[i]+0x100,health[i]);
    }
    return actors;
}
static void compare_projection(const std::array<float,32>& data,const Snapshot& snapshot) {
    const auto camera=decode_camera_matrices(reinterpret_cast<const std::uint8_t*>(data.data()),128);
    diagnostics::CameraPair pair; pair.view=camera.view; pair.projection=camera.projection;
    const Vec3 points[]={{10,20,20},{11,20,20},{10,21,20},{10,20,15},{10,20,31},{20,20,30},{20,21,30},{20,20,31},{9,20,30}};
    for(Vec3 point:points) {
        const auto expected=diagnostics::project_anchor(pair,point,2560,1440);
        const auto actual=project(point,snapshot.view_projection,2560,1440);
        CHECK(expected.has_value()==actual.has_value());
        if(expected&&actual) {
            CHECK(std::abs(expected->x-actual->x)<0.01);
            CHECK(std::abs(expected->y-actual->y)<0.01);
        }
    }
}
int main(int argc,char** argv) {
    try {
        CHECK(argc==2);
        const auto flat_profile=load_profile(argv[1]);
        CHECK(dynamic_cast<FlatRecordAdapter*>(make_adapter(flat_profile).get())!=nullptr);
        const auto template_profile=load_profile((std::filesystem::path(argv[1]).parent_path()/"marathon.template.json").string());
        CHECK(!template_profile.ready&&!template_profile.fixture&&template_profile.adapter=="chained-records-v1");
        // 249798 camera global re-derived in docs/HANDOFF.md (0x36AE5358; 249529 used 0x36AE5348).
        CHECK(template_profile.chained&&template_profile.chained->camera.root_rva==0x36AE5358);
        CHECK(template_profile.chained->camera.hops.size()==2&&template_profile.chained->camera.hops[0]==0x10&&template_profile.chained->camera.hops[1]==0x8);

        const auto parsed=parse_profile(document());
        CHECK(parsed.adapter=="chained-records-v1"&&parsed.ready&&parsed.fixture);
        CHECK(parsed.chained&&parsed.chained->camera.hops.size()==2&&parsed.chained->world.hops.size()==1);
        CHECK(parsed.chained->max_scan==64&&parsed.chained->position.type==FieldType::Vec3F64&&parsed.chained->health&&parsed.chained->health->type==FieldType::F32);
        auto factory=make_adapter(parsed);
        CHECK(dynamic_cast<ChainedRecordAdapter*>(factory.get())!=nullptr);

        auto owned=std::make_unique<FixtureDriver>(); auto* driver=owned.get();
        Backend backend(std::move(owned));
        seed_camera(*driver,camera_data());
        const auto actors=seed_three_actors(*driver);
        seed_world(*driver,actors);
        ChainedRecordAdapter adapter(parsed);
        auto first=adapter.sample(backend,0x100000);
        CHECK(first.process_connected&&first.world_ready&&first.entities.size()==3);
        CHECK(first.entities[0].id==actors[0]&&first.entities[1].id==actors[1]&&first.entities[2].id==actors[2]);
        CHECK(first.entities[0].feet.x==10&&first.entities[0].feet.y==20&&first.entities[0].feet.z==20);
        CHECK(first.entities[1].feet.x==11&&first.entities[2].feet.x==9);
        CHECK(first.entities[0].health==95.f&&first.entities[1].health==70.f&&first.entities[2].health==40.f);
        CHECK(first.entities[0].head.z==first.entities[0].feet.z+parsed.head_height);
        CHECK(first.entities[0].bones.empty());
        compare_projection(camera_data(),first);
        CHECK(driver->opens==1);
        CHECK(backend.telemetry().phases[static_cast<unsigned>(Phase::Camera)].batches==4);
        CHECK(backend.telemetry().phases[static_cast<unsigned>(Phase::Discovery)].batches==4);
        CHECK(backend.telemetry().phases[static_cast<unsigned>(Phase::Position)].batches==2);
        CHECK(backend.telemetry().phases[static_cast<unsigned>(Phase::Details)].batches==1);

        // Rotated view catches transpose/order mistakes between row-vector camera and Snapshot::project.
        seed_camera(*driver,camera_data(true));
        auto turned=adapter.sample(backend,0x100000);
        CHECK(turned.world_ready&&turned.sequence==first.sequence+1);
        compare_projection(camera_data(true),turned);

        // Actor pointer entries that are null/invalid are skipped without failing the snapshot.
        const std::vector<Address> with_null{actors[0],0,actors[1]};
        seed_world(*driver,with_null);
        auto skipped=adapter.sample(backend,0x100000);
        CHECK(skipped.world_ready&&skipped.entities.size()==2&&skipped.entities[0].id==actors[0]&&skipped.entities[1].id==actors[1]);
        driver->put<float>(actors[1]+0x100,std::numeric_limits<float>::quiet_NaN());
        auto bad_health=adapter.sample(backend,0x100000);
        CHECK(bad_health.world_ready&&bad_health.entities[1].health==100.f);

        // Non-finite position is skipped; a configured cap publishes the first max_entities.
        driver->put<Vec3>(0x900000+0x158,Vec3{NAN,20,20});
        seed_world(*driver,actors);
        auto skipped_position=adapter.sample(backend,0x100000);
        CHECK(skipped_position.world_ready&&skipped_position.entities.size()==2&&skipped_position.entities[0].id==actors[1]);
        driver->put(0x900000+0x158,Vec3{10,20,20});
        auto capped_doc=document(); capped_doc["limits"]["max_entities"]=2;
        ChainedRecordAdapter capped_adapter(parse_profile(capped_doc));
        auto capped=capped_adapter.sample(backend,0x100000);
        CHECK(capped.world_ready&&capped.entities.size()==2&&capped.status.find("capped")!=std::string::npos);

        // Count above max_scan fails instead of silently truncating.
        driver->put<std::int32_t>(0x600018,65);
        auto over_scan=adapter.sample(backend,0x100000);
        CHECK(!over_scan.world_ready&&over_scan.entities.empty());
        CHECK(over_scan.status.find("max_scan")!=std::string::npos);
        seed_world(*driver,actors);

        // Invalid camera convention rejects the snapshot.
        auto invalid_camera=camera_data(); invalid_camera[0]=2;
        seed_camera(*driver,invalid_camera);
        auto bad_camera=adapter.sample(backend,0x100000);
        CHECK(!bad_camera.world_ready&&bad_camera.entities.empty());
        seed_camera(*driver,camera_data());

        // Non-contiguous camera offsets use two reads in one batch.
        auto split_doc=document(); split_doc["camera"]["projection_offset"]="0x200";
        {
            const auto camera=camera_data();
            std::array<float,16> projection{};
            std::memcpy(projection.data(),camera.data()+16,64);
            driver->put(0x400200,projection);
        }
        ChainedRecordAdapter split_adapter(parse_profile(split_doc));
        const auto camera_batches_before=backend.telemetry().phases[static_cast<unsigned>(Phase::Camera)].batches;
        auto split=split_adapter.sample(backend,0x100000);
        CHECK(split.world_ready&&split.entities.size()==3);
        compare_projection(camera_data(),split);
        CHECK(backend.telemetry().phases[static_cast<unsigned>(Phase::Camera)].batches==camera_batches_before+4);

        // Inline records and omitted health.
        {
            auto inline_doc=document();
            inline_doc["world"]["array_storage"]="inline";
            inline_doc["world"]["array_stride"]="0x40";
            inline_doc["world"]["position"]={{"offset","0x0"},{"type","f32x3"}};
            inline_doc["world"]["health"]=Json();
            inline_doc["world"]["array_data"]="0x10"; inline_doc["world"]["array_count"]="0x18";
            ChainedRecordAdapter inline_adapter(parse_profile(inline_doc));
            auto in_owned=std::make_unique<FixtureDriver>(); auto* in=in_owned.get();
            Backend in_backend(std::move(in_owned));
            seed_camera(*in,camera_data());
            in->put<Address>(0x100200,0x500000); in->put<Address>(0x500300,0x600000);
            in->put<Address>(0x600010,0xA00000); in->put<std::int32_t>(0x600018,2);
            const std::array<float,3> p0{10,20,20},p1{11,20,20};
            in->put(0xA00000,std::array<float,12>{p0[0],p0[1],p0[2]});
            in->put(0xA00040,std::array<float,12>{p1[0],p1[1],p1[2]});
            auto sample=inline_adapter.sample(in_backend,0x100000);
            CHECK(sample.world_ready&&sample.entities.size()==2);
            CHECK(sample.entities[0].feet.x==10&&sample.entities[1].feet.x==11);
            CHECK(sample.entities[0].health==100.f&&sample.entities[1].health==100.f);
            CHECK(in_backend.telemetry().phases[static_cast<unsigned>(Phase::Details)].batches==0);
        }

        // Template profile refuses to sample.
        auto template_doc=document(); template_doc["ready"]=false;
        ChainedRecordAdapter template_adapter(parse_profile(template_doc));
        auto template_sample=template_adapter.sample(backend,0x100000);
        CHECK(!template_sample.world_ready&&template_sample.entities.empty());

        // Reset/generation behavior.
        adapter.reset(9);
        seed_camera(*driver,camera_data());
        seed_world(*driver,actors);
        auto reset=adapter.sample(backend,0x100000);
        CHECK(reset.generation==9&&reset.sequence==1&&reset.world_ready);

        // Malformed profile documents.
        auto rejects_doc=[](Json doc){bool caught=false;try{parse_profile(doc);}catch(const std::exception&){caught=true;}CHECK(caught);};
        { auto d=document(); d["adapter"]="unknown"; rejects_doc(d); }
        { auto d=document(); d["camera"]["hops"]=Json::array({"0x1","0x2","0x3","0x4","0x5","0x6","0x7","0x8","0x9"}); rejects_doc(d); }
        { auto d=document(); d["world"]["array_stride"]="0x4"; rejects_doc(d); }
        { auto d=document(); d["limits"]["max_scan"]=0; rejects_doc(d); }
        { auto d=document(); d["limits"]["max_scan"]=4097; rejects_doc(d); }
        { auto d=document(); d["limits"]["max_entities"]=4097; rejects_doc(d); }
        { auto d=document(); d["world"]["array_storage"]="other"; rejects_doc(d); }
        { auto d=document(); d["world"]["position"]["type"]="f32"; rejects_doc(d); }
        { auto d=document(); d["world"]["array_storage"]="inline"; d["world"]["array_stride"]="0x20"; d["world"]["position"]={{"offset","0x10"},{"type","f64x3"}}; rejects_doc(d); }
        { auto d=document(); d["camera"]["projection_offset"]="0x200000"; rejects_doc(d); }
        { auto d=document(); d["world"]["root_rva"]="0x100000000"; rejects_doc(d); }
        { auto d=document(); d["world"]["position"].erase("offset"); rejects_doc(d); }

        // VpStabilizer: the rendered camera is identified by its focal ratio (fy/fx == screen
        // aspect, 16:9 live = 0.82727/1.47071); the alternating secondary camera (ratio 1.758 =
        // 0.79117/1.39095) must not drive the projection.  View rows are adopted every tick, the
        // rendered camera's dynamic FOV focal is followed every tick.
        {
            auto vp = [](float fx, float fy, float angle, float tx, float ty, float tz) {
                CameraMatrices c;
                c.projection = {fx, 0, 0, 0, 0, fy, 0, 0, 0, 0, -1.0000026, -1, 0, 0, -0.1500004, 0};
                const float co = std::cos(angle), si = std::sin(angle);
                c.view = {co, si, 0, 0, -si, co, 0, 0, 0, 0, 1, 0, tx, ty, tz, 1};
                return column_view_projection(c);
            };
            const float fxR = 0.82727f, fyR = 1.47071f; // rendered camera: fy/fx = 1.7778 (16:9)
            const float fxS = 0.79117f, fyS = 1.39095f; // secondary camera: fy/fx = 1.7581
            VpStabilizer st;
            CHECK(std::abs(VpStabilizer::fx(st.update(vp(fxR, fyR, 0.f, -10, -20, -30))) - fxR) < 1e-4);
            // 10 secondary-camera ticks in a row: focal stays on the rendered camera.
            for (int i = 0; i < 10; ++i) {
                const Matrix o = st.update(vp(fxS, fyS, 0.f, -10, -20, -30));
                CHECK(std::abs(VpStabilizer::fx(o) - fxR) < 1e-4 && std::abs(VpStabilizer::fy(o) - fyR) < 1e-4);
            }
            // secondary camera with a new view: view adopted immediately, rendered focal held.
            const float ang = 0.05f;
            {
                const Matrix o = st.update(vp(fxS, fyS, ang, -10, -20, -30));
                CHECK(std::abs(VpStabilizer::fx(o) - fxR) < 1e-4);
                CHECK(std::abs(o.m[0] - fxR * std::cos(ang)) < 1e-4 && std::abs(o.m[1] + fxR * std::sin(ang)) < 1e-4);
            }
            // rendered-camera tick with a new view: view + focal adopted in the same tick.
            const float ang2 = 0.11f;
            {
                const Matrix o = st.update(vp(fxR, fyR, ang2, 5, 6, 7));
                CHECK(std::abs(VpStabilizer::fx(o) - fxR) < 1e-4);
                CHECK(std::abs(o.m[0] - fxR * std::cos(ang2)) < 1e-4 && std::abs(o.m[1] + fxR * std::sin(ang2)) < 1e-4);
                CHECK(std::abs(o.m[3] - fxR * 5.f) < 1e-3 && std::abs(o.m[7] - fyR * 6.f) < 1e-3);
            }
            // Dynamic FOV of the rendered camera (focal animates smoothly, ~1%/tick here) is
            // followed every tick while the view turns; interleaved secondary-camera ticks (same
            // view, 0.9565x focal) must not disturb it.
            {
                VpStabilizer fs;
                fs.update(vp(fxR, fyR, 0.f, -10, -20, -30));
                float f = fxR, fycur = fyR, ang3 = 0.f;
                for (int i = 0; i < 40; ++i) {
                    f *= 0.99f; fycur *= 0.99f; ang3 += 0.01f;
                    const Matrix o = fs.update(vp(f, fycur, ang3, -10, -20, -30));
                    CHECK(std::abs(VpStabilizer::fx(o) - f) < 1e-3 * f && std::abs(VpStabilizer::fy(o) - fycur) < 1e-3 * fycur);
                    CHECK(std::abs(o.m[0] - f * std::cos(ang3)) < 1e-4 && std::abs(o.m[1] + f * std::sin(ang3)) < 1e-4);
                    const Matrix sec = vp(f * (fxS / fxR), fycur * (fyS / fyR), ang3, -10, -20, -30);
                    const Matrix o2 = fs.update(sec);
                    CHECK(std::abs(VpStabilizer::fx(o2) - f) < 1e-3 * f && std::abs(VpStabilizer::fy(o2) - fycur) < 1e-3 * fycur);
                }
            }
            // Same-view focal drift on the rendered camera (zoom animation while standing still).
            {
                VpStabilizer fz;
                fz.update(vp(fxR, fyR, 0.f, -10, -20, -30));
                float f = fxR, fycur = fyR;
                for (int i = 0; i < 20; ++i) {
                    f *= 1.01f; fycur *= 1.01f;
                    const Matrix o = fz.update(vp(f, fycur, 0.f, -10, -20, -30));
                    CHECK(std::abs(VpStabilizer::fx(o) - f) < 1e-3 * f && std::abs(VpStabilizer::fy(o) - fycur) < 1e-3 * fycur);
                }
            }
            // Fallback when no tick ever matches the aspect (e.g. overlay window aspect differs):
            // focal drift within 2.5% is followed; a persistent different focal is adopted after 8.
            {
                VpStabilizer fb;
                fb.aspect = 2.0; // neither camera matches
                fb.update(vp(0.80f, 0.80f * 1.7778f, 0.f, -10, -20, -30));
                float f = 0.80f;
                for (int i = 0; i < 10; ++i) {
                    f *= 1.01f;
                    const Matrix o = fb.update(vp(f, f * 1.7778f, 0.f, -10, -20, -30));
                    CHECK(std::abs(VpStabilizer::fx(o) - f) < 1e-3 * f);
                }
                for (int i = 0; i < 7; ++i) CHECK(std::abs(VpStabilizer::fx(fb.update(vp(1.2f, 1.2f * 1.7778f, 0.f, -10, -20, -30))) - f) < 1e-3 * f);
                CHECK(std::abs(VpStabilizer::fx(fb.update(vp(1.2f, 1.2f * 1.7778f, 0.f, -10, -20, -30))) - 1.2f) < 1e-3);
            }
        }

        std::cout<<"PASS: chained profile parsing, camera conversion, pointer chains, component indirection, caps, malformed data, VP stabilizer\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
