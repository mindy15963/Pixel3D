#ifndef GLCPP_HAND_RETARGET_HPP
#define GLCPP_HAND_RETARGET_HPP

#include "auto_rig.hpp"
#include <glm/gtc/quaternion.hpp>
#include <utility>

namespace glcpp
{
    inline bool HandBasis(glm::vec3 wrist, glm::vec3 index, glm::vec3 pinky, glm::mat3 &basis)
    {
        glm::vec3 x = index-pinky;
        if (glm::length(x) < 1e-7f) return false;
        x = glm::normalize(x);
        glm::vec3 y = (index+pinky)*.5f-wrist;
        y -= x*glm::dot(x,y);
        if (glm::length(y) < 1e-7f) return false;
        y = glm::normalize(y);
        basis = glm::mat3(x,y,glm::cross(x,y));
        return true;
    }

    inline glm::quat AlignHandDirection(glm::vec3 a, glm::vec3 b)
    {
        a = glm::normalize(a); b = glm::normalize(b);
        float dot = std::clamp(glm::dot(a,b),-1.f,1.f);
        glm::vec3 axis = glm::cross(a,b);
        if (glm::length(axis) < 1e-7f)
        {
            if (dot >= 0) return glm::quat(1,0,0,0);
            axis = glm::cross(a, std::abs(a.x)<.9f ? glm::vec3(1,0,0) : glm::vec3(0,1,0));
        }
        return glm::angleAxis(std::acos(dot), glm::normalize(axis));
    }

    inline glm::quat LimitHandJoint(glm::quat q, float max_angle)
    {
        q = glm::normalize(q);
        if (q.w < 0) q = -q;
        float angle = 2.f * std::acos(std::clamp(q.w, -1.f, 1.f));
        return angle > max_angle
            ? glm::normalize(glm::slerp(glm::quat(1,0,0,0), q, max_angle/angle)) : q;
    }

    inline glm::mat4 LimitAutoRigWristDelta(const std::string &name, const glm::mat4 &delta)
    {
        if (name != "LeftHand" && name != "RightHand") return delta;
        glm::mat3 rotation(delta);
        glm::vec3 scale(glm::length(rotation[0]), glm::length(rotation[1]), glm::length(rotation[2]));
        if (std::min({scale.x, scale.y, scale.z}) < 1e-6f) return delta;
        for (int i=0; i<3; ++i) rotation[i] /= scale[i];
        if (glm::determinant(rotation) < .99f) return delta;
        glm::quat q = LimitHandJoint(glm::quat_cast(rotation), glm::radians(65.f));
        glm::mat4 result = glm::mat4_cast(q);
        for (int i=0; i<3; ++i) result[i] *= scale[i];
        result[3] = delta[3];
        return result;
    }

    // AutoRig bind rotations are identity. Return local delta rotations for
    // the generated finger joints using the same palm-relative convention as MP2MM.
    inline std::vector<std::pair<std::string, glm::quat>> RetargetAutoRigHand(
        const AutoRig &rig, bool left, const std::array<glm::vec3,21> &points)
    {
        std::vector<std::pair<std::string, glm::quat>> result;
        const std::string side = left ? "Left" : "Right";
        auto find = [&](const std::string &name) -> const AutoJoint* {
            for (const auto &j : rig.joints) if (j.name == name) return &j;
            return nullptr;
        };
        const auto *wrist = find(side+"Hand"), *index = find(side+"HandIndex1"), *pinky = find(side+"HandPinky1");
        if (!wrist || !index || !pinky) return result;
        glm::mat3 target, source;
        if (!HandBasis(wrist->position,index->position,pinky->position,target) ||
            !HandBasis(points[0],points[5],points[17],source)) return result;
        glm::mat3 align = target*glm::transpose(source);
        const char *names[] = {"Thumb","Index","Middle","Ring","Pinky"};
        const int starts[] = {1,5,9,13,17};
        for (int finger=0; finger<5; ++finger)
        {
            glm::quat parent(1,0,0,0);
            for (int joint=1; joint<=3; ++joint)
            {
                const auto *bone = find(side+"Hand"+names[finger]+std::to_string(joint));
                if (!bone) break;
                glm::vec3 direction = bone->tip-bone->position;
                int p = starts[finger]+joint-1;
                glm::vec3 target_dir = align*(points[p+1]-points[p]);
                if (glm::length(direction)<1e-7f || glm::length(target_dir)<1e-7f) continue;
                glm::quat correction = AlignHandDirection(parent*glm::normalize(direction),target_dir);
                glm::quat local = glm::normalize(glm::inverse(parent)*correction*parent);
                local = LimitHandJoint(local, glm::radians(finger == 0 ? 55.f : 70.f));
                result.emplace_back(bone->name, local);
                parent = glm::normalize(parent*local);
            }
        }
        return result;
    }
}
#endif
