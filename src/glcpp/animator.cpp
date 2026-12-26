#include "animator.h"

#include <glm/gtx/matrix_decompose.hpp>
#include "entity.h"
#include "model.h"
#include "anim/bone.hpp"
#include "anim/animation.hpp"
#include "utility.hpp"
#include "hand_retarget.hpp"
#include "shader.h"
#include "component/animation_component.h"

#include <assimp/scene.h>
#include <assimp/Importer.hpp>

namespace glcpp
{

    Animator::Animator()
    {
        final_bone_matrices_.reserve(MAX_BONE_NUM);
        for (unsigned int i = 0U; i < MAX_BONE_NUM; i++)
            final_bone_matrices_.push_back(glm::mat4(1.0f));
    }

    void Animator::update_animation(float dt, Entity *entity, Shader *shader)
    {
        assert(entity && shader);
        AnimationComponent *animation = entity->get_mutable_pointer_animation_component();
        assert(animation);
        if (!animation->get_mutable_animation() || !entity->get_mutable_model())
            return;

        bool &is_stop = animation->get_mutable_is_stop();
        float &current_time = animation->get_mutable_current_time();
        uint32_t duration = animation->get_custom_duration();
        const float fps = animation->get_mutable_fps();
        bool is_loop = animation->get_mutable_is_loop();

        // Empty or malformed clips can report no usable duration. Keep the
        // bind pose visible instead of passing zero to fmod below.
        if (duration == 0)
        {
            current_time = 0.0f;
            is_stop = true;
        }

        if (!is_stop && duration > 0)
        {
            if (dt > 0)
            {
                current_time += fps * dt;
            }
            if (current_time > duration && !is_loop)
            {
                current_time = duration - 0.01f;
                is_stop = true;
            }
            else
            {
                current_time = fmod(current_time, duration);
            }
        }
        current_time_ = current_time;
        factor_ = animation->get_ticks_per_second_factor();
        auto model = entity->get_mutable_model();
        model->set_rigid_pose(animation->get_mutable_animation()->uses_local_delta());
        final_bone_matrices_.assign(model->get_bone_count(), glm::mat4(1.0f));
        calculate_bone_transform(model, model->get_root_node(), animation->get_mutable_animation(), model->get_root_inverse());
        model->set_bone_matrices(final_bone_matrices_);
    }

    void Animator::calculate_bone_transform(Model *model, const ModelNode *node, Animation *animation, const glm::mat4 &parentTransform)
    {
        const std::string &node_name = node->name;
        // 모델의 바인딩포즈 렌더링
        glm::mat4 global_transformation = parentTransform * node->initial_transformation;

        // 애니메이션
        auto bone = animation->find_bone(node_name);
        if (bone != nullptr)
        {
            if (animation->get_type() == AnimationType::Assimp)
                global_transformation = parentTransform * bone->get_local_transform(current_time_, factor_);
            else if (animation->uses_local_delta())
            {
                glm::mat4 delta = bone->get_local_transform(current_time_, factor_);
                if (model->is_auto_rigged()) delta = LimitAutoRigWristDelta(node_name, delta);
                global_transformation = parentTransform * node->initial_transformation * delta;
            }
            else
                global_transformation = parentTransform * ApplyLocalDelta(node->initial_transformation, bone->get_local_transform(current_time_, factor_));
        }
        // FK
        model->set_node_transform(node_name, global_transformation);

        auto offsets = model->get_bone_offsets(node_name);
        if (offsets)
        {
            // 역바인딩변환 행렬과 변환행렬을 곱해줌 (본공간 => 로컬공간)
            for (const auto &bone_info : *offsets)
                if (bone_info.id >= 0 && static_cast<size_t>(bone_info.id) < final_bone_matrices_.size())
                    final_bone_matrices_[bone_info.id] = global_transformation * bone_info.offset;
        }

        for (size_t i = 0; i < node->childrens.size(); i++)
            calculate_bone_transform(model, node->childrens[i].get(), animation, global_transformation);
    }
}
