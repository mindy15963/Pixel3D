#include "main_scene.h"
#include "shared_resources.h"
#include "pixelate_framebuffer.h"
#include <glcpp/shader.h>
#include <glcpp/framebuffer.h>
#include <glcpp/camera.h>
#include <glcpp/model.h>
#include <glcpp/animator.h>
#include <glcpp/entity.h>

#include <filesystem>
#include <iomanip>
#include <sstream>
#include <limits>
#include <cmath>
#include <functional>
#include <glcpp/component/animation_component.h>
#include <glcpp/anim/animation.hpp>
#include <glcpp/exporter.h>
#include <glcpp/zip_writer.h>
#include <glcpp/utility.hpp>
#include <glcpp/hand_retarget.hpp>

namespace fs = std::filesystem;

MainScene::MainScene(uint32_t width, uint32_t height, std::shared_ptr<SharedResources> resources)
{
    add_component<PixelateStateComponent>();
    if (resources == nullptr)
    {
        resources_ = std::make_shared<SharedResources>();
    }
    else
    {
        resources_ = std::move(resources);
    }
    init_shader();
    init_framebuffer(width, height);
    init_pixelate_framebuffer(width, height);
    init_camera();
    selected_entity_ = std::make_shared<glcpp::Entity>();
    entities_.push_back(selected_entity_);
}

void MainScene::init_shader()
{
    resources_->add_shader("normal_export", "./resources/shaders/animation_loading.vs", "./resources/shaders/normal_export.fs");
    resources_->add_shader("model", "./resources/shaders/1.model_loading.vs", "./resources/shaders/1.model_loading.fs");
    resources_->add_shader("animation", "./resources/shaders/animation_loading.vs", "./resources/shaders/1.model_loading.fs");
    resources_->add_shader("framebuffer", "./resources/shaders/simple_framebuffer.vs", "./resources/shaders/simple_framebuffer.fs");
    resources_->add_shader("blurred_framebuffer", "./resources/shaders/simple_framebuffer.vs", "./resources/shaders/skybox_blur.fs");
    resources_->add_shader("outline", "./resources/shaders/outline_framebuffer.vs", "./resources/shaders/outline_framebuffer.fs");
    resources_->add_shader("grid", "./resources/shaders/grid.vs", "./resources/shaders/grid.fs");
}

void MainScene::init_framebuffer(uint32_t width, uint32_t height)
{
    set_size(width, height);

    framebuffer_.reset(new glcpp::Framebuffer{width, height, GL_RGB});
    skybox_framebuffer_.reset(new glcpp::Framebuffer{width, height, GL_RGB});
    grid_framebuffer_.reset(new glcpp::Framebuffer{width, height, GL_RGB});
}

void MainScene::init_pixelate_framebuffer(uint32_t width, uint32_t height)
{
    auto state = get_component<PixelateStateComponent>();
    pixelate_framebuffer_.reset(new PixelateFramebuffer(width, height, state->get_factor()));
    pixelate_framebuffer_->set_pixelate_shader(resources_->get_mutable_shader("framebuffer"));
    pixelate_framebuffer_->set_outline_shader(resources_->get_mutable_shader("outline"));
    pixelate_framebuffer_->set_outline_color(state->get_outline_color());
    pixelate_framebuffer_->set_outline_flag(state->get_is_outline());
}

void MainScene::init_camera()
{
    camera_ = std::make_shared<glcpp::Camera>(glm::vec3(0.0f, 100.0f, 500.0f));
}

void MainScene::pre_draw()
{
    update_framebuffer();
    set_view_and_projection();
    auto model_shader = resources_->get_mutable_shader("model");
    auto animation_shader = resources_->get_mutable_shader("animation");
    pixelate_framebuffer_->pre_draw(entities_, *resources_->get_mutable_animator(),
                                    *model_shader, *animation_shader, view_, projection_, delta_time_);
    draw_to_framebuffer();
}

