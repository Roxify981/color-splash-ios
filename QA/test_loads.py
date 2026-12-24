import unittest
from compare_loads import report

def record(i, variant, seconds, mode="cold"):
    return dict(device="synthetic", title_revision="synthetic", scene="synthetic",cache=mode,
                pair=str(i), variant=variant, seconds_to_playable=str(seconds))

class LoadTests(unittest.TestCase):
    def test_descriptive(self):
        # Both improvement and regression are preserved, never inferred from a cache setting.
        pair=[record(i,v,t,"warm") for i in range(20) for v,t in [("before",1),("after",1.1)]]
        _,n,_,_,_,_,s,w,enough=report(pair)[0]
        self.assertEqual((n,w,enough),(20,0,True)); self.assertAlmostEqual(s,-.1)

    def test_mismatched_cache(self):
        with self.assertRaises(ValueError):
            report([record(1,"before",1),record(1,"after",.5,"warm")])

    def test_duplicate_pairs(self):
        with self.assertRaises(ValueError):
            report([record(1,"before",1),record(1,"before",.5)])

    def test_invalid_time(self):
        with self.assertRaises(ValueError):
            report([record(1,"before",float("nan"))])

    def test_low_sample_count(self):
        self.assertFalse(report([record(1,"before",1),record(1,"after",.5)])[0][-1])
