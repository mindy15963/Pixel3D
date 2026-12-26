#include "pixel3d.h"

#include <stb/stb_image.h>
#include "glcpp/camera.h"
#include "glcpp/window.h"
#include "UI/main_layer.h"
#include "scene/scene.hpp"
#include "scene/main_scene.h"
#include "scene/shared_resources.h"
#include "glcpp/model.h"
#include "glcpp/entity.h"
#include "glcpp/component/animation_component.h"
#include "glcpp/exporter.h"
#include "glcpp/anim/json_animation.hpp"
#include <chrono>
#include <fstream>
#include <iterator>
#include <thread>
#include <algorithm>
#include <cctype>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

// Copy the generated rig before starting an asynchronous JSON import.
static std::shared_ptr<glcpp::AutoRig> CopyAutoRig(glcpp::Entity *entity)
{
    auto *model = entity ? entity->get_mutable_model() : nullptr;
    return model && model->is_auto_rigged() ? std::make_shared<glcpp::AutoRig>(model->get_auto_rig()) : nullptr;
}

static std::shared_ptr<glcpp::Animation> LoadJsonWithHands(const std::string &path,
                                                            const std::shared_ptr<glcpp::AutoRig> &rig)
{
    auto animation = std::make_shared<glcpp::JsonAnimation>(path.c_str());
    if (rig) animation->retarget_auto_rig_hands(*rig);
    return animation;
}

#ifndef NDEBUG

void error_callback(int code, const char *description)
{
    printf("error %d: %s\n", code, description);
}
#endif

Pixel3D::Pixel3D()
{
}

Pixel3D::~Pixel3D()
{
    if (live_enabled_)
    {
        std::error_code ec;
        fs::create_directories(fs::current_path() / ".pixel3d-live", ec);
        std::ofstream(fs::current_path() / ".pixel3d-live" / "stop").put('1');
    }
    scenes_.clear();
    ui_.reset();
}