void MainScene::update_framebuffer()
{
    if (framebuffer_->get_width() != width_ || framebuffer_->get_height() != height_)
    {
        init_framebuffer(width_, height_);
        pixelate_framebuffer_->set_framebuffer(width_, height_);
    }
    auto state = get_component<PixelateStateComponent>();
    uint32_t factor = state->get_factor();
    if (factor != pixelate_framebuffer_->get_factor())
    {
        pixelate_framebuffer_->set_framebuffer(factor);
    }
    pixelate_framebuffer_->set_outline_color(state->get_outline_color());
    pixelate_framebuffer_->set_outline_flag(state->get_is_outline());
}

void MainScene::set_view_and_projection()
{
    // https://stackoverflow.com/questions/17249429/opengl-strange-rendering-behaviour-flickering-faces
    projection_ = glm::perspective(glm::radians(camera_->zoom_), framebuffer_->get_aspect(), 1.0f, 10000.0f);
    view_ = camera_->get_view_matrix();
}

void MainScene::draw_to_framebuffer()
{
    auto grid_shader = resources_->get_mutable_shader("grid");

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    framebuffer_->bind_with_depth(background_color_);
    {
        grid_shader->use();
        grid_shader->set_mat4("view", view_);
        grid_shader->set_mat4("projection", projection_);

        grid_framebuffer_->draw(*grid_shader);
        pixelate_framebuffer_->draw();

        //  glEnable(GL_DEPTH_TEST);
        //  selected_entity_->draw(*shader, view_, projection_);
    }
    framebuffer_->unbind();
#ifndef NDEBUG

    auto error = glGetError();
    if (error != GL_NO_ERROR)
    {
        std::cout <<"main scene: " << error << std::endl;
    }
#endif

}

void MainScene::draw()
{
    auto framebuffer_shader = resources_->get_mutable_shader("framebuffer");

    framebuffer_->draw(*framebuffer_shader);
}

glcpp::Entity *MainScene::get_mutable_selected_entity()
{
    return selected_entity_.get();
}

void MainScene::play_all_animations()
{
    for (const auto &entity : entities_)
        if (auto *animation = entity->get_mutable_pointer_animation_component())
            animation->play();
}

glcpp::Entity *MainScene::add_model_entity(std::shared_ptr<glcpp::Model> model, int model_id)
{
    if (!model)
        return selected_entity_.get();
    const glm::vec3 min = model->get_bounds_min();
    const glm::vec3 max = model->get_bounds_max();
    if (glm::all(glm::lessThanEqual(min, max)))
    {
        const glm::vec3 center = (min + max) * 0.5f;
        const float radius = glm::length(max - min) * 0.5f;
        const float aspect = framebuffer_->get_aspect() > 0.01f ? framebuffer_->get_aspect() : 1.0f;
        const float half_fov = glm::radians(camera_->zoom_) * 0.5f;
        const float distance = std::max(2.0f, radius / std::tan(half_fov) * std::max(1.0f, 1.0f / aspect) * 1.25f);
        camera_->position_ = center + glm::vec3(0.0f, 0.0f, distance);
        camera_->set_orbit_pivot(center);
    }
    if (!selected_entity_->get_mutable_model())
    {
        selected_entity_->set_model(std::move(model), model_id);
        return selected_entity_.get();
    }
    auto entity = std::make_shared<glcpp::Entity>();
    entity->set_model(std::move(model), model_id);
    entities_.push_back(entity);
    selected_entity_ = std::move(entity);
    return selected_entity_.get();
}

void MainScene::remove_animation_resource(int animation_id)
{
    for (const auto &entity : entities_)
    {
        if (!entity)
            continue;
        const int assigned_id = entity->get_animation_id();
        if (assigned_id == animation_id)
            entity->clear_animation_component();
        else if (assigned_id > animation_id)
            entity->set_animation_id(assigned_id - 1);
    }
}

