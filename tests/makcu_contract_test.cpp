// Links a fake C API against the real SDK header. No hardware or vendor binary.
#include "baseline/devices/makcu.hpp"
#include <iostream>
#include <stdexcept>
struct makcu_device { bool connected=false; std::array<bool,5> buttons{}; };
static unsigned releases=0,destroys=0,moves=0;
static bool fail_connect=false,fail_move=false;
extern "C" {
makcu_device_t* makcu_device_create(void) { return new makcu_device; }
void makcu_device_destroy(makcu_device_t* d) { ++destroys; delete d; }
makcu_error_t makcu_connect(makcu_device_t* d,const char*) {
    d->connected=!fail_connect; return fail_connect?MAKCU_ERROR_CONNECTION_FAILED:MAKCU_SUCCESS;
}
void makcu_disconnect(makcu_device_t* d) { d->connected=false; }
bool makcu_is_connected(makcu_device_t* d) { return d->connected; }
const char* makcu_error_string(makcu_error_t) { return "simulated SDK failure"; }
makcu_error_t makcu_mouse_move(makcu_device_t* d,int32_t,int32_t) {
    ++moves; return d->connected && !fail_move?MAKCU_SUCCESS:MAKCU_ERROR_COMMAND_FAILED;
}
makcu_error_t makcu_mouse_down(makcu_device_t* d,makcu_mouse_button_t b) { d->buttons[b]=true; return MAKCU_SUCCESS; }
makcu_error_t makcu_mouse_up(makcu_device_t* d,makcu_mouse_button_t b) { ++releases; d->buttons[b]=false; return MAKCU_SUCCESS; }
makcu_error_t makcu_mouse_button_state(makcu_device_t* d,makcu_mouse_button_t b,bool* v) { *v=d->buttons[b]; return MAKCU_SUCCESS; }
}
#define CHECK(x) do { if(!(x)) throw std::runtime_error(#x); } while(false)
int main() {
    try {
        {
            baseline::MakcuMouse m;
            fail_connect=true; CHECK(!m.connect("COM3")); CHECK(!m.error().empty());
            fail_connect=false; CHECK(m.connect("COM3")); CHECK(m.connected()); CHECK(moves==0);
            CHECK(!m.move(50000,0)); CHECK(moves==0);
            CHECK(m.move(2,-2)); CHECK(moves==1);
            fail_move=true; CHECK(!m.move(1,0)); CHECK(!m.error().empty());
            CHECK(m.down(baseline::Button::Right)); bool pressed=false;
            CHECK(m.state(baseline::Button::Right,pressed)&&pressed);
            CHECK(!m.down(static_cast<baseline::Button>(99)));
        }
        CHECK(releases==1); CHECK(destroys==1);
        std::cout<<"PASS: MAKCU SDK contract, errors, bounds, release-on-destruction\n"; return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
