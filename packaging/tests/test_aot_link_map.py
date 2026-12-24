import importlib.util
import pathlib
import tempfile
import unittest
PATH=pathlib.Path(__file__).resolve().parents[1]/"check_aot_link_map.py"
SPEC=importlib.util.spec_from_file_location("mapcheck",PATH)
M=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(M)

class MapTests(unittest.TestCase):
    def fixture(self,directory,*,arch="arm64",drop=None,provider=True):
        root=pathlib.Path(directory)
        archive=root/"real.a"; archive.touch()
        provider_path=str(archive if provider else root/"other.a")
        lines=["# Path: Game.app/Game","# Arch: "+arch,"# Object files:",
               "[ 1] "+provider_path+"(table.o)","# Sections:","# Symbols:"]
        for symbol in sorted(M.TABLES):
            if symbol!=drop: lines.append("0x00000010\t0x8\t[ 1]\t"+symbol)
        if drop:
            lines.extend(["# Dead Stripped Symbols:","<<dead>> 0x8 [ 1] "+drop])
        file=root/"link.map";file.write_text("\n".join(lines))
        return file,archive
    def test_valid(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(M.check(*self.fixture(d)),5)
    def test_dead(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"live"):
                M.check(*self.fixture(d,drop="_g_recomp_imports"))
    def test_wrong_library(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"expected generated archive"):
                M.check(*self.fixture(d,provider=False))
    def test_symlink_lexical_alias(self):
        # On Apple temporary dirs commonly spell /var in one path and
        # /private/var in another. Exercise the same case portably.
        with tempfile.TemporaryDirectory() as d:
            root=pathlib.Path(d);real=root/"physical";real.mkdir();alias=root/"alias";alias.symlink_to(real,target_is_directory=True)
            file,archive=self.fixture(alias)
            self.assertEqual(M.check(file,archive.resolve()),5)
    def test_no_prefix_or_missing_member(self):
        with tempfile.TemporaryDirectory() as d:
            file,archive=self.fixture(d);original=file.read_text()
            for which in (str(archive)+"-other.a(table.o)",str(archive)+"()",str(archive)+"(table.o)garbage",str(archive)+"(../table.o)"):
                file.write_text(original.replace(str(archive)+"(table.o)",which))
                with self.assertRaisesRegex(ValueError,"expected generated archive"):
                    M.check(file,archive)
    def test_wrong_arch(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"arm64"):
                M.check(*self.fixture(d,arch="x86_64"))
if __name__=="__main__": unittest.main()
