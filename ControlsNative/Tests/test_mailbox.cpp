#include "CSControlsMailbox.h"
#include <cassert>
#include <cstring>
#include <thread>
#include <cmath>
CSControlsRequest req(uint64_t gen,uint64_t id,uint32_t op){CSControlsRequest q{};q.generation=gen;q.request=id;q.operation=op;return q;}
int main(){
 auto q=req(1,1,CS_CM_SET_TOUCH);assert(!cs_controls_submit(&q));
 q=req(1,1,CS_CM_OPEN);assert(cs_controls_submit(&q));assert(cs_controls_is_active(1));
 assert(!cs_controls_submit(&q));
 CSControlsRequest got{};assert(cs_controls_take(&got)&&got.operation==CS_CM_OPEN);
 q=req(1,2,CS_CM_SET_TOUCH);q.action=28;q.x=.5;q.y=.7;q.diameter=80;assert(cs_controls_submit(&q));
 q=req(1,3,CS_CM_SET_TOUCH);q.action=29;q.x=.1;q.y=.1;q.diameter=50;assert(!cs_controls_submit(&q));
 q.action=28;q.x=NAN;assert(!cs_controls_submit(&q));
 q=req(1,3,CS_CM_CAPTURE_KEY);assert(cs_controls_submit(&q));
 assert(cs_controls_take(&got)&&got.request==2);assert(cs_controls_take(&got)&&got.request==3);
 assert(cs_controls_respond(1,3,CS_CM_PENDING,nullptr,0));
 assert(cs_controls_respond(1,3,CS_CM_CAPTURED,"[ok]",4));
 CSControlsReply r{};char bytes[4]{};
 assert(cs_controls_take_reply(&r,nullptr,0)==CS_CM_GOT&&r.code==CS_CM_PENDING);
 assert(cs_controls_take_reply(&r,bytes,3)==CS_CM_BUFFER_SMALL&&r.bytes==4);
 assert(cs_controls_take_reply(&r,bytes,4)==CS_CM_GOT&&std::memcmp(bytes,"[ok]",4)==0);
 q=req(1,4,CS_CM_CLOSE);assert(cs_controls_submit(&q));assert(!cs_controls_is_active(1));
 assert(!cs_controls_respond(1,3,CS_CM_CAPTURED,"x",1));
 assert(cs_controls_take(&got)&&got.operation==CS_CM_CLOSE);
 q=req(2,1,CS_CM_OPEN);assert(cs_controls_submit(&q));assert(cs_controls_is_active(2));
 assert(cs_controls_take(&got)&&got.generation==2);
 q=req(2,2,CS_CM_SNAPSHOT);assert(cs_controls_submit(&q));
 std::thread ui([]{CSControlsRequest got{};assert(cs_controls_take(&got)&&got.request==2);assert(cs_controls_respond(2,2,CS_CM_OK,"{}",2));});
 ui.join();assert(cs_controls_take_reply(&r,bytes,4)==CS_CM_GOT&&r.generation==2);
 cs_controls_invalidate();assert(!cs_controls_is_active(2));assert(cs_controls_take_reply(&r,bytes,4)==CS_CM_EMPTY);
 q=req(2,3,CS_CM_OPEN);assert(!cs_controls_submit(&q));q=req(3,1,CS_CM_OPEN);assert(cs_controls_submit(&q));
}
