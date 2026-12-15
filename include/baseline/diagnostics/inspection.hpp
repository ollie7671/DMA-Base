#pragma once
#include "baseline/core/memory.hpp"
#include "json.hpp"
#include <charconv>
#include <cmath>
#include <iomanip>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>

namespace baseline::diagnostics {
using Json=nlohmann::json;
inline Address hex_address(const std::string& text) {
    if(text.empty()||text.size()>18)throw std::invalid_argument("Enter an unsigned hexadecimal address");
    const char* first=text.data();const char* end=first+text.size();
    if(text.size()>2&&text[0]=='0'&&(text[1]=='x'||text[1]=='X'))first+=2;
    Address value=0;auto r=std::from_chars(first,end,value,16);
    if(r.ec!=std::errc{}||r.ptr!=end||r.ptr==first)throw std::invalid_argument("Invalid hexadecimal address");
    return value;
}
inline std::string hex(Address value){std::ostringstream out;out<<"0x"<<std::hex<<std::uppercase<<value;return out.str();}
inline Address checked_address_add(Address a,Address b){if(b>UINT64_MAX-a)throw std::invalid_argument("Address overflow");return a+b;}
enum class ValueType { U32,I32,U64,F32,F64,Vec3F32,Vec3F64,Pointer,Mat4F32,CameraPairF32 };
inline const char* type_name(ValueType type){
    switch(type){case ValueType::U32:return "u32";case ValueType::I32:return "i32";case ValueType::U64:return "u64";case ValueType::F32:return "f32";case ValueType::F64:return "f64";case ValueType::Vec3F32:return "vec3f32";case ValueType::Vec3F64:return "vec3f64";case ValueType::Pointer:return "pointer";case ValueType::Mat4F32:return "mat4f32";case ValueType::CameraPairF32:return "camera_pair_f32";}
    throw std::invalid_argument("Unknown value type");
}
inline ValueType value_type(const std::string& name){for(int i=0;i<10;++i)if(name==type_name(static_cast<ValueType>(i)))return static_cast<ValueType>(i);throw std::invalid_argument("Unknown value type");}
inline std::uint32_t type_size(ValueType type){
    switch(type){case ValueType::U32:case ValueType::I32:case ValueType::F32:return 4;case ValueType::U64:case ValueType::F64:case ValueType::Pointer:return 8;case ValueType::Vec3F32:return 12;case ValueType::Vec3F64:return 24;case ValueType::Mat4F32:return 64;case ValueType::CameraPairF32:return 128;}
    throw std::invalid_argument("Unknown value type");
}
struct Candidate {
    std::string name="candidate",process,module,build,source,notes,evidence,state="suspected";
    bool module_relative=true;
    Address start=0;
    std::vector<Address> offsets;
    ValueType type=ValueType::F32;
};
inline void validate(const Candidate& c){
    if(c.name.empty()||c.name.size()>64||c.process.size()>256||c.module.size()>256||c.build.size()>256||c.source.size()>512||c.notes.size()>4096||c.evidence.size()>4096||c.offsets.size()>8)throw std::invalid_argument("Candidate fields exceed limits");
    if(c.state!="suspected"&&c.state!="validated"&&c.state!="rejected")throw std::invalid_argument("Invalid candidate state");
    if(c.state=="validated"&&c.evidence.empty())throw std::invalid_argument("Record evidence before marking validated");
    type_size(c.type);
}
inline Json encode(const Candidate& c){validate(c);Json offsets=Json::array();for(auto v:c.offsets)offsets.push_back(hex(v));return {{"name",c.name},{"process",c.process},{"module",c.module},{"build",c.build},{"source",c.source},{"notes",c.notes},{"evidence",c.evidence},{"state",c.state},{"module_relative",c.module_relative},{"start",hex(c.start)},{"offsets",offsets},{"type",type_name(c.type)}};}
inline Candidate candidate(const Json& j){
    Candidate c;c.name=j.at("name").get<std::string>();c.process=j.at("process").get<std::string>();c.module=j.at("module").get<std::string>();c.build=j.at("build").get<std::string>();c.source=j.at("source").get<std::string>();c.notes=j.at("notes").get<std::string>();c.evidence=j.at("evidence").get<std::string>();c.state=j.at("state").get<std::string>();c.module_relative=j.at("module_relative").get<bool>();c.start=hex_address(j.at("start").get<std::string>());c.type=value_type(j.at("type").get<std::string>());
    const auto& offsets=j.at("offsets");if(!offsets.is_array()||offsets.size()>8)throw std::invalid_argument("Maximum eight pointer offsets");for(const auto& v:offsets)c.offsets.push_back(hex_address(v.get<std::string>()));validate(c);return c;
}
inline std::vector<Address> parse_offsets(const std::string& text){
    std::vector<Address> out;std::istringstream input(text);std::string item;
    while(input>>item){out.push_back(hex_address(item));if(out.size()>8)throw std::invalid_argument("Maximum eight pointer offsets");}return out;
}
struct Inspection {
    Candidate candidate;
    std::uint64_t session{},request{};
    Address module_base{},resolved{};
    std::vector<Address> dereferenced_at;
    bool read_ok{},value_ok{};
    std::uint32_t requested{},received{};
    std::vector<std::uint8_t> bytes;
    std::string value,error;
    double elapsed_ms{};
    std::chrono::steady_clock::time_point sampled_at=std::chrono::steady_clock::now();
    std::int64_t unix_ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
};
inline Inspection inspect(Backend& backend,Address module_base,const Candidate& c){
    Inspection result;result.candidate=c;result.module_base=module_base;
    auto tick=std::chrono::steady_clock::now();result.unix_ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    try{
        validate(c);Address current=c.module_relative?checked_address_add(module_base,c.start):c.start;
        for(Address offset:c.offsets){
            if(!valid_span(current,8))throw std::runtime_error("Invalid pointer address: "+hex(current));
            result.dereferenced_at.push_back(current);std::vector<Read> reads{{current,8}};backend.read_many(reads,Phase::Diagnostics);
            if(!reads[0].ok())throw std::runtime_error("Pointer read failed at "+hex(current));
            Address pointer=reads[0].value<Address>();if(!valid_span(pointer,1))throw std::runtime_error("Null/invalid pointer at "+hex(current));
            current=checked_address_add(pointer,offset);
        }
        result.resolved=current;result.requested=type_size(c.type);
        if(!valid_span(current,result.requested))throw std::runtime_error("Invalid final address");
        std::vector<Read> reads{{current,result.requested}};backend.read_many(reads,Phase::Diagnostics);auto& r=reads[0];result.received=r.received;
        if(!r.ok())throw std::runtime_error("Incomplete value read ("+std::to_string(r.received)+"/"+std::to_string(r.size)+" bytes)");
        result.read_ok=true;result.bytes=r.data;std::ostringstream value;value<<std::setprecision(17);
        auto floats=[&](auto tag,int count,int columns=0){using T=decltype(tag);for(int i=0;i<count;++i){T v;std::memcpy(&v,r.data.data()+i*sizeof(T),sizeof(T));if(!std::isfinite(v))throw std::runtime_error("Non-finite floating-point value");if(i)value<<(columns&&i%columns==0?"\n":", ");value<<v;}};
        switch(c.type){case ValueType::U32:value<<r.value<std::uint32_t>();break;case ValueType::I32:value<<r.value<std::int32_t>();break;case ValueType::U64:value<<r.value<std::uint64_t>();break;case ValueType::Pointer:value<<hex(r.value<Address>());break;case ValueType::F32:floats(float{},1);break;case ValueType::F64:floats(double{},1);break;case ValueType::Vec3F32:floats(float{},3);break;case ValueType::Vec3F64:floats(double{},3);break;case ValueType::Mat4F32:floats(float{},16,4);break;case ValueType::CameraPairF32:floats(float{},32,4);break;}
        result.value=value.str();result.value_ok=true;
    }catch(const std::exception& e){result.error=e.what();}
    result.elapsed_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-tick).count();return result;
}
inline Json encode(const Inspection& r){Json hops=Json::array();for(auto x:r.dereferenced_at)hops.push_back(hex(x));return {{"candidate",encode(r.candidate)},{"session",r.session},{"request",r.request},{"module_base",hex(r.module_base)},{"resolved",hex(r.resolved)},{"dereferenced_at",hops},{"read_ok",r.read_ok},{"value_ok",r.value_ok},{"requested",r.requested},{"received",r.received},{"bytes",r.bytes},{"value",r.value},{"error",r.error},{"elapsed_ms",r.elapsed_ms},{"unix_ms",r.unix_ms}};}
struct InspectionRequest {Candidate candidate;std::uint64_t session{},id{};};
// One queued request, one in flight. Old-session completions cannot be published.
class InspectionChannel {
    mutable std::mutex mutex_;
    std::uint64_t session_{},next_{};
    bool busy_{};
    std::optional<InspectionRequest> pending_;
    std::shared_ptr<const Inspection> result_;
public:
    void reset(){std::lock_guard<std::mutex> lock(mutex_);++session_;busy_=false;pending_.reset();result_.reset();}
    bool submit(Candidate c){validate(c);std::lock_guard<std::mutex> lock(mutex_);if(busy_)return false;pending_=InspectionRequest{std::move(c),session_,++next_};busy_=true;return true;}
    std::optional<InspectionRequest> take(){std::lock_guard<std::mutex> lock(mutex_);auto result=std::move(pending_);pending_.reset();return result;}
    void complete(const InspectionRequest& request,Inspection result){std::lock_guard<std::mutex> lock(mutex_);if(request.session!=session_||request.id!=next_||!busy_)return;result.session=request.session;result.request=request.id;result_=std::make_shared<const Inspection>(std::move(result));busy_=false;}
    std::shared_ptr<const Inspection> latest()const{std::lock_guard<std::mutex> lock(mutex_);return result_;}
    bool busy()const{std::lock_guard<std::mutex> lock(mutex_);return busy_;}
};
}
