#ifndef GLCPP_AUTO_RIG_HPP
#define GLCPP_AUTO_RIG_HPP

#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include <limits>

namespace glcpp
{
    // Approximate Y-up, front-+Z humanoid rig for unskinned T-pose meshes.
    struct AutoJoint
    {
        std::string name;
        int parent;
        glm::vec3 position, tip;
        int bone_id{-1};
        int finger_group{-1};
    };

    class AutoRig
    {
    public:
        std::vector<AutoJoint> joints;
        float height{0};
        glm::vec3 origin{0};

        void create(glm::vec3 low, glm::vec3 high, const std::vector<glm::vec3> &vertices = {})
        {
            joints.clear();
            height = high.y - low.y;
            const glm::vec3 center((low.x + high.x) * .5f, low.y, (low.z + high.z) * .5f);
            origin = center;
            auto point = [&](float x, float y, float z = 0.0f) {
                return center + height * glm::vec3(x, y, z);
            };
            auto add = [&](const std::string &name, int parent, glm::vec3 p, glm::vec3 tip) {
                joints.push_back({name, parent, p, tip, -1});
                return static_cast<int>(joints.size()) - 1;
            };
            int hips = add("Hips", -1, point(0,.50f), point(0,.57f));
            int spine = add("Spine", hips, point(0,.57f), point(0,.64f));
            int spine1 = add("Spine1", spine, point(0,.64f), point(0,.71f));
            int chest = add("Spine2", spine1, point(0,.71f), point(0,.80f));
            int neck = add("Neck", chest, point(0,.80f), point(0,.85f));
            add("Head", neck, point(0,.85f), point(0,.99f));
            for (int side : {1, -1})
            {
                const std::string s = side > 0 ? "Left" : "Right";
                float d = static_cast<float>(side);
                int shoulder = add(s+"Shoulder", chest, point(d*.035f,.77f), point(d*.13f,.77f));
                int arm = add(s+"Arm", shoulder, point(d*.13f,.77f), point(d*.30f,.77f));
                int forearm = add(s+"ForeArm", arm, point(d*.30f,.77f), point(d*.43f,.77f));
                int hand = add(s+"Hand", forearm, point(d*.43f,.77f), point(d*.455f,.77f));
                int thigh = add(s+"UpLeg", hips, point(d*.065f,.49f), point(d*.065f,.25f));
                int shin = add(s+"Leg", thigh, point(d*.065f,.25f), point(d*.065f,.06f));
                int foot = add(s+"Foot", shin, point(d*.065f,.06f), point(d*.065f,.025f,.075f));
                add(s+"ToeBase", foot, point(d*.065f,.025f,.075f), point(d*.065f,.02f,.105f));
                // Estimate the palm plane and digit spread from the outer T-pose
                // vertices. Coordinates are in the same model space as skin weights.
                const float cx = (low.x + high.x) * .5f;
                const float extent = side > 0 ? high.x-cx : cx-low.x;
                std::vector<float> depths, thumb_depths;
                for (const auto &v : vertices)
                {
                    float x = d*(v.x-cx);
                    if (x > extent-height*.035f && x < extent-height*.015f)
                        depths.push_back(v.z);
                    if (x > extent-height*.070f && x < extent-height*.030f)
                        thumb_depths.push_back(v.z);
                }
                if (depths.size() < 8 || thumb_depths.size() < 8) continue;
                auto percentile = [](std::vector<float> values, float q) {
                    std::sort(values.begin(), values.end());
                    return values[static_cast<size_t>(q*(values.size()-1))];
                };
                float zlo = percentile(depths,.05f), zhi = percentile(depths,.95f);
                if (zhi-zlo < height*.012f || zhi-zlo > height*.12f) continue;
                float palm_z = (zlo+zhi)*.5f;
                float thumb_lo = percentile(thumb_depths,.02f), thumb_hi = percentile(thumb_depths,.98f);
                float toward = (thumb_hi-zhi >= zlo-thumb_lo) ? 1.f : -1.f;
                auto sample_y = [&](float x, float z) {
                    float sum = 0, count = 0;
                    for (const auto &v : vertices)
                        if (std::abs(d*(v.x-cx)-x) < height*.006f && std::abs(v.z-z) < height*.007f)
                        { sum += v.y; count += 1; }
                    return count > 0 ? sum/count : low.y+height*.77f;
                };
                auto hand_point = [&](float x, float z) {
                    return glm::vec3(cx+d*x, sample_y(x,z), z);
                };
                joints[hand].position = hand_point(extent-height*.065f, palm_z);
                joints[hand].tip = hand_point(extent-height*.035f, palm_z);
                const char *names[] = {"Thumb","Index","Middle","Ring","Pinky"};
                const float length[] = {.030f,.034f,.039f,.035f,.026f};
                for (int finger = 0; finger < 5; ++finger)
                {
                    float start_x, end_x, start_z, end_z;
                    if (finger == 0)
                    {
                        start_x = extent-height*.065f;
                        end_x = extent-height*.036f;
                        start_z = palm_z + toward*(zhi-zlo)*.18f;
                        end_z = toward > 0 ? thumb_hi : thumb_lo;
                    }
                    else
                    {
                        start_x = extent-height*.037f;
                        end_x = start_x + height*length[finger];
                        float t = (finger-1)/3.f;
                        start_z = toward > 0 ? zhi-(zhi-zlo)*t : zlo+(zhi-zlo)*t;
                        end_z = start_z;
                    }
                    int parent = hand;
                    for (int joint = 0; joint < 3; ++joint)
                    {
                        float a = joint/3.f, b = (joint+1)/3.f;
                        glm::vec3 pos = hand_point(start_x+(end_x-start_x)*a, start_z+(end_z-start_z)*a);
                        glm::vec3 tip = hand_point(start_x+(end_x-start_x)*b, start_z+(end_z-start_z)*b);
                        parent = add(s+"Hand"+names[finger]+std::to_string(joint+1), parent, pos, tip);
                        joints[parent].finger_group = (side > 0 ? 0 : 5) + finger;
                    }
                }
            }
        }

