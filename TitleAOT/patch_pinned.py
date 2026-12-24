#!/usr/bin/env python3
"""Patch an isolated clean checkout of the pinned PUBLIC runtime (not a title dump)."""
import argparse,hashlib,pathlib,sys
PIN="c0ccf4b74c224f4e2957e64863a008fbdd6612cc"
FILES={
"runtime/src/recomp/target.h":"a51e74f18e5617cb620a30daab76277c7f3d1fa1acad2b8b93de3252ceda5094",
"runtime/src/recomp/compile.h":"66743910c3278a8168ffdfdaa08600fb91ef6bf415de078a99c282335efda067",
"runtime/src/recomp/emit.cpp":"5ef8bbeb438868da8b89b7630cec6132c0c8fde65a18d35773894053ac819959",
"runtime/src/recomp/codegen.cpp":"757e2f3c012c850a97e3f09ac63afa44c97166784ab117fc0ca3e7ab36d491f6",
"runtime/src/recomp/compile.cpp":"08b6b3838b876842be98358423b953a7e3999ede1e0409b5ab922202f56d65f6",
"runtime/tools/recomp_llvm.cpp":"f8bcba3c9d6bde21f321a25dd267906605137e8c295441e22ecae9fbc89e7c45",
"runtime/include/ppc.h":"758db6a44daab6f94657fa72038c6050cf4c9f4838af7279a1df29fc56a3f835",
"runtime/src/desktop/main.cpp":"c608e1164758b1d0c40930e2c1bb61892b33af71bd581d69261809bcc8e8e55d",
"cmake/recomp_inputs.cmake":"9aa1c8730bc74eeaad150324e8310625cc91ace8bc7010e61146eb73f612e3a1",
}
def patch(root):
    texts={}
    for rel,sha in FILES.items():
        p=root/rel
        if p.is_symlink() or hashlib.sha256(p.read_bytes()).hexdigest()!=sha:
            raise ValueError(f"pinned byte hash mismatch: {rel}")
        texts[rel]=p.read_text()
    def replace(rel,old,new):
        s=texts[rel]
        if s.count(old)!=1:raise ValueError(f"patch anchor mismatch: {rel}")
        texts[rel]=s.replace(old,new)
    replace("runtime/src/recomp/target.h",'#elif defined(PAINTSPLASH_TARGET_MACOS)',
            '#elif defined(PAINTSPLASH_TARGET_IOS)\nconstexpr const char* kTargetTriple = "arm64-apple-ios15.0";\n#elif defined(PAINTSPLASH_TARGET_MACOS)')
    replace("runtime/include/ppc.h",'#if defined(__ANDROID__) || (defined(__linux__) && defined(__aarch64__))',
            '#if defined(PAINTSPLASH_TARGET_IOS)\nextern uint8_t* g_ppc_mem_base;\n#define PPC_MEM_BASE (g_ppc_mem_base)\n#elif defined(__ANDROID__) || (defined(__linux__) && defined(__aarch64__))')
    replace("cmake/recomp_inputs.cmake",'else()\n  set(RECOMP_LLVM_TARGET aarch64codegen','''elseif(PAINTSPLASH_RECOMP_TARGET STREQUAL "ios-arm64")
  set(RECOMP_LLVM_TARGET aarch64codegen aarch64desc aarch64info)
  set(RECOMP_TARGET_DEFINE PAINTSPLASH_TARGET_IOS=1)
  set(RECOMP_OPS_FLAGS --target=arm64-apple-ios15.0 -DPAINTSPLASH_TARGET_IOS=1)
else()
  set(RECOMP_LLVM_TARGET aarch64codegen''')
    replace("runtime/src/recomp/emit.cpp",'#include <llvm/IR/Module.h>', '#include <llvm/IR/Module.h>\n#ifdef PAINTSPLASH_TARGET_IOS\n#include <llvm/TargetParser/Triple.h>\n#endif')
    replace("runtime/src/recomp/emit.cpp",'    m->setModuleIdentifier(name);', '''#ifdef PAINTSPLASH_TARGET_IOS
    const llvm::Triple t(m->getTargetTriple());
    const auto* base=m->getGlobalVariable("g_ppc_mem_base");
    if(t.getArch()!=llvm::Triple::aarch64 || t.getOS()!=llvm::Triple::IOS ||
       t.isSimulatorEnvironment() || t.getEnvironment()==llvm::Triple::MacABI ||
       t.getOSVersion()!=llvm::VersionTuple(15,0) || !base || !base->isDeclaration()) {
       err="ops bitcode must target baseline iPhoneOS 15.0 and reference dynamic guest memory base";
       return nullptr;
    }
#endif
    m->setModuleIdentifier(name);''')
    replace("runtime/src/recomp/codegen.cpp",'#ifdef PAINTSPLASH_TARGET_MACOS\n    to.MCOptions.EmitDwarfUnwind',
            '#if defined(PAINTSPLASH_TARGET_MACOS) || defined(PAINTSPLASH_TARGET_IOS)\n    to.MCOptions.EmitDwarfUnwind')
    replace("runtime/src/recomp/compile.h",'    std::string rpxPath;', '    std::string aotManifestPath; // offline iOS only\n    std::string rpxPath;')
    replace("runtime/src/recomp/compile.cpp",'#include "target.h"', '#include "target.h"\n#ifdef PAINTSPLASH_TARGET_IOS\n#include "cs_aot_manifest.h"\n#endif')
    replace("runtime/src/recomp/compile.cpp",'    if (!prog.load(opt.rpxPath, err)) return false;', '''    if (!prog.load(opt.rpxPath, err)) return false;
#ifdef PAINTSPLASH_TARGET_IOS
    const auto* knownBuild=gameid::by_sha256(prog.sha256);
    if(!knownBuild || knownBuild->entry!=prog.entry) {
        err="offline iOS AOT requires an exact supported RPX SHA and entry point";
        return false;
    }
#endif''')
    replace("runtime/src/recomp/compile.cpp",'    return !failed;\n}', '''#ifdef PAINTSPLASH_TARGET_IOS
    if(!failed && !opt.aotManifestPath.empty()) {
        if(res.unhandled) { err="AOT includes unhandled instructions; stop before packaging"; return false; }
        if(!cs_aot_emit_manifest(prog,objects,opt.aotManifestPath,err))return false;
    }
#endif
    return !failed;
}''')
    replace("runtime/tools/recomp_llvm.cpp",'#include "recomp/compile.h"', '''#include "recomp/compile.h"
#ifdef PAINTSPLASH_TARGET_IOS
#include "recomp/cs_aot_patch.h"
#include "../src/gameid.h"
#include <filesystem>
#endif''')
    replace("runtime/tools/recomp_llvm.cpp",'    recomp::CompileResult res;', '''#ifdef PAINTSPLASH_TARGET_IOS
    // Reviewed offline snapshot of the exact built-in patch configuration,
    // generated on the host without running guest code. No runtime mods here.
    if(argc != 8){fprintf(stderr,"iOS requires RPX OPS_BC HOOKS_DIR EMPTY_OUTDIR WORK JOBS TRUSTED_BUILTIN_SNAPSHOT\\n");return 2;}
    if(opt.opsBitcode.empty() || opt.hooksText.empty()){fprintf(stderr,"missing bitcode/hooks\\n");return 2;}
    std::error_code ec;
    if(std::filesystem::exists(opt.outDir,ec) && !std::filesystem::is_empty(opt.outDir,ec)){
        fprintf(stderr,"use a fresh empty output directory\\n");return 2;
    }
    if(ec){fprintf(stderr,"cannot inspect output directory\\n");return 2;}
    recomp::CodePatch patch;
    std::string patchError;
    if(!recomp::cs_aot_read_patch(argv[7],patch,patchError)){fprintf(stderr,"%s\\n",patchError.c_str());return 2;}
    recomp::set_code_patch(&patch);
    opt.aotManifestPath=opt.outDir+"/cs-aot-manifest.txt";
    opt.baseKey="ios-arm64-15.0 c0ccf4b74c224f4e2957e64863a008fbdd6612cc "+patch.key+
        gameid::sha256_hex((const uint8_t*)opt.opsBitcode.data(),opt.opsBitcode.size())+
        gameid::sha256_hex((const uint8_t*)opt.hooksText.data(),opt.hooksText.size());
#endif
    recomp::CompileResult res;''')
    replace("runtime/src/desktop/main.cpp",'#include "../recomp/loader.h"', '#include "../recomp/loader.h"\n#include "../recomp/cs_aot_patch.h"')
    replace("runtime/src/desktop/main.cpp",'int run(int argc, char** argv) {', '''int run(int argc, char** argv) {
#if defined(__linux__) || defined(__APPLE__)
    // Offline host-only export: trusted builtins, no user code mods, no runtime
    // boot or guest memory initialization. The static loader verifies its digest.
    if(argc==7 && !strcmp(argv[1],"--export-ios-builtins")) {
        std::string game=argv[2], packsDir=argv[3], out=argv[4];
        std::error_code ec;
        if(std::filesystem::is_symlink(packsDir,ec) || ec ||
           !std::filesystem::is_directory(packsDir,ec) || ec ||
           !std::filesystem::is_empty(packsDir,ec) || ec ||
           std::filesystem::exists(out,ec) || ec) return fail("require empty private pack directory and fresh snapshot path");
        const std::string hash=gameid::sha256_file(gameid::game_rpx_path(game));
        const auto* build=gameid::by_sha256(hash);
        release::Id actual;
        if(!build || !gameid::select(hash,build->entry) ||
           !release::of_title(gameid::title_id(game),actual) ||
           gameid::dump_release(build->releaseId,gameid::title_id(game))!=actual ||
           (strcmp(argv[5],"0") && strcmp(argv[5],"1")) ||
           (strcmp(argv[6],"0") && strcmp(argv[6],"1")))
            return fail("unsupported title identity or invalid fixed builtin flags");
        if(setenv("PAINTSPLASH_CS_TASK_PERF",argv[5],1) || setenv("PAINTSPLASH_SKIP_FADE",argv[6],1))
            return fail("cannot set fixed built-in patch flags");
        config::packs_dir=packsDir;
        packs::init(game);
        const auto* patch=recomp::code_patch();
        std::string err;
        if(!patch || patch->writes.empty()) return fail("no valid title-specific builtin patch snapshot");
        if(!recomp::cs_aot_write_patch(patch,out,err)) return fail(err);
        return 0;
    }
#endif''')
    # Validate every anchor/new destination before writing any file.
    payload=pathlib.Path(__file__).parent/"payload"
    additions={f"runtime/src/recomp/{name}":(payload/name).read_text()
               for name in ("cs_aot_patch.h","cs_aot_manifest.h","cs_ios_static_loader.cpp")}
    for rel in additions:
        if (root/rel).exists():raise ValueError(f"destination exists: {rel}")
    texts.update(additions)
    for rel,text in texts.items():
        (root/rel).write_text(text)
    print(f"Patched {len(texts)} reviewed host/runtime files from {PIN}; no game files opened.")
if __name__=="__main__":
    parser=argparse.ArgumentParser();parser.add_argument("repo",type=pathlib.Path)
    args=parser.parse_args()
    try:patch(args.repo.resolve(strict=True))
    except (OSError,ValueError) as e:sys.exit(str(e))
