import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('profiler', Path(__file__).parents[1] / 'tools/gpu-profiler.py')
profiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(profiler)


class JobsTest(unittest.TestCase):
    def test_a_span_for_each_stage(self):
        jobs = profiler.Jobs()
        self.assertIsNone(jobs.feed(' chirky-host-123 [002] d..1.  12.000100: vc4_submit_cl: dev=0, BCL, seqno=7, 0x0..0x1'))
        self.assertEqual(jobs.feed(' <idle>-0 [003] d.h2.  12.000180: vc4_bcl_end_irq: dev=0, seqno=7'),
                         (12000100, 12000180, profiler.BIN))
        # The renderer takes the job when it is free, from whatever thread the interrupt arrived in.
        self.assertIsNone(jobs.feed(' kworker/u19:0-64805 [003] d.h2.  12.000200: vc4_submit_cl: dev=0, RCL, seqno=7, 0x0..0x1'))
        self.assertEqual(jobs.feed(' <idle>-0 [003] d.h2.  12.000700: vc4_rcl_end_irq: dev=0, seqno=7'),
                         (12000200, 12000700, profiler.RENDER))
        self.assertIsNone(jobs.feed(' <idle>-0 [003] d.h2.  12.000800: vc4_rcl_end_irq: dev=0, seqno=7'))
        self.assertEqual(jobs.pending, {})

    def test_stages_overlap_between_jobs(self):
        jobs = profiler.Jobs()
        jobs.feed(' a-1 [000] ...  5.000000: vc4_submit_cl: dev=0, RCL, seqno=1, 0x0..0x1')
        jobs.feed(' a-1 [000] ...  5.000100: vc4_submit_cl: dev=0, BCL, seqno=2, 0x0..0x1')
        self.assertEqual(jobs.feed(' a-1 [000] ...  5.000300: vc4_bcl_end_irq: dev=0, seqno=2'), (5000100, 5000300, profiler.BIN))
        self.assertEqual(jobs.feed(' a-1 [000] ...  5.000900: vc4_rcl_end_irq: dev=0, seqno=1'), (5000000, 5000900, profiler.RENDER))

    def test_device_isolation_and_unmatched(self):
        jobs = profiler.Jobs()
        jobs.feed(' host-42 [000] ...  1.1: vc4_submit_cl: dev=0, RCL, seqno=1, 0x0..0x1')
        self.assertIsNone(jobs.feed(' idle-0 [001] ...  1.2: vc4_rcl_end_irq: dev=1, seqno=1'))
        self.assertIsNone(jobs.feed(' idle-0 [001] ...  1.25: vc4_bcl_end_irq: dev=0, seqno=1'))
        self.assertEqual(jobs.feed(' idle-0 [001] ...  1.3: vc4_rcl_end_irq: dev=0, seqno=1'), (1100000, 1300000, profiler.RENDER))
        self.assertIsNone(jobs.feed('# comment'))
        self.assertIsNone(jobs.feed(' host-42 [000] ...  1.4: vc4_submit_cl_ioctl: dev=0, bin_cl_size=4, shader_rec_size=8, bo_count=2'))

    def test_format_matches_the_console(self):
        header = (Path(__file__).parents[1] / 'src/platform/linux/profile.h').read_text()
        self.assertIn('#define PROFILE_JOBS %d' % profiler.SLOTS, header)
        self.assertIn('0x%x' % profiler.MAGIC, header.lower())


if __name__ == '__main__':
    unittest.main()