bool MainScene::pick_entity(float ndc_x, float ndc_y)
{
    const glm::mat4 inverse_view_projection = glm::inverse(projection_ * view_);
    glm::vec4 near_point = inverse_view_projection * glm::vec4(ndc_x, ndc_y, -1.0f, 1.0f);
    glm::vec4 far_point = inverse_view_projection * glm::vec4(ndc_x, ndc_y, 1.0f, 1.0f);
    if (std::abs(near_point.w) < 1e-6f || std::abs(far_point.w) < 1e-6f)
        return false;
    near_point /= near_point.w;
    far_point /= far_point.w;
    const glm::vec3 ray_origin(near_point);
    const glm::vec3 ray_direction = glm::normalize(glm::vec3(far_point - near_point));

    float closest_hit = std::numeric_limits<float>::max();
    std::shared_ptr<glcpp::Entity> hit_entity;
    for (const auto &entity : entities_)
    {
        auto *model = entity->get_mutable_model();
        if (!model)
            continue;

        glm::vec3 bounds_min(std::numeric_limits<float>::max());
        glm::vec3 bounds_max(std::numeric_limits<float>::lowest());
        const glm::vec3 local_min = model->get_bounds_min();
        const glm::vec3 local_max = model->get_bounds_max();
        const glm::mat4 transform = entity->get_mutable_transform().get_mat4();
        for (int corner = 0; corner < 8; ++corner)
        {
            const glm::vec3 local(
                (corner & 1) ? local_max.x : local_min.x,
                (corner & 2) ? local_max.y : local_min.y,
                (corner & 4) ? local_max.z : local_min.z);
            const glm::vec3 world = glm::vec3(transform * glm::vec4(local, 1.0f));
            bounds_min = glm::min(bounds_min, world);
            bounds_max = glm::max(bounds_max, world);
        }

        float near_hit = 0.0f;
        float far_hit = std::numeric_limits<float>::max();
        bool intersects = true;
        for (int axis = 0; axis < 3; ++axis)
        {
            if (std::abs(ray_direction[axis]) < 1e-6f)
            {
                if (ray_origin[axis] < bounds_min[axis] || ray_origin[axis] > bounds_max[axis])
                {
                    intersects = false;
                    break;
                }
                continue;
            }
            float a = (bounds_min[axis] - ray_origin[axis]) / ray_direction[axis];
            float b = (bounds_max[axis] - ray_origin[axis]) / ray_direction[axis];
            if (a > b)
                std::swap(a, b);
            near_hit = std::max(near_hit, a);
            far_hit = std::min(far_hit, b);
            if (near_hit > far_hit)
            {
                intersects = false;
                break;
            }
        }
        if (intersects && near_hit < closest_hit)
        {
            closest_hit = near_hit;
            hit_entity = entity;
        }
    }
    if (!hit_entity)
        return false;
    selected_entity_ = std::move(hit_entity);
    return true;
}

