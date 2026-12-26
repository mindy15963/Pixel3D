#ifndef SRC_PIXEL3D_H
#define SRC_PIXEL3D_H

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <future>
namespace glcpp { class Animation; }
#include "glcpp/application.hpp"
#include "mp2mm.h"

struct GLFWwindow;
class Scene;
class SharedResources;

namespace ui
{
    class MainLayer;
}

class Pixel3D : public glcpp::Application<Pixel3D>
{
    template <typename T>
    friend class glcpp::Application;

private:
    Pixel3D();

public:
    virtual ~Pixel3D();
    virtual void init(uint32_t width, uint32_t height, const std::string &title) override;
    void init_window(uint32_t width, uint32_t height, const std::string &title);
    void init_callback();
    void init_ui();
    void init_shared_resources();
    void init_scene(uint32_t width, uint32_t height);

    virtual void loop() override;
    void update();
    void update_window();
    void update_time();
    void update_resources();
    void process_buttons();

    void pre_draw();
    void draw_scene();
    void post_draw();
    void process_input(GLFWwindow *window);

    static void framebuffer_size_callback(GLFWwindow *window, int width, int height);
    static void mouse_callback(GLFWwindow *window, double xposIn, double yposIn);
    static void mouse_btn_callback(GLFWwindow *window, int button, int action, int mods);
    static void scroll_callback(GLFWwindow *window, double xoffset, double yoffset);
    // mouse event
    bool is_pressed_ = false;
    bool is_pressed_scroll_ = false;
    glm::vec2 prev_mouse_{-1.0f, -1.0f}, cur_mouse_{-1.0f, -1.0f};    
    uint32_t current_scene_idx_ = 0u;
    std::unique_ptr<ui::MainLayer> ui_;
    // timing
    float start_time_ = 0.0f;
    float delta_frame_ = 0.0f;
    float last_frame_ = 0.0f;
    float fps_ = 0.0f;
    int frames_ = 0;    
    std::vector<std::shared_ptr<Scene>> scenes_;

private:

    std::shared_ptr<SharedResources> shared_resources_;

    Mp2mm mp2mm_;
    bool pending_live_play_{false};
    uint32_t pending_live_scene_{0};
    const void *pending_live_entity_{nullptr};
    bool live_enabled_{false};
    bool live_stopping_{false};
    uint32_t live_scene_{0};
    const void *live_entity_{nullptr};
    std::filesystem::file_time_type live_stamp_{};
    void update_live();
    std::future<std::shared_ptr<glcpp::Animation>> pending_json_;
};

#endif
