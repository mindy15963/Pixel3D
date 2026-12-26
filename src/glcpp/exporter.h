#ifndef SRC_GLCPP_EXPORTEER_H
#define SRC_GLCPP_EXPORTEER_H

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <json/json.h>

#include <utility>
#include <memory>
#include <string>
#include <vector>
#include <string>

struct aiScene;

namespace glcpp
{
    class Model;
    class Animation;
    struct ModelNode;
    class Animation;
    class Framebuffer;
    class Exporter
    {
    public:
        Exporter() = default;
        ~Exporter() = default;
        bool to_png(Framebuffer *framebuffer, const char *save_path);
        std::vector<unsigned char> png_bytes(Framebuffer *framebuffer, int output_width = 0, int output_height = 0, int color_levels = 0);
        void to_json(Model *model, const char *save_path);
        void to_json(Animation *animation, const char *save_path);
        bool to_fbx(Model *model, Animation *animation, const char *save_path);
        // void to_glft2(const char *save_path);

    private:
        Json::Value dfs(ModelNode *node, const std::string &parent_name);
        Json::Value get_quat_json(const glm::quat &r);
        Json::Value get_vec_json(const glm::vec3 &p);
    };
}

#endif