void Pixel3D::init(uint32_t width, uint32_t height, const std::string &title)
{
    stbi_set_flip_vertically_on_load(true);
    init_window(width, height, title);
    init_ui();
    init_shared_resources();
    init_scene(width, height);
}
void Pixel3D::init_window(uint32_t width, uint32_t height, const std::string &title)
{
    window_ = std::make_unique<glcpp::Window>(width, height, title);
    window_->set_factor();
    window_->set_user_pointer(this);
    init_callback();
}
void Pixel3D::init_callback()
{
    //    window_->set_framebuffer_size_callback(framebuffer_size_callback);
    window_->set_scroll_callback(scroll_callback);
    window_->set_mouse_button_callback(mouse_btn_callback);
    window_->set_cursor_pos_callback(mouse_callback);

#ifndef NDEBUG

    glfwSetErrorCallback(error_callback);
#endif
}
void Pixel3D::init_ui()
{
    ui_ = std::make_unique<ui::MainLayer>();
    ui_->init(window_->get_handle());
}
void Pixel3D::init_shared_resources()
{
    shared_resources_ = std::make_shared<SharedResources>();
}
void Pixel3D::init_scene(uint32_t width, uint32_t height)
{
    scenes_.push_back(std::make_shared<MainScene>(width, height, shared_resources_));
}
void Pixel3D::loop()
{
    // Let the display clock pace rendering so an empty scene does not spin
    // the UI thread at hundreds or thousands of frames per second.
    glfwSwapInterval(1);
    start_time_ = static_cast<float>(glfwGetTime());

    while (!window_->should_close())
    {
        const auto frame_start = std::chrono::steady_clock::now();
        update();

        pre_draw();
        {
            ui_->begin();

            ui_->draw_dock(fps_);

            this->draw_scene();

            auto entity = scenes_[current_scene_idx_]->get_mutable_selected_entity();

            ui_->draw_model_properties(scenes_[current_scene_idx_].get());

            ui_->draw_hierarchy_layer(entity);

            ui_->draw_timeline(scenes_[current_scene_idx_].get());

            ui_->end();
        }

        post_draw();
        constexpr auto frame_budget = std::chrono::microseconds(16667);
        const auto frame_deadline = frame_start + frame_budget;
        const auto now = std::chrono::steady_clock::now();
        if (now < frame_deadline)
            std::this_thread::sleep_until(frame_deadline);
    }
}
void Pixel3D::update()
{
    update_window();
    update_time();
    update_resources();
    process_buttons();
}
void Pixel3D::update_window()
{
    auto size = window_->get_framebuffer_size();
    while (size.first == 0 || size.second == 0)
    {
        window_->wait_events();
        size = window_->get_framebuffer_size();
    }
    window_->set_size(size.first, size.second);
}
void Pixel3D::update_time()
{
    auto &ui_context = ui_->get_mutable_context();
    auto &time_context = ui_context.timeline_context;
    float current_time = static_cast<float>(glfwGetTime());
    frames_++;
    if (current_time - start_time_ >= 1.0)
    {
        fps_ = static_cast<float>(frames_) / (current_time - start_time_);
        frames_ = 0;
        start_time_ = current_time;
    }
    delta_frame_ = std::clamp(current_time - last_frame_, 0.0f, 0.1f);
    last_frame_ = current_time;
    for (auto &scene : scenes_)
    {
        scene->set_delta_time(delta_frame_);
    }
    if (time_context.is_clicked_play_all)
        if (auto *scene = dynamic_cast<MainScene *>(scenes_[current_scene_idx_].get()))
            scene->play_all_animations();
    auto entity = scenes_[current_scene_idx_]->get_mutable_selected_entity();
    if (entity->has_animation_component())
    {
        auto animation_component = entity->get_mutable_pointer_animation_component();
        animation_component->set_custom_tick_per_second(time_context.tps);
        animation_component->set_fps(time_context.fps);

        if (time_context.is_clicked_play)
        {
            animation_component->play();
        }
        if (time_context.is_clicked_stop)
        {
            animation_component->stop();
        }
    }
}
void Pixel3D::update_resources()
{
    glcpp::Exporter exporter;
    auto &shared_resources = scenes_[current_scene_idx_]->get_mutable_ref_shared_resources();
    auto entity = scenes_[current_scene_idx_]->get_mutable_selected_entity();
    auto &ui_context = ui_->get_mutable_context();
    auto &menu_context = ui_context.menu_context;
    auto &time_context = ui_context.timeline_context;
    auto &properties_context = ui_context.properties_context;
    if (pending_json_.valid() && pending_json_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            auto animation = pending_json_.get();
            if (animation && !animation->get_name_bone_map().empty())
            {
                int id = shared_resources->add_animation(animation);
                const bool target_matches = !pending_live_play_ ||
                    (current_scene_idx_ == pending_live_scene_ && entity == pending_live_entity_);
                if (entity && entity->get_mutable_model() && target_matches)
                {
                    entity->set_animation_component(animation, id);
                    if (pending_live_play_)
                    {
                        entity->get_mutable_pointer_animation_component()->play();
                    }
                }
            }
            else ui_->set_import_error("Animation JSON has no valid bone keys.");
        }
        catch (...) { ui_->set_import_error("Animation JSON could not be loaded."); }
        pending_live_play_ = false;
        pending_live_entity_ = nullptr;
    }
    ui_->set_importing(pending_json_.valid());
    if (menu_context.clicked_import_model)
    {
        auto extension = fs::u8path(menu_context.path).extension().u8string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extension == ".json")
        {
            if (!pending_json_.valid())
            {
                auto path = menu_context.path;
                auto rig = CopyAutoRig(entity);
                pending_json_ = std::async(std::launch::async, [path, rig]() {
                    return LoadJsonWithHands(path, rig);
                });
                ui_->set_importing(true);
            }
            return;
        }
        std::pair<bool, bool> result = shared_resources->add_model_or_animation_by_path(menu_context.path.c_str());
        if (!result.first && !result.second)
            ui_->set_import_error("Import failed. Check the file format and path.");
        if (result.first)
        {
#ifndef NDEBUG
            std::cout << "import model\n";
#endif
            auto model = shared_resources->back_mutable_model();
            auto *main_scene = dynamic_cast<MainScene *>(scenes_[current_scene_idx_].get());
            if (main_scene)
                entity = main_scene->add_model_entity(model, shared_resources->get_models_size() - 1);
            exporter.to_json(model.get(), "model.json");
        }

        if (result.second)
        {
#ifndef NDEBUG
            std::cout << "import animation\n";
#endif
            auto animation = shared_resources->back_mutable_animation();
            if (entity)
                entity->set_animation_component(animation, shared_resources_->get_animations_size() - 1);
        }
    }
    else
    {
        if (properties_context.delete_animation_idx >= 0)
        {
            const int delete_idx = properties_context.delete_animation_idx;
            if (auto *main_scene = dynamic_cast<MainScene *>(scenes_[current_scene_idx_].get()))
                main_scene->remove_animation_resource(delete_idx);
            shared_resources->remove_animation(delete_idx);
            properties_context.delete_animation_idx = -1;
            properties_context.animation_idx = entity->get_animation_id();
        }
        int current_animation_idx = entity->get_animation_id();
        int animation_idx = properties_context.animation_idx;
        if (animation_idx >= 0 && animation_idx != current_animation_idx && animation_idx < shared_resources->get_animations_size())
        {
#ifndef NDEBUG
            std::cout << "animation id: " << animation_idx << " <-> " << entity->get_model_id() << std::endl;
#endif
            auto animation = shared_resources->get_mutable_animation(animation_idx);
            entity->set_animation_component(animation, animation_idx);
        }
        if (properties_context.model_idx >= 0 && properties_context.model_idx != entity->get_model_id())
        {
#ifndef NDEBUG
            std::cout << "model id: " << properties_context.model_idx << " <-> " << entity->get_model_id() << std::endl;
#endif
            auto model = shared_resources->get_mutable_model(properties_context.model_idx);
            entity->set_model(model, properties_context.model_idx);
            exporter.to_json(model.get(), "model.json");
        }
    }
    if (menu_context.clicked_export_animation)
    {
        menu_context.clicked_export_animation = false;
        if (!menu_context.export_path.empty() && entity->has_animation_component())
        {
            exporter.to_json(entity->get_mutable_pointer_animation_component()->get_mutable_animation(), menu_context.export_path.c_str());
        }
        menu_context.export_path.clear();
    }
    if (menu_context.clicked_export_fbx)
    {
        menu_context.clicked_export_fbx = false;
        if (!menu_context.export_path.empty() && entity->has_animation_component() && entity->get_mutable_model())
        {
            const bool exported = exporter.to_fbx(entity->get_mutable_model(), entity->get_mutable_pointer_animation_component()->get_mutable_animation(), menu_context.export_path.c_str());
            if (!exported)
                ui_->set_import_error("FBX animation export failed.");
        }
        menu_context.export_path.clear();
    }
    if (menu_context.clicked_export_sprites)
    {
        menu_context.clicked_export_sprites = false;
        auto *scene = dynamic_cast<MainScene *>(scenes_[current_scene_idx_].get());
        if (scene)
            if (!scene->export_sprite_sequence(menu_context.export_path,
                                               time_context.sprite_start_frame,
                                               time_context.sprite_end_frame,
                                               menu_context.sprites_zip,
                                               time_context.sprite_width, time_context.sprite_height))
            {
#ifdef _WIN32
                MessageBoxW(nullptr, L"시퀀스 저장에 실패했습니다. 애니메이션과 저장 위치를 확인하세요.",
                            L"Pixel3D", MB_OK | MB_ICONERROR);
#endif
            }
        menu_context.export_path.clear();
    }
}
void Pixel3D::process_buttons()
{
    auto &time_context = ui_->get_mutable_context().timeline_context;
    if (time_context.is_clicked_live)
    {
        time_context.is_clicked_live = false;
        if (live_enabled_)
        {
            std::error_code ec;
            fs::create_directories(fs::current_path() / ".pixel3d-live", ec);
            std::ofstream(fs::current_path() / ".pixel3d-live" / "stop").put('1');
            // Keep listening until the worker has finalized any active recording.
            live_stopping_ = true;
        }
        else if (!mp2mm_.is_running())
        {
            auto *entity = scenes_[current_scene_idx_]->get_mutable_selected_entity();
            if (entity && entity->get_mutable_model() && entity->has_bone())
            {
                std::error_code ec;
                auto dir = fs::current_path() / ".pixel3d-live";
                fs::create_directories(dir, ec);
                fs::remove(dir / "stop", ec);
                // Old versions left a single-frame preview JSON behind.
                fs::remove(dir / "pose.json", ec);
                fs::remove(dir / "pose.frame", ec);
                fs::remove(dir / "pose.frame.tmp", ec);
                fs::remove(dir / "recording.ready", ec);
                glcpp::Exporter exporter;
                exporter.to_json(entity->get_mutable_model(), "model.json");
                if (mp2mm_.open(true))
                {
                    live_enabled_ = true;
                    live_scene_ = current_scene_idx_;
                    live_entity_ = entity;
                    live_stamp_ = {};
                }
            }
        }
    }
    update_live();
    time_context.live_active = live_enabled_;
    time_context.live_stopping = live_stopping_;
    time_context.capture_busy = mp2mm_.is_running();
    if (time_context.is_clicked_mp2mm && !mp2mm_.is_running() && !live_enabled_)
    {
        auto *entity = scenes_[current_scene_idx_]->get_mutable_selected_entity();
        if (entity && entity->get_mutable_model() && entity->has_bone())
        {
            glcpp::Exporter exporter;
            exporter.to_json(entity->get_mutable_model(), "model.json");
            mp2mm_.open();
        }
    }
}
void Pixel3D::update_live()
{
    if (!live_enabled_) return;
    auto stop_live = [this]() {
        std::error_code ec;
        std::ofstream(fs::current_path() / ".pixel3d-live" / "stop").put('1');
        live_enabled_ = false;
        live_stopping_ = false;
    };
    if (current_scene_idx_ != live_scene_ ||
        scenes_[current_scene_idx_]->get_mutable_selected_entity() != live_entity_)
    { stop_live(); return; }
    static auto next_poll = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (now < next_poll) return;
    next_poll = now + std::chrono::milliseconds(50);
    auto directory = fs::current_path() / ".pixel3d-live";
    std::error_code ec;
    // The marker contains the selected output path, never animation data.
    auto marker = directory / "recording.ready";
    if (fs::exists(marker, ec))
    {
        if (pending_json_.valid()) return;
        std::ifstream input(marker, std::ios::binary);
        const std::string path((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        input.close();
        if (path.empty() || !fs::is_regular_file(fs::u8path(path), ec))
        {
            ui_->set_import_error("The recorded animation file could not be found.");
            fs::remove(marker, ec);
            return;
        }
        pending_live_play_ = true;
        pending_live_scene_ = live_scene_;
        pending_live_entity_ = live_entity_;
        auto rig = CopyAutoRig(scenes_[current_scene_idx_]->get_mutable_selected_entity());
        pending_json_ = std::async(std::launch::async, [path, rig]() {
            return LoadJsonWithHands(path, rig);
        });
        fs::remove(marker, ec);
        stop_live();
        return;
    }
    if (!mp2mm_.is_running()) { live_enabled_ = false; live_stopping_ = false; return; }
    if (live_stopping_) return;
    auto path = directory / "pose.frame";
    ec.clear();
    auto stamp = fs::last_write_time(path, ec);
    if (ec || stamp == live_stamp_) return;
    auto utf8 = path.u8string();
    auto animation = std::make_shared<glcpp::JsonAnimation>(reinterpret_cast<const char *>(utf8.c_str()));
    if (animation->get_name_bone_map().empty()) return;
    auto *entity = scenes_[current_scene_idx_]->get_mutable_selected_entity();
    entity->set_animation_component(animation, -1);
    entity->get_mutable_pointer_animation_component()->stop();
    live_stamp_ = stamp;
}
void Pixel3D::pre_draw()
{
    process_input(window_->get_handle());

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, window_->get_width(), window_->get_height());
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
void Pixel3D::draw_scene()
{
    size_t size = scenes_.size();
    for (size_t i = 0; i < size; i++)
    {
        std::string scene_name = std::string("scene") + std::to_string(i + 1);
        scenes_[i]->pre_draw();
        ui_->draw_scene(scene_name, scenes_[i].get());
        if (ui_->is_scene_layer_hovered(scene_name))
        {
            current_scene_idx_ = i;
        }
    }
}
void Pixel3D::post_draw()
{
    glfwSwapBuffers(window_->get_handle());

    glfwPollEvents();
}

void Pixel3D::process_input(GLFWwindow *window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        scenes_[current_scene_idx_]->get_mutable_ref_camera()->process_keyboard(glcpp::FORWARD, delta_frame_);
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        scenes_[current_scene_idx_]->get_mutable_ref_camera()->process_keyboard(glcpp::BACKWARD, delta_frame_);
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        scenes_[current_scene_idx_]->get_mutable_ref_camera()->process_keyboard(glcpp::LEFT, delta_frame_);
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        scenes_[current_scene_idx_]->get_mutable_ref_camera()->process_keyboard(glcpp::RIGHT, delta_frame_);
}

void Pixel3D::mouse_callback(GLFWwindow *window, double xposIn, double yposIn)
{
    auto app = static_cast<Pixel3D *>(glfwGetWindowUserPointer(window));
    if (app->is_pressed_ && app->scenes_.size() > app->current_scene_idx_)
    {
        app->scenes_[app->current_scene_idx_]->get_mutable_ref_camera()->process_mouse_movement((static_cast<float>(yposIn) - app->prev_mouse_.y) / 3.6f, (static_cast<float>(xposIn) - app->prev_mouse_.x) / 3.6f);
        app->prev_mouse_.x = xposIn;
        app->prev_mouse_.y = yposIn;
    }
    if (app->is_pressed_scroll_ && app->scenes_.size() > app->current_scene_idx_)
    {
        app->scenes_[app->current_scene_idx_]->get_mutable_ref_camera()->process_mouse_scroll_press((static_cast<float>(yposIn) - app->prev_mouse_.y), (static_cast<float>(xposIn) - app->prev_mouse_.x), app->delta_frame_);
        app->prev_mouse_.x = xposIn;
        app->prev_mouse_.y = yposIn;
    }
    app->cur_mouse_.x = xposIn;
    app->cur_mouse_.y = yposIn;
}

void Pixel3D::mouse_btn_callback(GLFWwindow *window, int button, int action, int mods)
{
    auto app = static_cast<Pixel3D *>(glfwGetWindowUserPointer(window));
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS && app->ui_ && app->ui_->is_scene_layer_hovered("scene" + std::to_string(app->current_scene_idx_ + 1)))
    {
        app->prev_mouse_.x = app->cur_mouse_.x;
        app->prev_mouse_.y = app->cur_mouse_.y;
        app->is_pressed_ = true;
    }
    else if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE)
    {
        app->is_pressed_ = false;
    }
    if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_PRESS && app->ui_ && app->ui_->is_scene_layer_hovered("scene" + std::to_string(app->current_scene_idx_ + 1)))
    {
        app->prev_mouse_.x = app->cur_mouse_.x;
        app->prev_mouse_.y = app->cur_mouse_.y;
        app->is_pressed_scroll_ = true;
    }
    else if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_RELEASE)
    {
        app->is_pressed_scroll_ = false;
    }
}

void Pixel3D::scroll_callback(GLFWwindow *window, double xoffset, double yoffset)
{
    auto app = static_cast<Pixel3D *>(glfwGetWindowUserPointer(window));
    if (app->scenes_.size() > app->current_scene_idx_ && app->ui_ && app->ui_->is_scene_layer_hovered("scene" + std::to_string(app->current_scene_idx_ + 1)))
        app->scenes_[app->current_scene_idx_]->get_mutable_ref_camera()->process_mouse_scroll(yoffset);
}
