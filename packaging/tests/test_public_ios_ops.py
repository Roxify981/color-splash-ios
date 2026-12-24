import importlib.util,pathlib,unittest
p=pathlib.Path(__file__).resolve().parents[1]/'check-public-ios-ops.py'
spec=importlib.util.spec_from_file_location('opscheck',p); m=importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
IR='''target triple = "arm64-apple-ios15.0.0"
@g_ppc_mem_base = external local_unnamed_addr global ptr, align 8
declare preserve_mostcc i32 @ppc_entry(ptr, i32)
define void @guest_helper(ptr %cpu) {
  %r = tail call preserve_mostcc i32 @ppc_entry(ptr %cpu, i32 4)
  ret void
}
'''
class PublicOpsCheck(unittest.TestCase):
    def test_device(self): m.verify(IR)
    def test_wrong_target(self):
        for x in ('arm64-apple-ios15.0-simulator','arm64-apple-macosx15.0.0','arm64-apple-ios16.0.0'):
            with self.subTest(x=x),self.assertRaises(ValueError): m.verify(IR.replace('arm64-apple-ios15.0.0',x))
    def test_no_dynamic_base(self):
        with self.assertRaises(ValueError): m.verify(IR.replace('external local_unnamed_addr global ptr','internal global ptr'))
    def test_no_original_calling_convention(self):
        with self.assertRaises(ValueError): m.verify(IR.replace('preserve_mostcc','ccc'))
    def test_no_loader(self):
        with self.assertRaises(ValueError): m.verify(IR+'declare ptr @dlopen(ptr, i32)\n')
if __name__=='__main__':unittest.main()
