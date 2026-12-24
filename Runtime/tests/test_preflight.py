import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1])); import title_preflight as p

class Preflight(unittest.TestCase):
    def test_profiles(self):
        for tid,(region,version,digest) in p.PROFILES.items():
            self.assertEqual(p.match(tid,version,digest)['region'],region)
            self.assertEqual(p.match(tid,version,digest)['status'],'known_executable_and_title_metadata')
            self.assertEqual(p.match(tid,version,'x')['status'],'unmatched_executable')
            self.assertEqual(p.match(tid,version+1,digest)['status'],'unverified_revision')
        self.assertEqual(p.match('wrong',0,'x')['status'],'unsupported_title_id')
    def test_tree(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d); self.assertEqual(p.inspect(root)['status'],'missing_inputs')
            (root/'x.wua').write_bytes(b'fixture');self.assertEqual(p.inspect(root/'x.wua')['status'],'archive_not_inspected')
            for sub in ('code','content','meta'): (root/sub).mkdir()
            (root/'code/main.rpx').write_bytes(b'fixture executable'); (root/'meta/meta.xml').write_text('<menu><title_id>000500001f600a00</title_id><title_version>16</title_version></menu>')
            self.assertEqual(p.inspect(root)['status'],'empty_content')
            (root/'content/synthetic').write_bytes(b'x');self.assertEqual(p.inspect(root)['status'],'unmatched_executable')

if __name__=='__main__': unittest.main()
