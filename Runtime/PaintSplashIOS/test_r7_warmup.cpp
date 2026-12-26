#include "CSBoundedWarmup.hpp"
#include <cassert>
#include <iostream>
int main(){
 using csios::warmupContinue;
 assert(!warmupContinue(true,false,1,false,0));
 assert(warmupContinue(true,true,1,false,0));
 assert(warmupContinue(true,true,2,false,4999));
 assert(!warmupContinue(true,true,2,true,1));
 assert(!warmupContinue(true,true,1,false,5000));
 assert(!warmupContinue(true,true,2,false,5000));
 assert(!warmupContinue(false,true,2,false,1));
 assert(!warmupContinue(true,true,0,false,1));
 std::cout<<"PASS cache-gated startup warmup: ready, timeout, inactive and off release policy\n";
}
