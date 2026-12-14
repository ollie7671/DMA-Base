#pragma once
#include "baseline/devices/input.hpp"
#include <abc_online.h>
#include <cmath>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace baseline {
// ABCurves' "renderer" produces mouse reports, not on-screen ESP graphics.
class AbcurvesModel {
    std::vector<std::uint8_t> bytes_;
    abc_online_model_t native_{};
public:
    explicit AbcurvesModel(std::vector<std::uint8_t> bytes):bytes_(std::move(bytes)) {
        const int result=abc_online_model_init(&native_,bytes_.data(),bytes_.size());
        if(result!=ABC_FIXED_OK) throw std::runtime_error("ABCurves model rejected: "+std::to_string(result));
    }
    AbcurvesModel(const AbcurvesModel&)=delete;
    AbcurvesModel& operator=(const AbcurvesModel&)=delete;
    AbcurvesModel(AbcurvesModel&&)=delete;
    AbcurvesModel& operator=(AbcurvesModel&&)=delete;
    const abc_online_model_t* native() const { return &native_; }
    static std::shared_ptr<const AbcurvesModel> load(const std::string& path) {
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        if(!file || file.tellg()!=static_cast<std::streamoff>(ABC_ONLINE_BLOB_BYTES))
            throw std::runtime_error("ABCurves requires the exact 44,484-byte renderer model: "+path);
        std::vector<std::uint8_t> bytes(ABC_ONLINE_BLOB_BYTES);
        file.seekg(0);
        if(!file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))
            throw std::runtime_error("Cannot read ABCurves model");
        return std::make_shared<const AbcurvesModel>(std::move(bytes));
    }
};

struct MouseReport { std::int16_t dx{},dy{}; };
struct MotionIntent { double dx{},dy{}; }; // native mouse counts for ONE 1ms tick

class AbcurvesMotion {
    // Shared ownership keeps the zero-copy C model and backing blob alive.
    std::shared_ptr<const AbcurvesModel> model_;
    abc_online_renderer_t profile_{}, event_{};
    bool prepared_{},active_{};
    static void checked(int status,const char* stage) {
        if(status!=ABC_FIXED_OK) throw std::runtime_error(std::string("ABCurves ")+stage+" failed: "+std::to_string(status));
    }
public:
    explicit AbcurvesMotion(std::shared_ptr<const AbcurvesModel> model):model_(std::move(model)) {
        if(!model_) throw std::invalid_argument("ABCurves model is missing");
    }
    AbcurvesMotion(const AbcurvesMotion&)=delete;
    AbcurvesMotion& operator=(const AbcurvesMotion&)=delete;
    // One input worker owns each motion instance.
    void prepare(const std::vector<MouseReport>& history) {
        if(active_) throw std::logic_error("Stop the active stream before replacing its profile");
        if(history.size()!=256) throw std::invalid_argument("Provide exactly 256 chronological 1ms mouse reports");
        abc_online_renderer_t candidate{};
        checked(abc_online_reset(&candidate,model_->native()),"profile reset");
        for(const auto r:history) checked(abc_online_observe_raw(&candidate,r.dx,r.dy),"profile observation");
        profile_=candidate; prepared_=true;
    }
    void begin(std::uint64_t seed) {
        if(!prepared_) throw std::logic_error("Prepare a profile before starting a stream");
        if(active_) throw std::logic_error("A stream is already active");
        event_=profile_; checked(abc_online_begin(&event_,seed),"begin"); active_=true;
    }
    void stop() noexcept { active_=false; }
    bool active() const { return active_; }
    static std::int32_t q16(double counts) {
        const double scaled=counts*65536.0;
        if(!std::isfinite(scaled)||scaled<std::numeric_limits<std::int32_t>::min()||scaled>std::numeric_limits<std::int32_t>::max())
            throw std::invalid_argument("Intent is non-finite or outside signed Q16 range");
        return static_cast<std::int32_t>(std::llround(scaled));
    }
    MouseReport step(MotionIntent intent) {
        if(!active_) throw std::logic_error("No active ABCurves stream");
        try {
            const auto x=q16(intent.dx),y=q16(intent.dy);
            abc_fixed_report_t output{};
            checked(abc_online_step(&event_,x,y,&output),"step");
            return {output.dx,output.dy};
        } catch(...) { stop(); throw; }
    }
    // Caller controls timing and calibration. This call neither sleeps nor aims.
    // A failed transport cancels the stream; do not continue a desynchronized plan.
    MouseReport step_and_send(Mouse& mouse,MotionIntent intent) {
        try {
            if(!mouse.connected()) throw std::runtime_error("Mouse transport is disconnected");
            const auto output=step(intent);
            if((output.dx || output.dy) && !mouse.move(output.dx,output.dy))
                throw std::runtime_error("Mouse transport rejected report: "+mouse.error());
            return output;
        } catch(...) { stop(); throw; }
    }
};
}
