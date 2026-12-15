#include "baseline/diagnostics/camera_alignment.hpp"
#include "baseline/diagnostics/recording.hpp"
#include "baseline/games/fixture.hpp"
#include <iostream>
#include <limits>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F> void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}CHECK(caught);}
int main(){
 using namespace baseline;using namespace baseline::diagnostics;
 try{
  auto owned=std::make_unique<FixtureDriver>();auto* driver=owned.get();Backend backend(std::move(owned));
  Candidate c;c.name="camera pair";c.start=0x100;c.offsets={0x10,0x8,0x10};c.type=ValueType::CameraPairF32;
  driver->put<Address>(0x100100,0x200000);driver->put<Address>(0x200010,0x300000);driver->put<Address>(0x300008,0x400000);
  std::array<float,32> data{};
  data[0]=data[5]=data[10]=data[15]=1;data[12]=-10;data[13]=-20;data[14]=-30;
  data[16]=.827272f;data[21]=1.470706f;data[26]=-1.0000026f;data[27]=-1;data[30]=-.1500004f;
  driver->put(0x400010,data);auto sample=inspect(backend,0x100000,c);
  CHECK(sample.value_ok&&sample.requested==128&&sample.received==128&&sample.resolved==0x400010);
  CHECK(backend.telemetry().phases[static_cast<unsigned>(Phase::Diagnostics)].batches==4);
  CHECK(driver->opens==1&&candidate(encode(c)).type==ValueType::CameraPairF32);
  Recording recording;CHECK(recording.append(sample));CHECK(Recording::decode(recording.document()).document()==recording.document());
  auto camera=camera_pair(sample);CHECK(camera.origin.x==10&&camera.origin.y==20&&camera.origin.z==30);
  auto anchor=ray_anchor(camera,10);CHECK(anchor.x==10&&anchor.y==20&&anchor.z==20);
  auto p=project_anchor(camera,anchor,2560,1440);CHECK(p&&std::abs(p->x-1280)<1e-8&&std::abs(p->y-720)<1e-8);
  auto right=project_anchor(camera,{11,20,20},2560,1440);CHECK(right&&right->x>1280);
  auto up=project_anchor(camera,{10,21,20},2560,1440);CHECK(up&&up->y<720);
  CHECK(!project_anchor(camera,{10,20,31},2560,1440));CHECK(!project_anchor(camera,{10,20,29.99},2560,1440));
  CHECK(!project_anchor(camera,{10000,20,20},2560,1440));CHECK(!project_anchor(camera,anchor,0,1440));
  CHECK(!project_anchor(camera,{NAN,0,0},2560,1440));rejects([&]{ray_anchor(camera,0);});
  // A changed camera translation must not move the stored world anchor.
  auto moved=camera;moved.view[12]=-11;auto moved_point=project_anchor(moved,anchor,2560,1440);CHECK(moved_point&&moved_point->x<1280);
  // 90-degree view: world +X is forward. This catches transpose/order mistakes.
  auto rotated=data;rotated[0]=0;rotated[2]=-1;rotated[8]=1;rotated[10]=0;
  rotated[12]=-30;rotated[13]=-20;rotated[14]=10;
  driver->put(0x400010,rotated);auto turned=camera_pair(inspect(backend,0x100000,c));
  CHECK(turned.origin.x==10&&turned.origin.y==20&&turned.origin.z==30);
  auto ray=ray_anchor(turned,10);CHECK(ray.x==20&&ray.y==20&&ray.z==30);
  auto centered=project_anchor(turned,ray,2560,1440);CHECK(centered&&std::abs(centered->x-1280)<1e-8);
  turned.projection[8]=.2;turned.projection[9]=-.1;auto shifted_ray=ray_anchor(turned,10);
  auto shifted=project_anchor(turned,shifted_ray,2560,1440);CHECK(shifted&&std::abs(shifted->x-1280)<1e-8&&std::abs(shifted->y-720)<1e-8);
  CHECK(camera_fresh(sample,sample.sampled_at+std::chrono::milliseconds(249)));
  CHECK(!camera_fresh(sample,sample.sampled_at+std::chrono::milliseconds(250)));
  CHECK(!camera_fresh(sample,sample.sampled_at-std::chrono::milliseconds(1)));
  auto invalid=data;invalid[31]=std::numeric_limits<float>::infinity();driver->put(0x400010,invalid);
  auto bad=inspect(backend,0x100000,c);CHECK(bad.read_ok&&!bad.value_ok&&bad.bytes.size()==128);rejects([&]{camera_pair(bad);});
  invalid=data;invalid[0]=2;driver->put(0x400010,invalid);rejects([&]{camera_pair(inspect(backend,0x100000,c));});
  invalid=data;invalid[27]=1;driver->put(0x400010,invalid);rejects([&]{camera_pair(inspect(backend,0x100000,c));});
  Candidate short_c=c;short_c.module_relative=false;short_c.start=0x500000;short_c.offsets.clear();
  std::array<std::uint8_t,127> partial{};driver->put(short_c.start,partial);
  auto short_read=inspect(backend,0,short_c);CHECK(!short_read.read_ok&&!short_read.value_ok&&short_read.received==127);rejects([&]{camera_pair(short_read);});
  InspectionChannel channel;CHECK(channel.submit(c));auto request=channel.take();channel.reset();channel.complete(*request,sample);CHECK(!channel.latest());
  std::cout<<"PASS: paired reads, rigid view convention, ray/translation projection, clipping, freshness, malformed data and recording\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
