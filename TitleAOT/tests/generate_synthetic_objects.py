"""Use the previous original LLVM C-API smoke helper, not any game data."""
import hashlib,pathlib,runpy,sys
assert len(sys.argv)==3
helper=pathlib.Path(sys.argv[1]).resolve()
out=pathlib.Path(sys.argv[2]).resolve();out.mkdir(parents=True,exist_ok=True)
sys.argv=[str(helper),str(out/"prior-smoke")]
ns=runpy.run_path(str(helper))
emit=ns["object_bytes"]
ir=b"""
@g_ppc_mem_base = external global ptr
declare void @imp_fake_Add(ptr)
define void @f_00009000(ptr %p) {
entry:
  %base=load ptr, ptr @g_ppc_mem_base
  %b=load i8, ptr %base
  %v=zext i8 %b to i32
  %old=load i32, ptr %p
  %new=add i32 %old,%v
  store i32 %new,ptr %p
  ret void
}
define void @f_E00002000(ptr %p) {
entry:
  call void @f_00009000(ptr %p)
  call void @imp_fake_Add(ptr %p)
  ret void
}
"""
ios=emit(ir,b"arm64-apple-ios15.0","AArch64")
obj="m_"+"0"*40+"_"+hashlib.sha1(ios).hexdigest()[:16]+".o"
(out/obj).write_bytes(ios)
(out/"synthetic.host.o").write_bytes(emit(ir,b"x86_64-unknown-linux-gnu","X86"))
(out/"object_name.txt").write_text(obj)
print("Created original synthetic iPhoneOS object "+obj)
