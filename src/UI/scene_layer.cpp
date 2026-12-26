#include "scene_layer.h"
#include "scene/scene.hpp"
#include "scene/main_scene.h"
#include "glcpp/framebuffer.h"

#include <imgui/imgui_impl_opengl3.h>
#include <imgui/imgui_impl_glfw.h>
#include <imgui/imgui_internal.h>
#include <memory>
#include <cfloat>

namespace ui
{

    void SceneLayer::draw(const char *title, Scene *scene)
    {
        const ImGuiViewport *viewport = ImGui::GetMainViewport();
        ImGuiWindow *saved_window = ImGui::FindWindowByName(title);
        const bool repair_saved_size = saved_window && (saved_window->Size.x < 240.0f || saved_window->Size.y < 180.0f);
        if (!saved_window || repair_saved_size)
        {
            const ImVec2 default_size(viewport->WorkSize.x * 0.66f, viewport->WorkSize.y * 0.70f);
            ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + 12.0f, viewport->WorkPos.y + 32.0f),
                                    repair_saved_size ? ImGuiCond_Always : ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(default_size, repair_saved_size ? ImGuiCond_Always : ImGuiCond_FirstUseEver);
        }
        ImGui::SetNextWindowSizeConstraints(ImVec2(240.0f, 180.0f), ImVec2(FLT_MAX, FLT_MAX));
        ImGui::Begin(title);
        ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();
        width_ = viewportPanelSize.x;
        height_ = viewportPanelSize.y;

        // add rendered texture to ImGUI scene window
        float width = (float)scene->get_mutable_framebuffer()->get_width();
        float height = (float)scene->get_mutable_framebuffer()->get_height();

        ImGui::Image(reinterpret_cast<void *>(static_cast<intptr_t>(scene->get_mutable_framebuffer()->get_color_texture())), ImVec2{width_, height_}, ImVec2{0, 1}, ImVec2{1, 0});
        is_hovered_ = ImGui::IsItemHovered();
        if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            const ImVec2 image_min = ImGui::GetItemRectMin();
            const ImVec2 image_max = ImGui::GetItemRectMax();
            const ImVec2 mouse = ImGui::GetMousePos();
            const float u = (mouse.x - image_min.x) / (image_max.x - image_min.x);
            const float v = (mouse.y - image_min.y) / (image_max.y - image_min.y);
            if (auto *main_scene = dynamic_cast<MainScene *>(scene))
                main_scene->pick_entity(2.0f * u - 1.0f, 1.0f - 2.0f * v);
        }
        if (auto *main_scene = dynamic_cast<MainScene *>(scene))
        {
            const ImVec2 image_min = ImGui::GetItemRectMin();
            const ImVec2 image_max = ImGui::GetItemRectMax();
            ImDrawList *draw_list = ImGui::GetWindowDrawList();
            for (const glm::vec4 &segment : main_scene->get_skeleton_segments())
            {
                const ImVec2 a(image_min.x + (segment.x + 1.0f) * 0.5f * (image_max.x - image_min.x),
                               image_min.y + (1.0f - segment.y) * 0.5f * (image_max.y - image_min.y));
                const ImVec2 b(image_min.x + (segment.z + 1.0f) * 0.5f * (image_max.x - image_min.x),
                               image_min.y + (1.0f - segment.w) * 0.5f * (image_max.y - image_min.y));
                draw_list->AddLine(a, b, IM_COL32(255, 180, 40, 255), 2.0f);
                draw_list->AddCircleFilled(b, 3.0f, IM_COL32(255, 230, 120, 255));
            }
        }
        if (width != width_ || height_ != height)
        {
            scene->set_size(width_, height_);
        }

        ImGui::End();
    }
    float SceneLayer::get_width()
    {
        return width_;
    }
    float SceneLayer::get_height()
    {
        return height_;
    }
    float SceneLayer::get_aspect()
    {
        return width_ / height_;
    }
    bool SceneLayer::get_is_hovered()
    {
        return is_hovered_;
    }
}
