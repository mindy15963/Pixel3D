import unittest
import math
import glm
from helper.mixamo import Mixamo
from helper.pose_constraints import constrain_chain, constrain_body
from helper.hand_tracking import palm_basis, FingerRetargeter


class PoseFeatureTests(unittest.TestCase):
    def test_flexion_limit_preserves_lengths(self):
        points = [glm.vec3(0, 0, 0), glm.vec3(1, 0, 0), glm.vec3(0.01, 0.01, 0)]
        a = glm.length(points[1] - points[0])
        b = glm.length(points[2] - points[1])
        constrain_chain(points, 0, 1, 2, 150)
        self.assertAlmostEqual(glm.length(points[1] - points[0]), a, places=5)
        self.assertAlmostEqual(glm.length(points[2] - points[1]), b, places=5)
        u = glm.normalize(points[1] - points[0])
        v = glm.normalize(points[2] - points[1])
        self.assertGreaterEqual(glm.dot(u, v), math.cos(math.radians(150)) - 1e-5)

    def test_missing_landmarks_are_safe(self):
        points = [None] * 26
        self.assertEqual(constrain_body(points), points)

    def test_palm_basis(self):
        basis = palm_basis(glm.vec3(0), glm.vec3(1, 1, 0), glm.vec3(-1, 1, 0))
        self.assertAlmostEqual(glm.determinant(basis), 1, places=5)
        self.assertIsNone(palm_basis(glm.vec3(0), glm.vec3(1), glm.vec3(1)))

    def test_finger_rotation(self):
        def node(name, xyz, children=()):
            return dict(name=name, position=dict(zip('xyz', xyz)),
                        rotation=dict(w=1, x=0, y=0, z=0),
                        scale=dict(x=1, y=1, z=1), child=list(children))
        index = node('LeftHandIndex1', (1, 1, 0), [node('LeftHandIndex2', (0, 1, 0))])
        pinky = node('LeftHandPinky1', (-1, 1, 0))
        retarget = FingerRetargeter(node('LeftHand', (0, 0, 0), [index, pinky]))
        points = [glm.vec3(0) for _ in range(21)]
        points[5], points[17] = glm.vec3(1, 1, 0), glm.vec3(-1, 1, 0)
        points[6] = glm.vec3(1, 1, 1)
        bones = []
        retarget.apply(bones, {'Left': points})
        self.assertTrue(any(b['name'] == 'LeftHandIndex1' for b in bones))


if __name__ == '__main__':
    unittest.main()
