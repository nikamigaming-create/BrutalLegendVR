#include "../src/camera/world_presentation_owner.h"
#include "../src/diagnostics/xr_render_wait.h"
#include "../src/camera/completed_world_tail.h"
#include <cstdio>
#include <cstdlib>
static void check(bool ok,const char* message) {if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
int main() {
    BLVR::CompletedWorldTail tail;
    check(!tail.consume(1,2,3),"unpublished world must run native tail");
    tail.published(1,2,3);
    check(tail.consume(1,2,3)&&!tail.consume(1,2,3),"complete stereo tail consumed only once");
    tail.published(1,2,3);
    check(!tail.consume(1,9,3)&&!tail.consume(1,2,3),"unrelated scene invalidates completion");
    tail.published(1,2,3);
    check(!tail.consume(9,2,3),"unrelated renderer keeps native tail");
    tail.published(1,2,3);
    check(!tail.consume(1,2,4),"old source cannot suppress new world work");
    tail.published(1,2,3);tail.clear();
    check(!tail.consume(1,2,3),"failed next stereo pair invalidates completion");
    BLVR::WorldPresentationOwner owner;
    check(!owner.auxiliary(7,100,true,false),"startup has no world owner");
    check(!owner.owns(7,100),"startup cannot pace a render queue");
    owner.published(7,100);
    check(!owner.auxiliary(7,101,true,false),"world Present must advance XR");
    check(owner.owns(7,101)&&!owner.owns(9,101)&&!owner.owns(7,350),"only fresh world owner may pace queue");
    check(owner.auxiliary(9,101,true,false),"frontend Present must not advance world XR");
    check(!owner.auxiliary(9,101,false,false),"loading must publish its own UI");
    check(!owner.auxiliary(9,101,true,true),"cinematic must publish its own UI");
    check(!owner.auxiliary(9,350,true,false),"stopped world must release presentation");
    check(!owner.auxiliary(9,99,true,false),"clock reset cannot retain ownership");
    owner.published(9,400);
    check(!owner.auxiliary(9,401,true,false)&&owner.auxiliary(7,401,true,false),"new render thread must take ownership");
    using BLVR::xr_render_wait::ShouldPoll;
    using BLVR::xr_render_wait::IsNewPose;
    check(IsNewPose(1,2,1,1,true),"new coherent pose may pace render");
    check(!IsNewPose(1,2,1,2,true)&&!IsNewPose(1,1,1,2,true),"coalesced or out-of-order event cannot pace");
    check(IsNewPose(2,1,1,99,true),"restarted producer has a new epoch");
    check(!IsNewPose(1,3,1,2,false)&&!IsNewPose(0,3,1,2,true)&&!IsNewPose(1,0,1,2,true),"invalid/stopped publications cannot pace");
    check(ShouldPoll(0x2d6b07,10,110,100,true),"paced world queue can poll");
    check(!ShouldPoll(0x2d6b07,10,110,100,false)&&!ShouldPoll(0x2d6b07,10,110,0,true),"opt-in and successful pacing required");
    check(!ShouldPoll(0x2d6b07,10,150,100,true)&&!ShouldPoll(0x2d6b07,10,99,100,true),"expired or reset clock restores native wait");
    check(!ShouldPoll(0x2d6b08,10,110,100,true)&&!ShouldPoll(0x2d6b07,100,110,100,true),"unrelated waits remain native");
    std::puts("PASS: world/frontend Present ownership, loading/cinematic fallback, expiry and thread handoff");
}
