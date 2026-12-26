#include "exporter.h"
#include "framebuffer.h"
#include "model.h"
#include "anim/animation.hpp"
#include <assimp/Exporter.hpp>
#include <assimp/scene.h>
#include "utility.hpp"

#include <stb/stb_image.h>
#include <stb/stb_image_write.h>
#include <json/json.h>

#include <fstream>
#include <filesystem>
#include <set>
#include <map>

namespace glcpp
{
    bool Exporter::to_png(Framebuffer *framebuffer, const char *save_path)
    {
        if (!framebuffer || !save_path || !*save_path)
            return false;
        auto bytes = png_bytes(framebuffer);
        std::ofstream out(std::filesystem::u8path(save_path), std::ios::binary);
        if (!bytes.empty() && out)
            out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return !bytes.empty() && out.good();
    }

    std::vector<unsigned char> Exporter::png_bytes(Framebuffer *framebuffer, int output_width, int output_height, int color_levels)
    {
        std::vector<unsigned char> bytes;
        if (!framebuffer) return bytes;
        const auto format = framebuffer->get_format();
        const int channels = format == GL_RGBA ? 4 : format == GL_RGB ? 3 : 0;
        const auto width = framebuffer->get_width(), height = framebuffer->get_height();
        if (!channels || !width || !height) return bytes;
        std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * channels);
        GLint previous_fbo, previous_pack;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous_fbo);
        glGetIntegerv(GL_PACK_ALIGNMENT, &previous_pack);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer->get_fbo());
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, width, height, format, GL_UNSIGNED_BYTE, pixels.data());
        glPixelStorei(GL_PACK_ALIGNMENT, previous_pack);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, previous_fbo);
        // Quantize RGB only. Alpha remains unchanged.
        if (color_levels >= 2 && color_levels <= 256)
        {
            const int steps = color_levels - 1;
            unsigned char lut[256];
            for (int i = 0; i < 256; ++i)
                lut[i] = static_cast<unsigned char>(((i * steps + 127) / 255 * 255 + steps / 2) / steps);
            for (size_t i = 0; i < pixels.size(); i += channels)
                for (int c = 0; c < 3; ++c) pixels[i + c] = lut[pixels[i + c]];
        }
        const unsigned char *source = pixels.data();
        std::vector<unsigned char> resized;
        int write_width = static_cast<int>(width), write_height = static_cast<int>(height);
        if (output_width > 0 && output_height > 0 &&
            (output_width != write_width || output_height != write_height))
        {
            write_width = output_width;
            write_height = output_height;
            resized.resize(static_cast<size_t>(write_width) * write_height * channels);
            // Nearest-neighbor preserves the pixel-art edges at the requested size.
            for (int y = 0; y < write_height; ++y)
                for (int x = 0; x < write_width; ++x)
                {
                    size_t from = (static_cast<size_t>(y) * height / write_height * width +
                                   static_cast<size_t>(x) * width / write_width) * channels;
                    size_t to = (static_cast<size_t>(y) * write_width + x) * channels;
                    for (int c = 0; c < channels; ++c) resized[to + c] = pixels[from + c];
                }
            source = resized.data();
        }
        stbi_flip_vertically_on_write(true);
        auto append = [](void *context, void *data, int size) {
            auto &out = *static_cast<std::vector<unsigned char> *>(context);
            auto first = static_cast<unsigned char *>(data);
            out.insert(out.end(), first, first + size);
        };
        if (!stbi_write_png_to_func(append, &bytes, write_width, write_height, channels, source, write_width * channels))
            bytes.clear();
        return bytes;
    }
    void Exporter::to_json(Model *model, const char *save_path)
    {
        Json::Value result_json;
        result_json["node"] = dfs(model->get_mutable_root_node().get(), "");
        result_json["name"] = "model";
        std::ofstream json_stream(std::filesystem::u8path(save_path), std::ofstream::binary);
        json_stream << result_json.toStyledString();
        if (json_stream.is_open())
        {
            json_stream.close();
        }
    }
    void Exporter::to_json(Animation *animation, const char *save_path)
    {
        if (!animation || !save_path)
            return;

        Json::Value result;
        result["name"] = animation->get_name();
        result["duration"] = animation->get_duration();
        result["ticksPerSecond"] = animation->get_ticks_per_second();
        if (animation->uses_local_delta())
            result["transformSpace"] = "localDelta";
        result["frames"] = Json::arrayValue;

        auto &bones = animation->get_mutable_name_bone_map();
        std::map<float, Json::Value> frames;
        for (auto &entry : bones)
        {
            auto *bone = entry.second.get();
            for (float time : bone->get_mutable_time_list())
            {
                Json::Value frame_bone;
                frame_bone["name"] = bone->get_bone_name();
                if (auto *position = bone->get_mutable_pointer_positions(time))
                    frame_bone["position"] = get_vec_json(*position);
                if (auto *rotation = bone->get_mutable_pointer_rotations(time))
                    frame_bone["rotation"] = get_quat_json(*rotation);
                if (auto *scale = bone->get_mutable_pointer_scales(time))
                    frame_bone["scale"] = get_vec_json(*scale);
                auto &frame = frames[time];
                if (frame.isNull())
                {
                    frame["time"] = time;
                    frame["bones"] = Json::arrayValue;
                }
                frame["bones"].append(frame_bone);
            }
        }
        for (auto &frame : frames)
            result["frames"].append(frame.second);

        std::ofstream json_stream(std::filesystem::u8path(save_path), std::ofstream::binary);
        if (json_stream)
            json_stream << result.toStyledString();
    }
    bool Exporter::to_fbx(Model *model, Animation *animation, const char *save_path)
    {
        if (!model || !animation || !save_path || !model->get_root_node())
            return false;

        // Export an animation-only FBX: the model's full node hierarchy and
        // the selected clip are included so a DCC tool can retarget/apply it.
        aiScene scene;
        scene.mRootNode = new aiNode();
        model->get_ai_root_node_for_anim(scene.mRootNode);
        scene.mNumAnimations = 1;
        scene.mAnimations = new aiAnimation *[1];
        scene.mAnimations[0] = new aiAnimation();
        animation->get_ai_animation(scene.mAnimations[0], scene.mRootNode);

        Assimp::Exporter assimp_exporter;
        const aiExportDataBlob *blob = assimp_exporter.ExportToBlob(&scene, "fbx");
        if (!blob) return false;
        std::ofstream out(std::filesystem::u8path(save_path), std::ios::binary);
        out.write(static_cast<const char *>(blob->data), static_cast<std::streamsize>(blob->size));
        return out.good();
    }
    Json::Value Exporter::dfs(ModelNode *node, const std::string &parent_name)
    {
        Json::Value node_json;
        auto &transform = node->initial_transformation;
        const auto &[t, r, s] = glcpp::DecomposeTransform(transform);
        node_json["name"] = node->name;
        node_json["position"] = get_vec_json(t);
        node_json["rotation"] = get_quat_json(r);
        node_json["scale"] = get_vec_json(s);
        node_json["parent_name"] = parent_name;
        node_json["child"] = Json::arrayValue;
        for (auto &sub_node : node->childrens)
        {
            node_json["child"].append(dfs(sub_node.get(), node->name));
        }
        return node_json;
    }
    Json::Value Exporter::get_quat_json(const glm::quat &r)
    {
        Json::Value ret_json;
        ret_json["w"] = r.w;
        ret_json["x"] = r.x;
        ret_json["y"] = r.y;
        ret_json["z"] = r.z;
        return ret_json;
    }
    Json::Value Exporter::get_vec_json(const glm::vec3 &p)
    {
        Json::Value ret_json;
        ret_json["x"] = p.x;
        ret_json["y"] = p.y;
        ret_json["z"] = p.z;
        return ret_json;
    }
}
