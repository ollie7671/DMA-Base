#pragma once
#include "baseline/devices/input.hpp"
#include <makcu/makcu_c.h>
#include <stdexcept>

namespace baseline {
// Wraps makcu-cpp's C API; serial protocol is owned by the dependency.
// One input worker owns this object. No direct device access from rendering.
class MakcuMouse final : public Mouse {
    makcu_device_t* device_=makcu_device_create();
    std::array<bool,5> held_{};
    std::string error_;
    static makcu_mouse_button_t native(Button b) {
        switch(b) {
        case Button::Left:return MAKCU_MOUSE_LEFT;
        case Button::Right:return MAKCU_MOUSE_RIGHT;
        case Button::Middle:return MAKCU_MOUSE_MIDDLE;
        case Button::Side1:return MAKCU_MOUSE_SIDE1;
        case Button::Side2:return MAKCU_MOUSE_SIDE2;
        }
        return MAKCU_MOUSE_LEFT;
    }
    bool result(makcu_error_t e) { error_=e==MAKCU_SUCCESS?"":makcu_error_string(e); return e==MAKCU_SUCCESS; }
public:
    MakcuMouse() { if(!device_) throw std::runtime_error("MAKCU device allocation failed"); }
    MakcuMouse(const MakcuMouse&)=delete;
    MakcuMouse& operator=(const MakcuMouse&)=delete;
    ~MakcuMouse() override { disconnect(); makcu_device_destroy(device_); }
    bool connect(const std::string& port) override {
        disconnect(); return result(makcu_connect(device_,port.empty()?nullptr:port.c_str()));
    }
    bool connected() const override { return makcu_is_connected(device_); }
    // Port the device is currently attached to (e.g. "COM5"), or empty when unknown/disconnected.
    std::string port() const {
        makcu_device_info_t info{};
        if(!device_ || makcu_get_device_info(device_,&info)!=MAKCU_SUCCESS) return {};
        return info.port;
    }
    bool move(int x,int y) override {
        if(x < -32768 || x>32767 || y < -32768 || y>32767) { error_="Movement outside SDK range"; return false; }
        return result(makcu_mouse_move(device_,x,y));
    }
    bool down(Button b) override {
        auto i=static_cast<unsigned>(b); if(i>=5) { error_="Invalid button"; return false; }
        // Mark pending before sending: cleanup also covers an ambiguous failure.
        held_[i]=true; return result(makcu_mouse_down(device_,native(b)));
    }
    bool up(Button b) override {
        auto i=static_cast<unsigned>(b); if(i>=5) { error_="Invalid button"; return false; }
        if(!result(makcu_mouse_up(device_,native(b)))) return false;
        held_[i]=false; return true;
    }
    bool state(Button b,bool& pressed) override {
        if(static_cast<unsigned>(b)>=5) { error_="Invalid button"; return false; }
        return result(makcu_mouse_button_state(device_,native(b),&pressed));
    }
    // Cached physical button mask from the SDK button monitor (bit i = button i pressed).
    std::uint8_t get_mask() const {
        uint8_t m=0;
        if(!device_ || makcu_get_button_mask(device_,&m)!=MAKCU_SUCCESS) return 0;
        return m;
    }
    // Latched physical press since the previous call (SDK km.catch_* command, blocking serial
    // round trip up to ~50 ms).  Returns 1 = pressed since last call, 0 = not pressed, -1 = error.
    int catch_press(Button b) {
        uint8_t v=0;
        makcu_error_t e=MAKCU_ERROR_INVALID_PARAMETER;
        switch(b) {
        case Button::Left: e=makcu_catch_mouse_left(device_,&v); break;
        case Button::Right: e=makcu_catch_mouse_right(device_,&v); break;
        case Button::Middle: e=makcu_catch_mouse_middle(device_,&v); break;
        case Button::Side1: e=makcu_catch_mouse_side1(device_,&v); break;
        case Button::Side2: e=makcu_catch_mouse_side2(device_,&v); break;
        }
        if(!result(e)) return -1;
        return v ? 1 : 0;
    }
    void disconnect() noexcept override {
        if(!device_) return;
        for(unsigned i=0;i<held_.size();++i) if(held_[i]) makcu_mouse_up(device_,native(static_cast<Button>(i)));
        held_.fill(false); makcu_disconnect(device_);
    }
    std::string error() const override { return error_; }
};
}
