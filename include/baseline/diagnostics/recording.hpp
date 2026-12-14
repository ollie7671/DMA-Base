#pragma once
#include "baseline/diagnostics/files.hpp"
#include "baseline/core/snapshot.hpp"
#include <limits>
namespace baseline::diagnostics {
inline constexpr std::size_t max_frames=600,max_recorded_entities=32768,max_frame_entities=512;
inline std::uint64_t integer(const Json& j,std::uint64_t max){
    if(!j.is_number_integer()||(j.is_number_integer()&&!j.is_number_unsigned()&&j.get<std::int64_t>()<0))throw std::invalid_argument("Expected nonnegative integer");
    auto v=j.get<std::uint64_t>();if(v>max)throw std::invalid_argument("Integer exceeds limit");return v;
}
inline double finite_number(const Json& j){if(!j.is_number())throw std::invalid_argument("Expected numeric value");auto v=j.get<double>();if(!std::isfinite(v))throw std::invalid_argument("Non-finite value");return v;}
inline std::string bounded_string(const Json& j,std::size_t max){auto s=j.get<std::string>();if(s.size()>max)throw std::invalid_argument("String exceeds limit");return s;}
inline Json vector_json(Vec3 v){if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))throw std::invalid_argument("Non-finite position");return Json::array({v.x,v.y,v.z});}
inline Vec3 vector_value(const Json& j){if(!j.is_array()||j.size()!=3)throw std::invalid_argument("Expected three vector components");return {finite_number(j[0]),finite_number(j[1]),finite_number(j[2])};}
struct RecordedFrame {std::uint64_t elapsed_ms{},source_age_ms{};Snapshot snapshot;};
inline Json encode(const RecordedFrame& frame){
    const auto& s=frame.snapshot;if(s.entities.size()>max_frame_entities||s.status.size()>512||frame.elapsed_ms>86400000||frame.source_age_ms>86400000)throw std::invalid_argument("Snapshot outside capture limits");
    Json matrix=Json::array();for(float v:s.view_projection.m){if(!std::isfinite(v))throw std::invalid_argument("Non-finite matrix");matrix.push_back(v);}
    Json entities=Json::array();for(const auto& e:s.entities){if(e.label.size()>128||!std::isfinite(e.health))throw std::invalid_argument("Invalid entity data");if(!e.bones.empty()&&e.bones.size()!=bone_parents.size())throw std::invalid_argument("Invalid skeleton size");Json bones=Json::array();for(auto b:e.bones)bones.push_back(vector_json(b));entities.push_back({{"id",hex(e.id)},{"feet",vector_json(e.feet)},{"head",vector_json(e.head)},{"label",e.label},{"health",e.health},{"bones",bones}});}
    if(!s.world_ready&&!entities.empty())throw std::invalid_argument("Unavailable world cannot carry entities");
    return {{"elapsed_ms",frame.elapsed_ms},{"source_age_ms",frame.source_age_ms},{"connected",s.process_connected},{"world_ready",s.world_ready},{"generation",hex(s.generation)},{"sequence",hex(s.sequence)},{"status",s.status},{"matrix",matrix},{"entities",entities}};
}
inline RecordedFrame recorded_frame(const Json& j){
    RecordedFrame frame;frame.elapsed_ms=integer(j.at("elapsed_ms"),86400000);frame.source_age_ms=integer(j.at("source_age_ms"),86400000);auto& s=frame.snapshot;
    s.process_connected=j.at("connected").get<bool>();s.world_ready=j.at("world_ready").get<bool>();s.generation=hex_address(j.at("generation").get<std::string>());s.sequence=hex_address(j.at("sequence").get<std::string>());s.status=bounded_string(j.at("status"),512);
    const auto& m=j.at("matrix");if(!m.is_array()||m.size()!=16)throw std::invalid_argument("Expected 16 matrix elements");for(unsigned i=0;i<16;++i){double v=finite_number(m[i]);if(std::abs(v)>std::numeric_limits<float>::max())throw std::invalid_argument("Matrix float overflow");s.view_projection.m[i]=static_cast<float>(v);}
    const auto& entities=j.at("entities");if(!entities.is_array()||entities.size()>max_frame_entities)throw std::invalid_argument("Too many entities");
    for(const auto& e:entities){Entity entity;entity.id=hex_address(e.at("id").get<std::string>());entity.feet=vector_value(e.at("feet"));entity.head=vector_value(e.at("head"));entity.label=bounded_string(e.at("label"),128);double health=finite_number(e.at("health"));if(std::abs(health)>std::numeric_limits<float>::max())throw std::invalid_argument("Health overflow");entity.health=static_cast<float>(health);
        if(e.contains("bones")){const auto& bones=e.at("bones");if(!bones.is_array()||(!bones.empty()&&bones.size()!=bone_parents.size()))throw std::invalid_argument("Invalid skeleton size");for(const auto& b:bones)entity.bones.push_back(vector_value(b));}
        s.entities.push_back(std::move(entity));}
    if(!s.world_ready&&!s.entities.empty())throw std::invalid_argument("Unavailable world cannot carry entities");
    return frame;
}
class Recording {
    std::vector<RecordedFrame> frames_;
    std::vector<Json> inspections_;
    std::size_t entity_count_{},serialized_bytes_{};
    static constexpr std::size_t max_serialized_bytes=8*1024*1024;
    std::string source_;
public:
    explicit Recording(std::string source="synthetic demo"):source_(std::move(source)){if(source_.size()>512)throw std::invalid_argument("Source too long");}
    const auto& frames()const{return frames_;}
    const auto& inspections()const{return inspections_;}
    const std::string& source()const{return source_;}
    bool append(const Snapshot& s,std::uint64_t elapsed,std::uint64_t age){
        if(frames_.size()>=max_frames||entity_count_+s.entities.size()>max_recorded_entities)return false;
        RecordedFrame f{elapsed,age,s};const auto bytes=encode(f).dump().size();
        if(!frames_.empty()&&elapsed<frames_.back().elapsed_ms)throw std::invalid_argument("Non-monotonic capture time");
        // Consecutive identical publication IDs are not recorded twice.
        if(!frames_.empty()&&s.generation==frames_.back().snapshot.generation&&s.sequence==frames_.back().snapshot.sequence&&s.process_connected==frames_.back().snapshot.process_connected&&s.world_ready==frames_.back().snapshot.world_ready&&s.status==frames_.back().snapshot.status)return true;
        if(serialized_bytes_+bytes>max_serialized_bytes)return false;
        frames_.push_back(std::move(f));entity_count_+=s.entities.size();serialized_bytes_+=bytes;return true;
    }
    bool append(const Inspection& inspection){if(inspections_.size()>=128)return false;inspections_.push_back(encode(inspection));return true;}
    Json document()const{Json frames=Json::array();for(const auto& f:frames_)frames.push_back(encode(f));return {{"format","dma-base-recording"},{"version",1},{"source",source_},{"frames",frames},{"inspections",inspections_}};}
    static Recording decode(const Json& j){
        schema(j,"dma-base-recording");Recording result(bounded_string(j.at("source"),512));const auto& frames=j.at("frames");
        if(!frames.is_array()||frames.size()>max_frames)throw std::invalid_argument("Too many replay frames");
        for(const auto& entry:frames){auto f=recorded_frame(entry);if(!result.frames_.empty()&&f.elapsed_ms<result.frames_.back().elapsed_ms)throw std::invalid_argument("Non-monotonic replay time");result.entity_count_+=f.snapshot.entities.size();if(result.entity_count_>max_recorded_entities)throw std::invalid_argument("Replay entity limit exceeded");result.serialized_bytes_+=encode(f).dump().size();if(result.serialized_bytes_>max_serialized_bytes)throw std::invalid_argument("Replay byte limit exceeded");result.frames_.push_back(std::move(f));}
        const auto& inspections=j.at("inspections");if(!inspections.is_array()||inspections.size()>128)throw std::invalid_argument("Too many inspection samples");
        for(const auto& entry:inspections){candidate(entry.at("candidate"));if(entry.dump().size()>20000)throw std::invalid_argument("Oversized inspection sample");result.inspections_.push_back(entry);}
        return result;
    }
};
// Driven by caller elapsed time: no device, thread, wall clock or physical input.
class Replay {
    Recording recording_;
    std::size_t index_{};
    double position_ms_{};
    bool playing_{};
public:
    explicit Replay(Recording recording):recording_(std::move(recording)){if(recording_.frames().empty())throw std::invalid_argument("Recording has no snapshot frames");position_ms_=static_cast<double>(frame().elapsed_ms);}
    const RecordedFrame& frame()const{return recording_.frames().at(index_);}
    const Recording& recording()const{return recording_;}
    std::size_t index()const{return index_;}
    bool playing()const{return playing_;}
    void play(bool value){playing_=value;}
    void seek(std::size_t index){if(index>=recording_.frames().size())throw std::out_of_range("Replay frame");index_=index;position_ms_=static_cast<double>(frame().elapsed_ms);}
    void advance(double delta_ms,double speed){
        if(!std::isfinite(delta_ms)||delta_ms<0||!std::isfinite(speed)||speed<.25||speed>4)throw std::invalid_argument("Invalid replay timing");
        if(!playing_)return;
        position_ms_=std::min(position_ms_+delta_ms*speed,static_cast<double>(recording_.frames().back().elapsed_ms));
        while(index_+1<recording_.frames().size()&&recording_.frames()[index_+1].elapsed_ms<=position_ms_)++index_;
        if(index_+1==recording_.frames().size())playing_=false;
    }
    Snapshot display_snapshot()const{auto s=frame().snapshot;s.process_connected=false;s.captured=std::chrono::steady_clock::now()-std::chrono::milliseconds(frame().source_age_ms);s.status="REPLAY | "+s.status;return s;}
};
}
