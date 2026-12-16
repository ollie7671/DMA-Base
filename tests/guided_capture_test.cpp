#include "baseline/diagnostics/guided_capture.hpp"
#include "baseline/diagnostics/files.hpp"
#include "baseline/games/fixture.hpp"
#include <iostream>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F> void rejects(F f){bool caught=false;try{f();}catch(const std::exception&){caught=true;}CHECK(caught);}
int main(){
 using namespace baseline;using namespace baseline::diagnostics;
 try{
  Candidate c;c.name="probe";c.build="fixture";c.start=0x100;c.type=ValueType::U32;
  GuidePlan p;p.build="fixture";p.candidates={c};p.steps={{"Still",1000},{"Move",1000}};
  CHECK(guide_step(p,0)==0&&guide_step(p,999)==0&&guide_step(p,1000)==1&&guide_step(p,2000)==2);
  auto invalid=p;invalid.build="new";rejects([&]{validate(invalid);});invalid.allow_other_builds=true;validate(invalid);
  invalid=p;invalid.candidates.push_back(c);rejects([&]{validate(invalid);});
  invalid=p;invalid.interval_ms=99;rejects([&]{validate(invalid);});
  invalid=p;invalid.steps[0].duration_ms=0;rejects([&]{validate(invalid);});
  invalid=p;invalid.steps.assign(4,{"Wait",60000});rejects([&]{validate(invalid);});
  auto owned=std::make_unique<FixtureDriver>();auto* driver=owned.get();Backend backend(std::move(owned));driver->put<std::uint32_t>(0x100100,42);
  auto sample=inspect(backend,0x100000,c);CHECK(sample.value_ok);
  GuideRun run(p,1234);CHECK(run.append(0,sample,0,10,1));
  auto changed=sample;changed.bytes[0]=43;changed.value="43";changed.resolved+=4;
  CHECK(run.append(0,changed,990,1010,2));
  auto failed=sample;failed.read_ok=false;failed.value_ok=false;failed.error="read failed";CHECK(run.append(0,failed,1100,1110,3));
  CHECK(!run.append(0,sample,2000,2010,4));CHECK(!run.append(0,sample,100,99,4));
  run.finish(2001,"completed schedule");CHECK(!run.append(0,sample,100,110,4));
  CHECK(run.event(2100,"user_note","I missed the turn",1));
  auto doc=run.document();CHECK(doc["actions_observed"]==false&&doc["atomic_snapshot"]==false);
  CHECK(doc["summary"][0]["successful"]==2&&doc["summary"][0]["changed_successive_values"]==1);
  CHECK(doc["summary"][0]["changed_resolved_addresses"]==1&&doc["summary"][0]["boundary_crossing_samples"]==1);
  CHECK(doc["summary"][1]["failed"]==1&&doc["samples"].size()==3&&!doc["samples"][0].contains("candidate"));
  GuideRun tiny(p,0,1);CHECK(!tiny.append(0,sample,0,1,0));
  GuideRun limited(p,0,100000,1);CHECK(limited.append(0,sample,0,1,0));CHECK(!limited.append(0,sample,2,3,1));
  for(int i=0;i<512;++i)CHECK(limited.event(i,"prompt","Still",0));
  CHECK(!limited.event(513,"prompt","Still",0));
  GuidedCapture capture;capture.start(p);rejects([&]{capture.start(p);});capture.tick(backend,0x100000,"","");CHECK(capture.status().samples==1);
  capture.stop("test stop");auto before=capture.document();capture.tick(backend,0x100000,"","");CHECK(capture.document()==before);
  capture.annotate("user_note","Interrupted",0);CHECK(capture.document()["events"].size()==1);
  auto id=capture.status().id;capture.start(p);CHECK(capture.status().id>id&&capture.status().samples==0);
  capture.stop("test end");
  const auto path=std::filesystem::temp_directory_path()/("goji-guided-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".json");
  write_document(path,doc);CHECK(read_document(path)==doc);std::filesystem::remove(path);
  std::cout<<"PASS: guided boundaries, validation, limits, summaries, read failures, stop/restart and JSON roundtrip\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
