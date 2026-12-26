from pathlib import Path
import subprocess,tempfile,sys
s=Path(sys.argv[1]).read_text()
a=s.index('unsigned native_save_kind(')
b=s.index('#endif',a)
helpers=s[a:b]
a=s.index('HLE(coreinit, FSWriteFile) {')
b=s.index('HLE(coreinit, FSSetPosFile)',a)
write=s[a:b]
prefix=r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include "CSNativeSaveIO.hpp"
enum FSStatus: int32_t {FS_OK=0,FS_ACCESS_ERROR=-10,FS_MEDIA_ERROR=-17};
struct Cpu{uint32_t args[8]{};int32_t result=0;};
uint32_t arg(Cpu*c,int i){return c->args[i];}
void ret(Cpu*c,uint32_t v){c->result=(int32_t)v;}
void ret_cmd(Cpu*c,uint32_t,uint32_t v){ret(c,v);}
bool cmd_ok(uint32_t v){return v!=0;}
struct BlockingScope{};
struct OpenFile{FILE*f;std::string path;bool failed=false;};
std::unordered_map<uint32_t,OpenFile> g_files;std::mutex g_fs_mutex;
FILE* file(uint32_t h){return g_files.count(h)?g_files[h].f:nullptr;}
std::string guest_path(uint32_t h){return g_files.count(h)?g_files[h].path:"";}
namespace one_picture { std::vector<uint8_t> for_file(const std::string&, const uint8_t*,size_t){return {};} }
namespace platform {void touch(const uint8_t*,size_t){}}
namespace mem {uint8_t buffer[64]{};uint8_t* ptr(uint32_t){return buffer;}}
unsigned lastKind=0,lastStatus=0,lastBytes=0;
extern "C" void cs_ios_save_trace(const char*,unsigned k,unsigned status,unsigned bytes) noexcept {lastKind=k;lastStatus=status;lastBytes=bytes;}
bool failFlush=false;
int fakeFlush(FILE*f){return failFlush?EOF:std::fflush(f);}
#define PAINTSPLASH_TARGET_IOS 1
#define HLE(ns,n) void n(Cpu*c)
'''
suffix=r'''
#undef fflush
int main(int argc,char**argv){
 assert(argc==2);
 std::string root=argv[1],save=root+"/data00.bin",part=save+".part1";
 assert(native_save_directory_ready(root));assert(!native_save_directory_ready(root+"/missing"));
 std::ofstream(save)<<"previous";
 assert(!native_save_directory_ready(save));
 auto content=[&](){std::ifstream f(save,std::ios::binary);return std::string{std::istreambuf_iterator<char>(f),{}};};
 Cpu c{};c.args[0]=1;c.args[1]=1;c.args[2]=64;c.args[3]=1;c.args[4]=3;c.args[5]=1;
 mem::buffer[0]='n';mem::buffer[1]='e';mem::buffer[2]='w';
 FILE*f=fopen(part.c_str(),"wb");assert(f);
 g_files[1]={f,"/vol/save/user/data00.bin",false};FSWriteFile(&c);assert(c.result==3&&!g_files[1].failed&&lastKind==1&&lastStatus==0&&lastBytes==3);
 assert(cs_native_save::closeCommit(f,part,save,g_files[1].failed));assert(content()=="new");
 f=fopen(part.c_str(),"wb");assert(f);g_files[1]={f,"/vol/save/user/data00.bin",false};failFlush=true;
 FSWriteFile(&c);assert(c.result==FS_MEDIA_ERROR&&g_files[1].failed&&lastKind==1&&lastStatus==2&&lastBytes==3);
 assert(!cs_native_save::closeCommit(f,part,save,g_files[1].failed));assert(content()=="new");
 f=fopen((root+"/other").c_str(),"wb");assert(f);g_files[1]={f,"/vol/storage_mlc01/other",false};
 FSWriteFile(&c);assert(c.result==3&&g_files[1].failed);fclose(f);
 std::cout<<"PASS native write success -> close/reopen, flush failure returns error + old save retained, non-save behavior unchanged, directory guard\n";
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'test.cpp').write_text(prefix+helpers+'\n#define fflush fakeFlush\n'+write+suffix)
 inc=Path('Runtime/PaintSplashIOS').resolve()
 subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-unused-variable','-I',str(inc),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test'),td],check=True)
