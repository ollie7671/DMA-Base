#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace baseline {
enum class Button : unsigned { Left, Right, Middle, Side1, Side2 };
class Mouse {
public:
    virtual ~Mouse()=default;
    virtual bool connect(const std::string& port)=0;
    virtual bool connected() const=0;
    virtual bool move(int x,int y)=0;
    virtual bool down(Button)=0;
    virtual bool up(Button)=0;
    virtual bool state(Button,bool& pressed)=0;
    virtual void disconnect() noexcept=0;
    virtual std::string error() const=0;
};
// Tests and ESP demos use this implementation; no physical mouse commands.
class DryRunMouse final : public Mouse {
    bool connected_{};
    std::array<bool,5> buttons_{};
public:
    std::vector<std::string> events;
    bool connect(const std::string&) override { connected_=true; events.push_back("connect"); return true; }
    bool connected() const override { return connected_; }
    bool move(int x,int y) override {
        if(!connected_ || x < -32768 || x>32767 || y < -32768 || y>32767) return false;
        events.push_back("move "+std::to_string(x)+" "+std::to_string(y)); return true;
    }
    bool down(Button b) override { return set(b,true); }
    bool up(Button b) override { return set(b,false); }
    bool state(Button b,bool& pressed) override {
        auto i=static_cast<unsigned>(b); if(!connected_ || i>=5) return false;
        pressed=buttons_[i]; return true;
    }
    void disconnect() noexcept override { connected_=false; buttons_.fill(false); }
    std::string error() const override { return connected_?"":"Disconnected"; }
private:
    bool set(Button b,bool value) {
        auto i=static_cast<unsigned>(b); if(!connected_ || i>=5) return false;
        buttons_[i]=value; events.push_back(value?"down":"up"); return true;
    }
};
}
