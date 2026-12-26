#include "CSSaveTraceFile.hpp"
#include <cassert>
#include <fstream>
#include <iterator>
#include <iostream>
#include <string>
int main(){
 char path[]="/tmp/cs-save-trace-XXXXXX";int fd=mkstemp(path);assert(fd>=0);close(fd);
 assert(csios::appendSaveTrace(path,"launch",0,0,7));
 assert(csios::appendSaveTrace(path,"save-close",0,0,1024));
 assert(csios::appendSaveTrace(path,"launch",0,0,7));
 std::ifstream in(path);std::string rows((std::istreambuf_iterator<char>(in)),{});
 assert(rows=="R7 launch state=0 action=0 value=7\nR7 save-close state=0 action=0 value=1024\nR7 launch state=0 action=0 value=7\n");
 assert(!csios::appendSaveTrace(path,"/private/path",0,0,0));
 for(unsigned i=0;i<2000;i++)assert(csios::appendSaveTrace(path,"save-checkpoint",0,0,i));
 struct stat st{};assert(stat(path,&st)==0&&st.st_size>0&&st.st_size<=32768);
 unlink(path);
 std::cout<<"PASS bounded metadata append, normal reopen continuity, rejects path labels\n";
}
