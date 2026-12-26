import unittest
import math
import glm
from helper.mixamo import Mixamo
from helper.model_node import ModelNode


class ArmRetargetTests(unittest.TestCase):
    def test_limited_twist_preserves_arm_direction(self):
        source = glm.vec3(1, 0, 0)
        target = glm.normalize(glm.vec3(1, 1, 0))
        rotation = ModelNode._world_rotation(glm.mat4(1), source, target,
                    glm.vec3(0, 0, -1), glm.vec3(0, 0, 1), math.radians(60))
        self.assertGreater(glm.dot(glm.normalize(glm.mat3(rotation)*source), target), .9999)
        swing = ModelNode._world_rotation(glm.mat4(1), source, target)
        relative = glm.inverse(swing)*rotation
        angle = 2*math.acos(min(1, abs(glm.quat_cast(glm.mat3(relative)).w)))
        self.assertLessEqual(angle, math.radians(60) + 1e-5)

    def test_bent_arm_reaches_wrist_without_stretch(self):
        arm, fore, hand = ModelNode(), ModelNode(), ModelNode()
        arm.role_name, fore.role_name, hand.role_name = 'LeftArm', 'LeftForeArm', 'LeftHand'
        fore.position, hand.position = glm.vec3(.17, 0, 0), glm.vec3(.13, 0, 0)
        arm.child, fore.child = [fore], [hand]
        points = [None]*26
        points[Mixamo.LeftArm] = glm.vec3(.13, .77, 0)
        points[Mixamo.LeftForeArm] = glm.vec3(.22, .65, -.05)
        points[Mixamo.LeftHand] = glm.vec3(.02, .82, .16)
        mapping = {name: int(getattr(Mixamo, name)) for name in ('LeftArm', 'LeftForeArm', 'LeftHand')}
        arm.calc_animation(points, mapping)
        a = arm.get_transform()*arm.tmp_transform
        b = a*fore.get_transform()*fore.tmp_transform
        wrist = glm.vec3((b*hand.get_transform())[3])
        elbow = glm.vec3((a*fore.get_transform())[3])
        self.assertAlmostEqual(glm.length(elbow), .17, places=5)
        self.assertAlmostEqual(glm.length(wrist-elbow), .13, places=5)
        desired = glm.normalize(points[Mixamo.LeftHand]-points[Mixamo.LeftArm])
        self.assertGreater(glm.dot(glm.normalize(wrist), desired), .9999)

    def test_palm_rotation_uses_all_three_points(self):
        frame = ModelNode._palm_frame(glm.vec3(0), glm.vec3(1,1,0), glm.vec3(-1,1,0))
        self.assertAlmostEqual(glm.determinant(frame), 1, places=5)
        self.assertIsNone(ModelNode._palm_frame(glm.vec3(0), glm.vec3(1), glm.vec3(1)))


if __name__ == '__main__':
    unittest.main()
