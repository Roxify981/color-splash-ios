#include "CSControlsMailbox.h"
#if defined(PAINTSPLASH_IOS_NATIVE_INPUT)
#include "CSIOSNativeTitlePage.h"
#endif
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <utility>
#include <unordered_set>

namespace {
constexpr size_t maxRequests=64,maxReplies=128,maxPayload=1024*1024;
struct Reply {CSControlsReply metadata;std::string payload;};
struct Box {
 std::mutex mu;
 uint64_t active=0,lastGeneration=0;
 std::deque<CSControlsRequest> requests;
 std::deque<Reply> replies;
 std::unordered_set<uint64_t> seen;
};
Box box;
bool actualPage(uint64_t generation){
#if defined(PAINTSPLASH_IOS_NATIVE_INPUT)
    return cs_native_title_page_active(generation,CS_NATIVE_TITLE_CONTROLS);
#else
    return generation!=0;
#endif
}
bool valid(const CSControlsRequest &q) {
 if(!q.generation || !q.request || q.operation<CS_CM_OPEN || q.operation>CS_CM_CLOSE) return false;
 if(q.operation >= CS_CM_SET_TOUCH && q.operation <= CS_CM_CLEAR_CONTROLLER && q.action>=29)return false;
 if(q.operation==CS_CM_SET_TOUCH && (!std::isfinite(q.x)||!std::isfinite(q.y)||!std::isfinite(q.diameter)
     ||q.x<0||q.x>1||q.y<0||q.y>1||q.diameter<44||q.diameter>96))return false;
 if(q.operation==CS_CM_SELECT_CONTROLLER && (q.controller[36]!='\0'||std::strlen(q.controller)!=36))return false;
 return true;
}
}
extern "C" bool cs_controls_submit(const CSControlsRequest *q){
 if(!q||!valid(*q))return false;
 if(q->operation!=CS_CM_CLOSE&&!actualPage(q->generation))return false;
 std::lock_guard<std::mutex> guard(box.mu);
 if(q->operation==CS_CM_OPEN){
   if(q->generation<=box.lastGeneration)return false;
   box.active=box.lastGeneration=q->generation;
   box.requests.clear();box.replies.clear();box.seen.clear();
 }else if(box.active!=q->generation)return false;
 // IDs are unique within one page, so a capture reply is unambiguous.
 if(box.seen.count(q->request))return false;
 if(q->operation==CS_CM_CLOSE){
   box.active=0;box.requests.clear();box.replies.clear();box.seen.clear();
 }else if(box.requests.size()>=maxRequests||box.seen.size()>=65536)return false;
 box.seen.insert(q->request);box.requests.push_back(*q);
 return true;
}
extern "C" bool cs_controls_take(CSControlsRequest *out){
 if(!out)return false;
 std::lock_guard<std::mutex> guard(box.mu);
 if(box.requests.empty())return false;
 *out=box.requests.front();box.requests.pop_front();return true;
}
extern "C" bool cs_controls_is_active(uint64_t g){
 std::lock_guard<std::mutex> guard(box.mu);return g!=0&&box.active==g&&actualPage(g);
}
extern "C" bool cs_controls_respond(uint64_t g,uint64_t request,uint32_t code,const char *utf8,size_t bytes){
 if(!g||!request||code>CS_CM_CAPTURED||bytes>maxPayload||(!utf8&&bytes))return false;
 std::lock_guard<std::mutex> guard(box.mu);
 if(box.active!=g||!actualPage(g)||!box.seen.count(request)||box.replies.size()>=maxReplies)return false;
 box.replies.push_back({{g,request,code,bytes},std::string(utf8?utf8:"",bytes)});
 return true;
}
extern "C" uint32_t cs_controls_take_reply(CSControlsReply *out,char *payload,size_t capacity){
 if(!out)return CS_CM_EMPTY;
 std::lock_guard<std::mutex> guard(box.mu);
 if(box.replies.empty())return CS_CM_EMPTY;
 const Reply &r=box.replies.front();*out=r.metadata;
 if(capacity<r.payload.size()||(!payload&&!r.payload.empty()))return CS_CM_BUFFER_SMALL;
 if(!r.payload.empty())std::memcpy(payload,r.payload.data(),r.payload.size());
 box.replies.pop_front();return CS_CM_GOT;
}
extern "C" void cs_controls_invalidate(){
 std::lock_guard<std::mutex> guard(box.mu);
 box.active=0;box.requests.clear();box.replies.clear();box.seen.clear();
}
