/**
  // json 형태
{
    "fileName": "sample/mixamo_dance.gif",
    "duration": 1,
    "ticksPerSecond": 1,
    "frames": [
        {
            "time": 0,
            "bones": [
                {
                    "name": "neck",
                    "rotation": {
                        "w": 1.0,
                        "x": 0.1,
                        "y": 0.2,
                        "z": 0.3
                    },
                    "position": {
                        "x": 0.0,
                        "y": 0.0,
                        "z": 0.0
                    },
                    "scale": {
                        "x": 1.0,
                        "y": 1.0,
                        "z": 1.0
                    }
                }
            ]
        }
    ]
}
 */
#ifndef GLCPP_ANIM_JSON_ANIMATION_HPP
#define GLCPP_ANIM_JSON_ANIMATION_HPP

#include <json/json.h>
#include <fstream>
#include "animation.hpp"
#include "../hand_retarget.hpp"
#include <optional>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <filesystem>
#include <cmath>
#include <cstdlib>

namespace glcpp
{
  class JsonAnimation : public Animation
  {
  public:
    JsonAnimation() = delete;
    JsonAnimation(const char *animation_path)
        : Animation(animation_path)
    {
      init();
    }
    ~JsonAnimation()
    {
      name_bone_map_.clear();
    }

    void retarget_auto_rig_hands(const AutoRig &rig)
    {
      if (!local_delta_ || rig.joints.empty()) return;
      retarget_rig_ = rig;
      if (hand_frames_.empty()) return;
      std::map<std::string, std::unique_ptr<Bone>> tracks;
      for (const auto &sample : hand_frames_)
      {
        for (const char *side : {"Left", "Right"})
        {
          const auto &landmarks = sample.second[side];
          if (!landmarks.isArray() || landmarks.size() != 21) continue;
          std::array<glm::vec3,21> points;
          for (size_t i=0; i<points.size(); ++i)
            points[i] = glm::vec3(read_float(landmarks[static_cast<Json::ArrayIndex>(i)]["x"],0),
                                  read_float(landmarks[static_cast<Json::ArrayIndex>(i)]["y"],0),
                                  read_float(landmarks[static_cast<Json::ArrayIndex>(i)]["z"],0));
          for (const auto &entry : RetargetAutoRigHand(rig, std::string(side)=="Left", points))
          {
            auto &track = tracks[entry.first];
            if (!track) { track = std::make_unique<Bone>(); track->set_name(entry.first); }
            track->push_position(glm::vec3(0),sample.first);
            track->push_rotation(entry.second,sample.first);
            track->push_scale(glm::vec3(1),sample.first);
          }
        }
      }
      for (auto &entry : tracks)
      {
        entry.second->init_time_list();
        name_bone_map_[entry.first] = std::move(entry.second);
      }
    }

    void reload() override
    {
#ifndef NDEBUG
      std::cout << "relaod: json" << std::endl;
#endif
      destroy();
      init();
      if (retarget_rig_) retarget_auto_rig_hands(*retarget_rig_);
    }

  private:
    void destroy()
    {
      name_bone_map_.clear();
      hand_frames_.clear();
    }
    std::vector<std::pair<float, Json::Value>> hand_frames_;
    std::optional<AutoRig> retarget_rig_;
    void init()
    {
      try
      {
        std::filesystem::path path = std::filesystem::u8path((path_).c_str());
        name_ = path.filename().u8string();
        type = AnimationType::Json;
        Json::Value root;
#ifndef NDEBUG
        std::cout << "init json: " << path_ << std::endl;
#endif
        std::ifstream anim_stream(path, std::ifstream::in | std::ifstream::binary);
        if (!anim_stream.is_open())
          return;
        anim_stream.seekg(0, std::ios::end);
        const auto size = anim_stream.tellg();
        if (size <= 0) return;
        std::string contents(static_cast<size_t>(size), '\0');
        anim_stream.seekg(0, std::ios::beg);
        if (!anim_stream.read(contents.data(), size)) return;
        Json::CharReaderBuilder builder;
        builder["collectComments"] = false;
        std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
        std::string errors;
        if (reader->parse(contents.data(), contents.data() + contents.size(), &root, &errors))
        {
          duration_ = read_float(root["duration"], 0.0f);
          local_delta_ = root.get("transformSpace", "").asString() == "localDelta";
          ticks_per_second_ = read_float(root["ticksPerSecond"], 1.0f);
          const Json::Value &frames = root["frames"];
          if (frames.isArray())
            process_frames(frames);
        }
      }
      catch (std::exception &e)
      {
#ifndef NDEBUG
        std::cout << e.what() << std::endl;
#endif
      }
    }
    void process_frames(const Json::Value &frames)
    {
      try
      {
        uint32_t size = static_cast<uint32_t>(frames.size());
        for (uint32_t idx = 0; idx < size; idx++)
        {
          float time = read_float(frames[idx]["time"], 0.0f);
          if (frames[idx]["hands"].isObject())
            hand_frames_.emplace_back(time, frames[idx]["hands"]);
          const auto &bones = frames[idx]["bones"];
          if (bones != "null")
          {
            process_bones(bones, time);
          }
        }
        for (auto &name_bone : name_bone_map_)
        {
          name_bone.second->init_time_list();
        }
      }
      catch (std::exception &e)
      {
#ifndef NDEBUG
        std::cout << e.what() << std::endl;
#endif
      }
    }
    void process_bones(const Json::Value &bones, float time)
    {
      try
      {
        uint32_t size = static_cast<uint32_t>(bones.size());

        for (uint32_t idx = 0; idx < size; idx++)
        {
          Bone *bone;
          std::string bone_name = bones[idx].get("name", "").asString();
          auto it = name_bone_map_.find(bone_name);
          if (it != name_bone_map_.end())
          {
            bone = it->second.get();
          }
          else
          {
            name_bone_map_[bone_name] = std::make_unique<Bone>();
            bone = name_bone_map_[bone_name].get();
            bone->set_name(bone_name);
          }
          bone->push_position(get_position(bones[idx]["position"]), time);
          bone->push_rotation(get_rotation(bones[idx]["rotation"]), time);
          bone->push_scale(get_scale(bones[idx]["scale"]), time);
        }
      }
      catch (std::exception &e)
      {
#ifndef NDEBUG
        std::cout << e.what() << std::endl;
#endif
      }
    }
    static float read_float(const Json::Value &value, float fallback)
    {
      if (value.isNumeric())
      {
        const double number = value.asDouble();
        return std::isfinite(number) ? static_cast<float>(number) : fallback;
      }
      if (value.isString())
      {
        const std::string text = value.asString();
        char *end = nullptr;
        const double number = std::strtod(text.c_str(), &end);
        if (end != text.c_str() && *end == '\0' && std::isfinite(number))
          return static_cast<float>(number);
      }
      return fallback;
    }
    glm::vec3 get_position(const Json::Value &bone)
    {
      return glm::vec3(read_float(bone["x"], 0.0f), read_float(bone["y"], 0.0f), read_float(bone["z"], 0.0f));
    }
    glm::quat get_rotation(const Json::Value &bone)
    {
      glm::quat rotation(read_float(bone["w"], 1.0f), read_float(bone["x"], 0.0f), read_float(bone["y"], 0.0f), read_float(bone["z"], 0.0f));
      const float length = glm::length(rotation);
      return length > 0.00001f ? glm::normalize(rotation) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    glm::vec3 get_scale(const Json::Value &bone)
    {
      return glm::vec3(read_float(bone["x"], 1.0f), read_float(bone["y"], 1.0f), read_float(bone["z"], 1.0f));
    }
  };
}

#endif
