#include "glcpp/hand_retarget.hpp"
#include <cassert>
#include <cmath>

int main()
{
    auto wrist = glm::mat4_cast(glm::angleAxis(glm::radians(170.f), glm::vec3(1,0,0)));
    auto limited = glcpp::LimitAutoRigWristDelta("LeftHand", wrist);
    auto rotation = glm::quat_cast(glm::mat3(limited));
    assert(2.f*std::acos(std::clamp(std::abs(rotation.w),0.f,1.f)) <= glm::radians(65.01f));
    assert(glcpp::LimitAutoRigWristDelta("LeftArm", wrist) == wrist);
    glcpp::AutoRig rig;
    auto add = [&](const char *name, glm::vec3 pos, glm::vec3 tip) {
        rig.joints.push_back({name,-1,pos,tip,-1,-1});
    };
    add("LeftHand",{0,0,0},{0,1,0});
    add("LeftHandIndex1",{1,1,0},{1,2,0});
    add("LeftHandIndex2",{1,2,0},{1,3,0});
    add("LeftHandIndex3",{1,3,0},{1,4,0});
    add("LeftHandPinky1",{-1,1,0},{-1,2,0});
    std::array<glm::vec3,21> points;
    points.fill(glm::vec3(0));
    points[5]={1,1,0}; points[17]={-1,1,0};
    points[6]={1,2,0}; points[7]={1,3,0}; points[8]={1,4,0};
    auto straight=glcpp::RetargetAutoRigHand(rig,true,points);
    points[6]={1,1,1}; points[7]={1,1,2}; points[8]={1,1,3};
    auto bent=glcpp::RetargetAutoRigHand(rig,true,points);
    assert(straight.size()>=3 && bent.size()>=3);
    assert(std::abs(glm::dot(straight[0].second,bent[0].second))<.99f);
    assert(glcpp::RetargetAutoRigHand(rig,false,points).empty());
    glcpp::AutoRig body;
    body.create({-1,0,-.2f},{1,2,.2f});
    auto weights=body.weights({.55f,1.54f,0});
    float sum=0;
    for (auto w:weights) {
        sum+=w.second;
        if(w.first>=0) assert(body.joints[w.first].name.find("Right")==std::string::npos);
    }
    assert(std::abs(sum-1)<1e-5f);

}

