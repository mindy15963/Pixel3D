import json
from pathlib import Path
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import Mock
import glm
import numpy as np
from helper.hand_tracking import hand_bone_role, FingerRetargeter, HandTracker, serialize_hands
from helper.webcam_recorder import WebcamRecorder


class HandTrackingTests(unittest.TestCase):
    def test_common_bone_names(self):
        for name in ('mixamorig:LeftHandIndex1', 'index_01_l', 'IndexProximal.L'):
            self.assertEqual(hand_bone_role(name), 'lefthandindex1')
        self.assertEqual(hand_bone_role('hand_r'), 'righthand')
        self.assertEqual(hand_bone_role('RightLittleDistal'), 'righthandpinky3')
        self.assertIsNone(hand_bone_role('LeftArm'))

    def test_hand_without_body_is_detected_and_recorded(self):
        points = [SimpleNamespace(x=i / 100, y=0.2, z=0.1) for i in range(21)]
        result = SimpleNamespace(hand_landmarks=[points], hand_world_landmarks=[points],
                                 handedness=[[SimpleNamespace(category_name='Right')]])
        tracker = HandTracker.__new__(HandTracker)
        tracker.task = Mock()
        tracker.task.detect_for_video.return_value = result
        hands = tracker.detect(np.zeros((32, 32, 3), dtype=np.uint8), 0,
                               SimpleNamespace(pose_landmarks=[]))
        self.assertIn('Left', hands)
        with tempfile.TemporaryDirectory() as root:
            output = Path(root) / 'hand.json'
            recorder = WebcamRecorder(Path(root) / 'live', publish=False)
            recorder.start(output, 0)
            recorder.add([], 0, serialize_hands(hands))
            recorder.finish(1)
            data = json.loads(output.read_text(encoding='utf-8'))
            self.assertEqual(len(data['frames'][0]['hands']['Left']), 21)
            self.assertEqual(data['mappedFingerBones'], 0)

    def test_finger_bend_changes_rotation(self):
        def node(name, xyz, children=()):
            return dict(name=name, position=dict(zip('xyz', xyz)), rotation=dict(w=1, x=0, y=0, z=0),
                        scale=dict(x=1, y=1, z=1), child=list(children))
        index = node('index_01_l', (1, 1, 0), [node('index_02_l', (0, 1, 0))])
        pinky = node('pinky_01_l', (-1, 1, 0))
        retarget = FingerRetargeter(node('hand_l', (0, 0, 0), [index, pinky]))
        points = [glm.vec3(0) for _ in range(21)]
        points[5], points[17] = glm.vec3(1, 1, 0), glm.vec3(-1, 1, 0)
        points[6] = glm.vec3(1, 2, 0)
        straight = []
        retarget.apply(straight, {'Left': points})
        points[6] = glm.vec3(1, 1, 1)
        bent = []
        retarget.apply(bent, {'Left': points})
        self.assertNotEqual(straight[0]['rotation'], bent[0]['rotation'])


if __name__ == '__main__':
    unittest.main()
