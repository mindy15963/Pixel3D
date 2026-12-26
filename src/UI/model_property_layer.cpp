#include "model_property_layer.h"

#include "scene/scene.hpp"
#include "scene/shared_resources.h"
#include "glcpp/entity.h"
#include "glcpp/anim/animation.hpp"
#include "glcpp/model.h"
#include "glcpp/component/transform_component.h"
#include <imgui/imgui.h>
#include "pixelate_framebuffer.h"

namespace ui
{
    ModelPropertyLayer::ModelPropertyLayer() = default;

    ModelPropertyLayer::~ModelPropertyLayer() = default;

    void ModelPropertyLayer::draw(PropertiesContext &context, Scene *scene)
    {
        glcpp::Entity *entity = scene->get_mutable_selected_entity();
        SharedResources *resources = scene->get_mutable_ref_shared_resources().get();

        if (ImGui::Begin("Properties"))
        {
            if (ImGui::CollapsingHeader("Model&Animation"))
            {
                draw_model_list(context, resources, entity);
                if (entity && entity->get_mutable_model())
                    ImGui::Checkbox("Rigid parts for MP2MM", &entity->get_mutable_model()->rigid_parts());
                ImGui::Separator();
            }
            if (ImGui::CollapsingHeader("Transform"))
            {
                if (entity)
                {
                    draw_transform_reset_button(entity->get_mutable_transform());
                    ImGui::Separator();
                    draw_transform_slider(entity->get_mutable_transform());
                }
                else
                {
                    ImGui::Text("No model selected");
                }
                ImGui::Separator();
            }
            if (auto pixelate_component = scene->get_component<PixelateStateComponent>(); pixelate_component)
            {
                if (ImGui::CollapsingHeader("Skeleton"))
                    ImGui::Checkbox("Show bone overlay", pixelate_component->get_mutable_pointer_show_bones());
                draw_pixelate_properties(pixelate_component);
            }
        }
        ImGui::End();
    }

