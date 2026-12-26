import unittest
import glm
from helper.gizmo import Gizmo
from helper.model_node import (ModelNode, calc_hip_transform, parent_transform_for,
                               retarget_pose_to_model, CachedPoseRetargeter, calc_transform,
                               pixel3d_json_to_glm_vec, pixel3d_json_to_glm_quat)
from helper.mixamo import Mixamo


class RetargetGeometryTests(unittest.TestCase):
    def test_sibling_deform_joint_inherits_virtual_hip_motion(self):
        hip, spine = ModelNode(), ModelNode()
        hip.name, spine.name = 'HIP', 'spine'
        hip.position = glm.vec3(2, 0, 0)
        spine.position = glm.vec3(0, 1, 0)
        hip.tmp_transform = glm.rotate(glm.mat4(1), 0.7, glm.vec3(0, 0, 1))
        hip.child = [spine]
        def node(name, position, children):
            return {'name': name, 'position': dict(zip('xyz', position)),
                    'rotation': {'w': 1, 'x': 0, 'y': 0, 'z': 0},
                    'scale': {'x': 1, 'y': 1, 'z': 1}, 'child': children}
        root = node('root', (0, 0, 0), [node('HIP', (2, 0, 0), []), node('spine', (2, 1, 0), [])])
        deltas = {b['name']: b for b in retarget_pose_to_model(hip, root)}
        cached = {b['name']: b for b in CachedPoseRetargeter(hip, root)()}
        self.assertEqual(set(deltas), set(cached))
        for name in deltas:
            for field in ('position', 'rotation', 'scale'):
                for axis in deltas[name][field]:
                    self.assertAlmostEqual(deltas[name][field][axis], cached[name][field][axis], places=5)
        def delta_for(name):
            d = deltas[name]
            return calc_transform(pixel3d_json_to_glm_vec(d['position']),
                                  pixel3d_json_to_glm_quat(d['rotation']),
                                  pixel3d_json_to_glm_vec(d['scale']))
        actual = delta_for('root') * glm.translate(glm.mat4(1), glm.vec3(2, 1, 0)) * delta_for('spine')
        expected = hip.get_transform() * hip.tmp_transform * spine.get_transform()
        self.assertLess(glm.length(actual * glm.vec3(0) - expected * glm.vec3(0)), 1e-5)
        # An unmapped attachment under the common ancestor follows the hip.
        attachment = glm.translate(glm.mat4(1), glm.vec3(1, 0, 0))
        self.assertLess(glm.length(delta_for('root') * attachment * glm.vec3(0) -
                                   hip.get_transform() * hip.tmp_transform * glm.inverse(hip.get_transform()) * attachment * glm.vec3(0)), 1e-5)

    def test_parent_transform_includes_root(self):
        child = {'position': {'x': 2, 'y': 0, 'z': 0}, 'rotation': {'w': 1, 'x': 0, 'y': 0, 'z': 0},
                 'scale': {'x': 1, 'y': 1, 'z': 1}, 'child': []}
        root = dict(child, child=[child])
        parent = parent_transform_for(root, child)
        self.assertLess(glm.length(parent * glm.vec3(0) - glm.vec3(2, 0, 0)), 1e-6)

    def test_translation_does_not_change_joint_axes(self):
        transform = glm.translate(glm.mat4(1), glm.vec3(20, 30, 40))
        joint = Gizmo().rotate(transform)
        self.assertLess(glm.length(joint.x - glm.vec3(1, 0, 0)), 1e-6)
        self.assertLess(glm.length(joint.get_local_pos(glm.vec3(21, 30, 40)) - glm.vec3(1, 0, 0)), 1e-6)

    def test_opposite_directions_remain_finite(self):
        rotation = Gizmo._align(glm.vec3(1, 0, 0), glm.vec3(-1, 0, 0))
        result = glm.mat3(rotation) * glm.vec3(1, 0, 0)
        self.assertLess(glm.length(result - glm.vec3(-1, 0, 0)), 1e-5)

    def test_hips_ignore_world_translation(self):
        hips, leg, spine = ModelNode(), ModelNode(), ModelNode()
        hips.position = glm.vec3(10, 20, 30)
        leg.position = glm.vec3(1, 0, 0)
        spine.position = glm.vec3(0, 1, 0)
        points = [glm.vec3(0) for _ in range(26)]
        points[Mixamo.Hips] = glm.vec3(100, 200, 300)
        points[Mixamo.LeftUpLeg] = points[Mixamo.Hips] + leg.position
        points[Mixamo.Spine] = points[Mixamo.Hips] + spine.position
        rotation = calc_hip_transform(points, hips, leg, spine)
        self.assertLess(glm.length(glm.mat3(rotation) * glm.vec3(1, 0, 0) - glm.vec3(1, 0, 0)), 1e-5)


if __name__ == '__main__':
    unittest.main()
