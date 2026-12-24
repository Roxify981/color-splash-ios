#include "CSNativeInputBridge.h"
#include "input.h"
#include "battle_marks.h"
#include <string>
#include <cassert>
#include <cmath>

namespace battle_marks {
std::string received;
void set(const std::string &s){received=s;}
}
int main(){
 constexpr auto marks="[J],[K],[I],[U],[Q],[E],[Z],[X],[Backspace],[Enter],,,,,,";
 assert(cs_ps_input_publish_marks(1,marks,std::char_traits<char>::length(marks)));
 assert(cs_ps_input_hardware_prompt());assert(battle_marks::received==marks);
 assert(!cs_ps_input_publish_marks(1,"bad",3));assert(cs_ps_input_hardware_prompt());
 const std::string touch(15,',');
 assert(cs_ps_input_publish_marks(0,touch.data(),touch.size()));assert(!cs_ps_input_hardware_prompt());
 assert(!cs_ps_input_publish_marks(3,touch.data(),touch.size()));
 cs_ps_input_enable(true);cs_ps_input_mask(1u); // host A
 cs_ps_input_touch_normalized(true,.2f,.75f);
 auto s=input::read();assert(s.touch && s.buttons==input::kA && std::fabs(s.tx-.2f)<1e-6f && std::fabs(s.ty-.75f)<1e-6f);
 cs_ps_input_touch_normalized(false,0,0);assert(!input::read().touch);
 cs_ps_input_touch_normalized(true,.2f,.3f);
 cs_ps_input_touch_normalized(true,1,.3f); // outside normalized logical extent
 assert(!input::read().touch); // invalidation never replays prior unpolled tap
 cs_ps_input_touch_normalized(true,.2f,.3f);cs_ps_input_touch_normalized(false,0,0);
 assert(input::read().touch);assert(!input::read().touch);
 cs_ps_input_enable(false);assert(!input::read().touch && !input::read().buttons);
}
