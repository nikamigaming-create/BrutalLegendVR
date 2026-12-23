import csv
import gzip
import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('perf', Path(__file__).parents[1] / 'scripts/analyze_frame_perf.py')
perf = importlib.util.module_from_spec(spec)
spec.loader.exec_module(perf)


class PerformanceSummaryTests(unittest.TestCase):
    def test_filter_gaps_break_runs_and_repeated_frames_count_delivery(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'frames.csv'
            path.write_text('qpc_s,frame,transaction,mode,draws,activity,frame_ms\n'
                            '1,1,10,1,0,2,15\n1.015,2,10,1,0,2,15\n'
                            '1.030,3,11,1,0,2,15\n1.045,4,12,1,0,1,15\n'
                            '1.060,5,13,1,0,2,15\n1.075,6,14,1,0,2,15\n')
            result=perf.summarize(path,activity=2)
            self.assertEqual(result['longest_over_budget_run'],3)
            self.assertEqual(result['repeated_transaction_frames'],1)
            self.assertEqual(result['fresh_frame_interval_ms']['max'],30)
            self.assertEqual(result['longest_repeat_ms'],15)
    def test_driving_spikes_cannot_hide_in_on_foot_average(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'frames.csv'
            with path.open('w', newline='') as stream:
                writer = csv.writer(stream)
                writer.writerow(['qpc_s', 'frame', 'transaction', 'mode', 'draws', 'activity', 'frame_ms', 'thread_cpu_ms'])
                for i in range(100):
                    writer.writerow([i / 90, i, i + 1, 1, 20, 1, 10, 2])
                for i in range(4):
                    writer.writerow([2 + i / 30, 100 + i, 101 + i, 1, 200, 2, 30, 20])
                writer.writerow([3, 200, 0, 1, 0, 2, 'nan', 0])
            driving = perf.summarize(path, activity=2)
            self.assertEqual(driving['samples'], 4)
            self.assertEqual(driving['over_budget_frames'], 4)
            self.assertEqual(driving['longest_over_budget_run'], 4)
            self.assertEqual(driving['rejected_rows'], 1)
            self.assertEqual(driving['activity_samples']['on_foot'], 0)
            packed = path.with_suffix('.csv.gz')
            with gzip.open(packed, 'wb') as stream:
                stream.write(path.read_bytes())
            self.assertEqual(perf.summarize(packed, activity=2)['metrics'], driving['metrics'])

    def test_unknown_activity_is_not_driving_and_zero_transaction_is_not_gameplay(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'legacy.csv'
            path.write_text('qpc_s,frame,transaction,mode,draws,frame_ms\n1,1,0,0,0,16.67\n')
            self.assertEqual(perf.summarize(path)['new_game_frames'], 0)
            self.assertEqual(perf.summarize(path, activity=2)['samples'], 0)
            with self.assertRaises(ValueError):
                perf.summarize(path, refresh_hz=0)


if __name__ == '__main__':
    unittest.main()