    void ModelPropertyLayer::draw_model_list(PropertiesContext &context, const SharedResources *shared_resource, const glcpp::Entity *entity)
    {
        context.model_idx = entity->get_model_id();
        context.animation_idx = entity->get_animation_id();

        int &model_idx = context.model_idx;
        int &animation_idx = context.animation_idx;

        const auto &models = shared_resource->get_models();
        const auto &animations = shared_resource->get_animations();
        const char *names[] = {"Model", "Animation"};
        ImGuiStyle &style = ImGui::GetStyle();

        float child_w = (ImGui::GetContentRegionAvail().x - 1 * style.ItemSpacing.x) / 2;
        if (child_w < 1.0f)
            child_w = 1.0f;

        ImGui::PushID("##VerticalScrolling");
        for (int i = 0; i < 2; i++)
        {
            if (i > 0)
                ImGui::SameLine();
            ImGui::BeginGroup();

            const ImGuiWindowFlags child_flags = ImGuiWindowFlags_MenuBar;
            const ImGuiID child_id = ImGui::GetID((void *)(intptr_t)i);
            const bool child_is_visible = ImGui::BeginChild(child_id, ImVec2(child_w, 200.0f), true, child_flags);
            if (ImGui::BeginMenuBar())
            {
                ImGui::TextUnformatted(names[i]);
                ImGui::EndMenuBar();
            }
            if (child_is_visible)
            {
                if (i == 0)
                {
                    for (size_t idx = 0; idx < models.size(); idx++)
                    {
                        bool is_selected = (static_cast<int>(idx) == model_idx);
                        std::string name = std::to_string(idx) + ":" + models[idx]->get_name();
                        if (ImGui::Selectable(name.c_str(), is_selected))
                        {
                            model_idx = idx;
                        }
                    }
                }
                else
                {
                    for (size_t idx = 0; idx < animations.size(); idx++)
                    {
                        std::string name = std::to_string(idx) + ":" + animations[idx]->get_name();

                        bool is_selected = (static_cast<int>(idx) == animation_idx);
                        if (ImGui::Selectable(name.c_str(), is_selected))
                        {
                            animation_idx = idx;
                        }
                        if (ImGui::BeginPopupContextItem(("animation_context_" + std::to_string(idx)).c_str()))
                        {
                            if (ImGui::MenuItem("Delete animation..."))
                            {
                                pending_delete_animation_idx_ = static_cast<int>(idx);
                                ImGui::OpenPopup("Confirm animation deletion");
                            }
                            ImGui::EndPopup();
                        }
                    }
                }
            }

            ImGui::EndChild();
            ImGui::EndGroup();
        }
        ImGui::PopID();

        if (pending_delete_animation_idx_ >= 0)
        {
            ImGui::OpenPopup("Confirm animation deletion");
            if (ImGui::BeginPopupModal("Confirm animation deletion", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                const std::string name = animations[static_cast<size_t>(pending_delete_animation_idx_)]->get_name();
                ImGui::Text("Delete '%s' from the animation list?", name.c_str());
                ImGui::Text("Models using this clip will be detached from it.");
                if (ImGui::Button("Delete"))
                {
                    context.delete_animation_idx = pending_delete_animation_idx_;
                    pending_delete_animation_idx_ = -1;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel"))
                {
                    pending_delete_animation_idx_ = -1;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
    }

    void ModelPropertyLayer::draw_transform_slider(glcpp::TransformComponent &transform)
    {
        auto &rotation = transform.get_rotation();
        glm::vec3 r = rotation;
        ImGui::Text("Rotate");
        ImGui::Text("x:");
        ImGui::SameLine();
        ImGui::DragFloat("##rotate.x", &r.x, 0.01f, -6.5f, 6.5f);
        ImGui::Text("y:");
        ImGui::SameLine();
        ImGui::DragFloat("##rotate.y", &r.y, 0.01f, -6.5f, 6.5f);
        ImGui::Text("z:");
        ImGui::SameLine();
        ImGui::DragFloat("##rotate.z", &r.z, 0.01f, -6.5f, 6.5f);
        transform.set_rotation({r.x, r.y, r.z});
        ImGui::Separator();

        auto &scale = transform.get_scale();
        r = scale;
        ImGui::Text("Scale");
        ImGui::Text("x:");
        ImGui::SameLine();
        ImGui::Text("x:");
        ImGui::SameLine();
        ImGui::DragFloat("##scale.x", &r.x, 0.05f, 0.01f, 100.0f);
        ImGui::Text("y:");
        ImGui::SameLine();
        ImGui::DragFloat("##scale.y", &r.y, 0.05f, 0.01f, 100.0f);
        ImGui::Text("z:");
        ImGui::SameLine();
        ImGui::DragFloat("##scale.z", &r.z, 0.05f, 0.01f, 100.0f);
        transform.set_scale(r);
        ImGui::Separator();

        auto &translation = transform.get_translation();
        r = translation;
        ImGui::Text("Translate");
        ImGui::Text("x:");
        ImGui::SameLine();
        ImGui::DragFloat("##translation.x", &r.x, 1.0f, -1000.0f, 1000.0f);
        ImGui::Text("y:");
        ImGui::SameLine();
        ImGui::DragFloat("##translation.y", &r.y, 1.0f, -1000.0f, 1000.0f);
        ImGui::Text("z:");
        ImGui::SameLine();
        ImGui::DragFloat("##translation.z", &r.z, 1.0f, -1000.0f, 1000.0f);
        transform.set_translation({r.x, r.y, r.z});
    }
    void ModelPropertyLayer::draw_transform_reset_button(glcpp::TransformComponent &transform)
    {
        if (ImGui::Button("reset"))
        {
            transform.set_translation({0.0f, 0.0f, 0.0f}).set_rotation({0.0f, 0.0f, 0.0f}).set_scale({1.0f, 1.0f, 1.0f});
        }
    }
    void ModelPropertyLayer::draw_pixelate_properties(PixelateStateComponent *state)
    {
        if (ImGui::CollapsingHeader("Outline"))
        {
            ImGui::Text("enable:");
            ImGui::SameLine();
            ImGui::Checkbox("##outline", state->get_mutable_pointer_is_outline());
            ImGui::Text("color:");
            ImGui::SameLine();
            ImGui::ColorEdit3("##outcolor", &(*state->get_mutable_pointer_outline_color())[0]);
            ImGui::Separator();
        }
        if (ImGui::CollapsingHeader("Pixelate"))
        {
            ImGui::Text("mod:");
            ImGui::SameLine();
            int factor = static_cast<int>(state->get_factor());
            ImGui::SliderInt("##mod", &factor, 1, 100);
            (*state->get_mutable_pointer_factor()) = factor;
            ImGui::SliderInt("RGB levels/channel (0 = off)", state->get_mutable_pointer_color_levels(), 0, 32);
            ImGui::Checkbox("Export view-space normal maps", state->get_mutable_pointer_export_normals());
            ImGui::Separator();
        }
    }
}
