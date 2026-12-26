import json
from pathlib import Path
import tempfile
import unittest
from helper.webcam_recorder import WebcamRecorder


class WebcamRecorderTests(unittest.TestCase):
    def test_elapsed_time_and_sparse_frames(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            recorder = WebcamRecorder(root / 'live')
            output = root / '녹화.json'
            recorder.start(output, 100)
            recorder.add([{'name': 'Hips', 'value': 1}], 100.5)
            recorder.add([{'name': 'Hips', 'value': 2}], 102.1)
            recorder.finish(105)
            data = json.loads(output.read_text(encoding='utf-8'))
            self.assertEqual(data['duration'], 150)
            self.assertEqual(data['ticksPerSecond'], 30)
            self.assertEqual([f['time'] for f in data['frames']], [0, 15, 63, 149])
            self.assertEqual((root / 'live' / 'recording.ready').read_text(encoding='utf-8'), str(output.resolve()))
            self.assertEqual(list((root / 'live').glob('*.json')), [])
            self.assertEqual(list(root.glob('*.json')), [output])
            self.assertEqual(list(root.rglob('*.tmp')), [])
            self.assertFalse(recorder.active)

    def test_no_pose_does_not_replace_existing_output(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            output = root / 'existing.json'
            output.write_text('original', encoding='utf-8')
            recorder = WebcamRecorder(root / 'live')
            recorder.start(output, 10)
            with self.assertRaises(ValueError):
                recorder.finish(15)
            self.assertEqual(output.read_text(encoding='utf-8'), 'original')
            self.assertFalse((root / 'live' / 'recording.ready').exists())
            self.assertFalse(recorder.active)

    def test_standalone_does_not_publish_or_duplicate(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            recorder = WebcamRecorder(root / 'live', publish=False)
            recorder.start(root / 'out.json', 0)
            recorder.add([{'name': 'A'}], 0)
            recorder.finish(1)
            self.assertEqual(list((root / 'live').iterdir()), [])
            self.assertEqual(list(root.glob('*.json')), [root / 'out.json'])

    def test_duplicate_ticks_are_skipped(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            recorder = WebcamRecorder(root / 'live')
            recorder.start(root / 'out.json', 0)
            recorder.add([{'name': 'A'}], 0)
            recorder.add([{'name': 'B'}], 0.01)
            recorder.finish(0.1)
            data = json.loads((root / 'out.json').read_text())
            self.assertEqual([f['time'] for f in data['frames']], [0, 2])


if __name__ == '__main__':
    unittest.main()
