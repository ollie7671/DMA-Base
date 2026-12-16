#pragma once
#include "baseline/diagnostics/inspection.hpp"
#include <algorithm>

namespace baseline::diagnostics {
struct GuideStep {std::string instruction;std::uint32_t duration_ms{};};
struct GuidePlan {
    std::string build,notes,source;
    bool allow_other_builds=false;
    std::uint32_t interval_ms=100;
    std::vector<Candidate> candidates;
    std::vector<GuideStep> steps;
};
inline std::vector<GuideStep> movement_protocol(){return {
    {"Get ready; stand still and face an open path",5000},
    {"Stand still; do not move the mouse",3000},
    {"Walk forward; keep looking straight",4000},
    {"Stop moving; keep the same view",2000},
    {"Turn approximately 180 degrees; do not walk",4000},
    {"Stand still; hold the new view",3000},
    {"Walk forward in the new direction",4000},
    {"Stop moving",3000},
    {"Look upward slowly; do not walk",3000},
    {"Look downward slowly; do not walk",3000},
    {"Stand still; finish",3000}};}
inline std::uint64_t guide_duration(const GuidePlan& p){std::uint64_t n=0;for(const auto& s:p.steps)n+=s.duration_ms;return n;}
inline void validate(const GuidePlan& p){
    if(p.build.empty()||p.build.size()>256||p.notes.size()>2048||p.source.size()>512)throw std::invalid_argument("Enter the current build; keep session notes under 2048 characters");
    if(p.interval_ms<100||p.interval_ms>1000||p.candidates.empty()||p.candidates.size()>8||p.steps.empty()||p.steps.size()>24)throw std::invalid_argument("Use 1-8 candidates, 1-24 steps and 100-1000 ms sample intervals");
    if(guide_duration(p)>180000)throw std::invalid_argument("Capture duration cannot exceed 180 seconds");
    for(const auto& step:p.steps)if(step.instruction.empty()||step.instruction.size()>240||step.duration_ms<1000||step.duration_ms>60000)throw std::invalid_argument("Each step needs an instruction and 1-60 seconds");
    std::vector<std::string> names;
    for(const auto& c:p.candidates){validate(c);
        if(c.state=="rejected")throw std::invalid_argument("Remove rejected candidates before capture");
        if(!p.allow_other_builds&&c.build!=p.build)throw std::invalid_argument("Candidate build differs: "+c.name+". Explicitly allow unverified older candidates or select current ones.");
        if(std::find(names.begin(),names.end(),c.name)!=names.end())throw std::invalid_argument("Candidate names must be unique");
        names.push_back(c.name);
    }
}
inline std::size_t guide_step(const GuidePlan& p,std::uint64_t elapsed){
    std::uint64_t end=0;for(std::size_t i=0;i<p.steps.size();++i){end+=p.steps[i].duration_ms;if(elapsed<end)return i;}return p.steps.size();
}
struct GuideStats {
    std::size_t success{},failed{},changes{},address_changes{},crossing{};
    std::vector<std::uint8_t> last_bytes;
    Address last_address{};
    std::string first_value,last_value;
    double elapsed_sum{},elapsed_max{};
};
// Pure bounded report builder. Labels describe instructions, never observed input.
class GuideRun {
    GuidePlan plan_;
    Json document_;
    std::vector<GuideStats> stats_;
    std::size_t row_bytes_{},rows_{},byte_limit_,row_limit_;
    bool ended_{};
public:
    explicit GuideRun(GuidePlan plan,std::int64_t unix_ms,std::size_t byte_limit=10*1024*1024,std::size_t row_limit=12000):plan_(std::move(plan)),byte_limit_(byte_limit),row_limit_(row_limit){
        validate(plan_);Json steps=Json::array(),candidates=Json::array();std::uint64_t start=0;
        for(const auto& s:plan_.steps){steps.push_back({{"instruction",s.instruction},{"start_ms",start},{"duration_ms",s.duration_ms}});start+=s.duration_ms;}
        for(const auto& c:plan_.candidates)candidates.push_back(encode(c));
        stats_.resize(plan_.steps.size()*plan_.candidates.size());
        document_={{"format","goji-guided-capture"},{"version",1},{"software","GojiWare 0.5.8"},{"started_unix_ms",unix_ms},{"build_user_supplied",plan_.build},{"source",plan_.source},{"notes",plan_.notes},{"allow_other_builds",plan_.allow_other_builds},{"input_mode","manual; no input monitoring or injection"},{"actions_observed",false},{"atomic_snapshot",false},{"requested_interval_ms",plan_.interval_ms},{"planned_duration_ms",start},{"steps",steps},{"candidates",candidates},{"events",Json::array()},{"samples",Json::array()}};
    }
    const GuidePlan& plan()const{return plan_;}
    std::size_t rows()const{return rows_;}
    bool ended()const{return ended_;}
    bool event(std::uint64_t elapsed,std::string kind,std::string text,std::size_t step){
        if(document_["events"].size()>=512||kind.size()>64||text.size()>2048||step>plan_.steps.size())return false;
        document_["events"].push_back({{"elapsed_ms",elapsed},{"kind",kind},{"text",text},{"step",step}});return true;
    }
    bool append(std::size_t candidate_index,const Inspection& inspection,std::uint64_t start,std::uint64_t end,std::uint64_t cycle){
        if(ended_||candidate_index>=plan_.candidates.size()||end<start||guide_step(plan_,start)>=plan_.steps.size())return false;
        if(rows_>=row_limit_)return false;
        const auto phase=guide_step(plan_,start),last_phase=guide_step(plan_,end);
        Json row=encode(inspection);row.erase("candidate");row["candidate_index"]=candidate_index;row["start_ms"]=start;row["end_ms"]=end;row["step_at_start"]=phase;row["step_at_end"]=last_phase;row["crosses_step_boundary"]=phase!=last_phase;row["cycle"]=cycle;
        const auto size=row.dump().size();if(size>byte_limit_-std::min(row_bytes_,byte_limit_))return false;
        auto& stat=stats_[phase*plan_.candidates.size()+candidate_index];
        if(inspection.read_ok&&inspection.value_ok){
            if(stat.success){if(stat.last_bytes!=inspection.bytes)++stat.changes;if(stat.last_address!=inspection.resolved)++stat.address_changes;}
            else stat.first_value=inspection.value;
            stat.last_value=inspection.value;stat.last_bytes=inspection.bytes;stat.last_address=inspection.resolved;++stat.success;
        }else ++stat.failed;
        if(phase!=last_phase)++stat.crossing;
        stat.elapsed_sum+=inspection.elapsed_ms;stat.elapsed_max=std::max(stat.elapsed_max,inspection.elapsed_ms);
        document_["samples"].push_back(std::move(row));row_bytes_+=size;++rows_;return true;
    }
    void finish(std::uint64_t elapsed,const std::string& reason){
        if(ended_)return;
        ended_=true;document_["ended_elapsed_ms"]=elapsed;document_["completion"]=reason;
        Json summary=Json::array();
        for(std::size_t phase=0;phase<plan_.steps.size();++phase)for(std::size_t c=0;c<plan_.candidates.size();++c){
            const auto& s=stats_[phase*plan_.candidates.size()+c];const auto n=s.success+s.failed;
            summary.push_back({{"step",phase},{"candidate_index",c},{"successful",s.success},{"failed",s.failed},{"changed_successive_values",s.changes},{"changed_resolved_addresses",s.address_changes},{"boundary_crossing_samples",s.crossing},{"first_value",s.first_value},{"last_value",s.last_value},{"mean_read_ms",n?s.elapsed_sum/n:0},{"max_read_ms",s.elapsed_max}});
        }
        document_["summary"]=std::move(summary);
    }
    Json document()const{return document_;}
};
struct GuideStatus {
    bool running{},complete{};std::uint64_t id{},revision{},elapsed_ms{},total_ms{},remaining_step_ms{};
    std::size_t step{},step_count{},samples{};std::string instruction,next,reason;
};
class GuidedCapture {
    using Clock=std::chrono::steady_clock;
    mutable std::mutex mutex_;
    std::optional<GuideRun> run_;
    Clock::time_point origin_{},due_{};
    bool running_{};std::uint64_t id_{},revision_{},cycle_{},finished_ms_{};
    std::string reason_;
    std::uint64_t elapsed(Clock::time_point now)const{return now<=origin_?0:static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now-origin_).count());}
    void finish_locked(Clock::time_point now,const std::string& reason){if(!running_)return;finished_ms_=elapsed(now);run_->finish(finished_ms_,reason);running_=false;reason_=reason;++revision_;}
