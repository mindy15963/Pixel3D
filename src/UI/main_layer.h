#ifndef UI_IMGUI_MENU_BAR_LAYER_H
#define UI_IMGUI_MENU_BAR_LAYER_H

#include "model_property_layer.h"
#include "timeline_layer.h"
#include "hierarchy_layer.h"

#include <string>
#include <memory>
#include <map>
struct GLFWwindow;

class Scene;
class SharedResources;

namespace glcpp
{
    class Entity;
}

namespace ui
{
    class SceneLayer;

    struct MenuContext
    {
        bool clicked_import_model{false};
        bool clicked_export_animation{false};
        bool clicked_export_fbx{false};
        bool clicked_export_sprites{false};
        bool sprites_zip{true};
        std::string path{""};
        std::string export_path{""};
        std::string import_error{};
    };

    struct UiContext
    {
        MenuContext menu_context{};
        TimelineContext timeline_context{};
        PropertiesContext properties_context{};
    };
    /**
     * @brief dock + menu bar(import, export)
     *
     */
    class MainLayer
    {
    public:
        MainLayer();
        ~MainLayer();

        void init(GLFWwindow *window);
        void begin();
        void end();
        void draw_dock(float fps);
        void draw_scene(const std::string &title, Scene *scene);
        void draw_model_properties(Scene *scene);
        void draw_hierarchy_layer(glcpp::Entity *entity);
        void draw_timeline(Scene *scene);
        void set_importing(bool value) { importing_ = value; }
        void set_import_error(std::string value) { import_error_ = std::move(value); }

        bool is_scene_layer_hovered(const std::string &title);

        const UiContext &get_context() const;
        UiContext &get_mutable_context();

    private:
        bool importing_{false};
        std::string import_error_;
        void shutdown();
        void draw_menu_bar(float fps);
        // https://www.fluentcpp.com/2017/09/22/make-pimpl-using-unique_ptr/
        std::map<std::string, std::unique_ptr<SceneLayer>> scene_layer_map_;
        HierarchyLayer hierarchy_layer_{};
        ModelPropertyLayer property_layer_{};
        TimelineLayer timeline_layer_{};
        UiContext context_{};
    };
}

#endif