std::vector<glm::vec4> MainScene::get_skeleton_segments()
{
    std::vector<glm::vec4> segments;
    auto *state = get_component<PixelateStateComponent>();
    if (!state || !state->get_show_bones() || !selected_entity_ || !selected_entity_->get_mutable_model())
        return segments;

    auto *model = selected_entity_->get_mutable_model();
    const auto root = model->get_root_node();
    if (!root)
        return segments;
    auto *animation_component = selected_entity_->get_mutable_pointer_animation_component();
    auto *animation = animation_component ? animation_component->get_mutable_animation() : nullptr;
    const float current_time = animation_component ? animation_component->get_mutable_current_time() : 0.0f;
    const float factor = animation_component ? animation_component->get_ticks_per_second_factor() : 1.0f;
    const glm::mat4 entity_transform = selected_entity_->get_mutable_transform().get_mat4();

    auto project = [this](const glm::vec3 &point, glm::vec2 &screen) {
        const glm::vec4 clip = projection_ * view_ * glm::vec4(point, 1.0f);
        if (clip.w <= 0.0f)
            return false;
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (ndc.z < -1.0f || ndc.z > 1.0f)
            return false;
        screen = glm::vec2(ndc);
        return true;
    };

    std::function<void(const glcpp::ModelNode *, const glm::mat4 &, const glm::vec3 &, bool)> visit;
    visit = [&](const glcpp::ModelNode *node, const glm::mat4 &parent_transform,
                const glm::vec3 &parent_position, bool has_parent) {
        glm::mat4 local_transform = node->initial_transformation;
        if (animation)
        {
            if (auto *bone = animation->find_bone(node->name))
            {
                if (animation->get_type() == glcpp::AnimationType::Assimp)
                    local_transform = bone->get_local_transform(current_time, factor);
                else if (animation->uses_local_delta())
                {
                    glm::mat4 delta = bone->get_local_transform(current_time, factor);
                    if (model->is_auto_rigged()) delta = glcpp::LimitAutoRigWristDelta(node->name, delta);
                    local_transform *= delta;
                }
                else
                    local_transform = glcpp::ApplyLocalDelta(local_transform, bone->get_local_transform(current_time, factor));
            }
        }
        const glm::mat4 global_transform = parent_transform * local_transform;
        const glm::vec3 position = glm::vec3(entity_transform * global_transform * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
        const bool is_bone = model->get_pointer_bone_info(node->name) != nullptr;
        if (is_bone && has_parent)
        {
            glm::vec2 a, b;
            if (project(parent_position, a) && project(position, b))
                segments.emplace_back(a.x, a.y, b.x, b.y);
        }
        for (const auto &child : node->childrens)
            visit(child.get(), global_transform, position, true);
    };
    visit(root, glm::mat4(1.0f), glm::vec3(0.0f), false);
    return segments;
}

bool MainScene::export_sprite_sequence(const std::string &path, int start_frame, int end_frame,
                                      bool zip, int width, int height)
{
    if (path.empty() || start_frame < 0 || end_frame < start_frame ||
        width < 1 || height < 1 || width > 4096 || height > 4096 ||
        !selected_entity_ || !selected_entity_->get_mutable_model() || !selected_entity_->has_bone() ||
        !selected_entity_->has_animation_component())
        return false;

    auto *animation = selected_entity_->get_mutable_pointer_animation_component();
    if (!animation || !animation->get_mutable_animation())
        return false;

    const bool was_stopped = animation->get_mutable_is_stop();
    const float old_time = animation->get_mutable_current_time();
    animation->stop();

    fs::path output_path = fs::u8path(path);
    output_path.replace_extension(zip ? ".zip" : ".png");
    const std::string base_name = output_path.stem().u8string();
    std::unique_ptr<glcpp::ZipWriter> archive;
    if (zip) archive = std::make_unique<glcpp::ZipWriter>(output_path);
    glcpp::Exporter exporter;
    const float old_delta = delta_time_;
    const auto old_width = width_, old_height = height_;
    delta_time_ = 0.0f;
    set_size(width, height);
    bool success = true;
    for (int frame = start_frame; frame <= end_frame; ++frame)
    {
        animation->set_current_frame_num_to_time(static_cast<uint32_t>(frame));
        pre_draw();

        std::ostringstream filename;
        filename << base_name << '_' << std::setw(6) << std::setfill('0') << frame << ".png";
        auto *buffer = pixelate_framebuffer_->get_export_framebuffer();
        auto state = get_component<PixelateStateComponent>();
        auto png = exporter.png_bytes(buffer, width, height, state->get_color_levels());
        if (png.empty()) { success = false; break; }
        if (zip)
            success = archive->add(filename.str(), png);
        else
        {
            auto frame_path = output_path.parent_path() / fs::u8path(filename.str());
            std::ofstream file(frame_path, std::ios::binary);
            file.write(reinterpret_cast<const char *>(png.data()), static_cast<std::streamsize>(png.size()));
            success = file.good();
        }
        if (!success) break;
        if (state->get_export_normals())
        {
            auto shader = resources_->get_mutable_shader("normal_export");
            pixelate_framebuffer_->capture_normals(entities_, *resources_->get_mutable_animator(), *shader, view_, projection_);
            auto normal = exporter.png_bytes(&pixelate_framebuffer_->get_framebuffer(), width, height);
            std::ostringstream normal_name;
            normal_name << base_name << "_normal_" << std::setw(6) << std::setfill('0') << frame << ".png";
            if (normal.empty()) { success = false; break; }
            if (zip) success = archive->add(normal_name.str(), normal);
            else
            {
                std::ofstream file(output_path.parent_path() / fs::u8path(normal_name.str()), std::ios::binary);
                file.write(reinterpret_cast<const char *>(normal.data()), static_cast<std::streamsize>(normal.size()));
                success = file.good();
            }
            if (!success) break;
        }
    }
    if (success && zip) success = archive->finish();
    set_size(old_width, old_height);
    delta_time_ = old_delta;

    animation->get_mutable_current_time() = old_time;
    if (!was_stopped)
        animation->play();
    // Recreate the viewport buffers at their original size on the next draw.
    return success;
}