public:
    bool active()const{std::lock_guard<std::mutex> lock(mutex_);return running_;}
    void start(GuidePlan plan){validate(plan);std::lock_guard<std::mutex> lock(mutex_);if(running_)throw std::runtime_error("A capture is already running");
        origin_=due_=Clock::now();run_.emplace(std::move(plan),std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        ++id_;++revision_;cycle_=finished_ms_=0;running_=true;reason_.clear();
    }
    void stop(const std::string& reason){std::lock_guard<std::mutex> lock(mutex_);finish_locked(Clock::now(),reason);}
    GuideStatus status()const{
        std::lock_guard<std::mutex> lock(mutex_);GuideStatus s;s.id=id_;s.revision=revision_;if(!run_)return s;
        s.running=running_;s.complete=run_->ended();s.elapsed_ms=running_?elapsed(Clock::now()):finished_ms_;s.total_ms=guide_duration(run_->plan());s.samples=run_->rows();s.step=guide_step(run_->plan(),s.elapsed_ms);s.step_count=run_->plan().steps.size();s.reason=reason_;
        if(s.step<s.step_count){s.instruction=run_->plan().steps[s.step].instruction;std::uint64_t until=0;for(std::size_t i=0;i<=s.step;++i)until+=run_->plan().steps[i].duration_ms;s.remaining_step_ms=until-s.elapsed_ms;if(s.step+1<s.step_count)s.next=run_->plan().steps[s.step+1].instruction;}
        return s;
    }
    void annotate(const std::string& kind,const std::string& text,std::size_t step){std::lock_guard<std::mutex> lock(mutex_);if(run_&&run_->event(elapsed(Clock::now()),kind,text,step))++revision_;}
    Json document()const{std::lock_guard<std::mutex> lock(mutex_);if(!run_)throw std::runtime_error("No guided capture yet");return run_->document();}
    // Called only by the acquisition worker. Never hold the UI mutex over a DMA read.
    void tick(Backend& backend,Address base,const std::string& process,const std::string& module){
        GuidePlan plan;std::uint64_t token,cycle;Clock::time_point origin;
        {std::lock_guard<std::mutex> lock(mutex_);if(!running_)return;const auto now=Clock::now();
            if(elapsed(now)>=guide_duration(run_->plan())){finish_locked(now,"completed schedule");return;}
            if(now<due_)return;
            plan=run_->plan();token=id_;cycle=++cycle_;origin=origin_;due_=now+std::chrono::milliseconds(plan.interval_ms);
        }
        for(std::size_t i=0;i<plan.candidates.size();++i){
            const auto begin=Clock::now();
            {std::lock_guard<std::mutex> lock(mutex_);if(!running_||id_!=token)return;if(elapsed(begin)>=guide_duration(plan)){finish_locked(begin,"completed schedule");return;}}
            const auto& c=plan.candidates[i];Inspection sample;
            if((!c.process.empty()&&c.process!=process)||(!c.module.empty()&&c.module!=module)){
                sample.candidate=c;sample.module_base=base;sample.error="Candidate process/module differs from connection";
            }else sample=inspect(backend,base,c);
            sample.session=token;sample.request=cycle*plan.candidates.size()+i;
            const auto end=Clock::now();const auto ms=[&](Clock::time_point t){return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(t-origin).count());};
            std::lock_guard<std::mutex> lock(mutex_);if(!running_||id_!=token)return;
            if(!run_->append(i,sample,ms(begin),ms(end),cycle)){finish_locked(end,"capture size/sample limit reached");return;}
        }
        std::lock_guard<std::mutex> lock(mutex_);if(running_&&id_==token)due_=std::max(due_,Clock::now()); // No catch-up burst.
    }
};
}