        std::array<std::pair<int, float>, 4> weights(glm::vec3 p) const
        {
            std::array<std::pair<int, float>, 4> best{{{-1,0},{-1,0},{-1,0},{-1,0}}};
            int closest_group = -1;
            float closest_distance = std::numeric_limits<float>::max();
            auto distance_squared = [&](const AutoJoint &joint) {
                glm::vec3 segment = joint.tip-joint.position;
                float length2 = glm::dot(segment, segment);
                float t = length2 > 1e-12f ? std::clamp(glm::dot(p-joint.position, segment)/length2, 0.f, 1.f) : 0.f;
                glm::vec3 diff = p-(joint.position+t*segment);
                return glm::dot(diff,diff);
            };
            for (const auto &joint : joints)
                if (joint.finger_group >= 0 && distance_squared(joint) < closest_distance)
                {
                    closest_distance = distance_squared(joint);
                    closest_group = joint.finger_group;
                }
            if (height <= 1e-6f) return best;
            const glm::vec3 q = (p-origin)/height;
            auto smooth = [](float a, float b, float x) {
                float t = std::clamp((x-a)/(b-a),0.f,1.f);
                return t*t*(3.f-2.f*t);
            };
            const float arm_zone = smooth(.07f,.18f,std::abs(q.x)) *
                (1.f-smooth(.08f,.16f,std::abs(q.y-.77f)));
            const float arm_height = 1.f-smooth(.08f,.16f,std::abs(q.y-.77f));
            const float finger_falloff = closest_group < 0 ? 0.f :
                1.f-smooth(height*.006f,height*.020f,std::sqrt(closest_distance));
            for (size_t i = 0; i < joints.size(); ++i)
            {
                const auto &joint = joints[i];
                if (joint.finger_group >= 0 && (finger_falloff <= 0 || joint.finger_group != closest_group)) continue;
                glm::vec3 segment = joint.tip - joint.position;
                float length2 = glm::dot(segment,segment);
                float t = length2 > 1e-12f ? std::clamp(glm::dot(p-joint.position, segment) / length2, 0.0f, 1.0f) : 0.f;
                float dist2 = glm::dot(p - (joint.position + t*segment), p - (joint.position + t*segment));
                const bool left = joint.name.compare(0,4,"Left")==0;
                const bool right = joint.name.compare(0,5,"Right")==0;
                const bool arm = joint.finger_group >= 0 || joint.name.find("Shoulder")!=std::string::npos ||
                    joint.name.find("Arm")!=std::string::npos || joint.name.find("Hand")!=std::string::npos;
                const bool leg = joint.name.find("Leg")!=std::string::npos ||
                    joint.name.find("Foot")!=std::string::npos || joint.name.find("Toe")!=std::string::npos;
                float mask = 1.f;
                if (arm)
                    mask = arm_height * smooth(.025f,.115f,left ? q.x : -q.x);
                else
                    mask = 1.f-.995f*arm_zone;
                if (leg)
                {
                    mask *= 1.f-smooth(.46f,.58f,q.y);
                    if (left || right) mask *= smooth(-.025f,.035f,left ? q.x : -q.x);
                }
                if (joint.finger_group >= 0) mask *= finger_falloff;
                float soft = height * (joint.finger_group >= 0 ? .0025f : .018f);
                float weight = mask / ((dist2 + soft*soft) * (dist2 + soft*soft));
                std::pair<int, float> candidate{static_cast<int>(i), weight};
                for (auto &slot : best)
                    if (candidate.second > slot.second) std::swap(candidate, slot);
            }
            float sum = 0;
            for (const auto &slot : best) sum += slot.second;
            if (sum > 0) for (auto &slot : best) slot.second /= sum;
            return best;
        }
    };
}
#endif
