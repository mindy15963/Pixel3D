#include "model.h"

#include <glad/glad.h>
#include <stb/stb_image.h>

#include <string>
#include <fstream>
#include <sstream>
#include <iostream>
#include <map>
#include <vector>
#include <filesystem>
#include <json/json.h>
#include <cmath>
#include <numeric>
#include <tuple>
#include <algorithm>
#include <cctype>
#include <functional>
#include <set>

#include "shader.h"
#include "utility.hpp"
#include "component/animation_component.h"

namespace glcpp
{
    // Mechanical shells often have mixed skin weights across tiny seams.
    // Find welded connected shells and choose one joint per shell for rigid
    // playback. The original skin weights remain available for other clips.
    static void AssignRigidParts(const aiMesh *mesh, std::vector<Vertex> &vertices,
                                 const std::map<std::string, std::vector<BoneInfo>> &offsets,
                                 bool mechanical_rig)
    {
        std::vector<unsigned> parent(vertices.size());
        std::iota(parent.begin(), parent.end(), 0);
        auto find = [&](unsigned i) {
            while (parent[i] != i) { parent[i] = parent[parent[i]]; i = parent[i]; }
            return i;
        };
        auto join = [&](unsigned a, unsigned b) { a = find(a); b = find(b); if (a != b) parent[b] = a; };
        std::map<std::tuple<long long, long long, long long>, unsigned> positions;
        for (unsigned i = 0; i < vertices.size(); ++i)
        {
            const auto &p = vertices[i].position;
            auto key = std::make_tuple(std::llround(p.x * 10000), std::llround(p.y * 10000), std::llround(p.z * 10000));
            auto entry = positions.emplace(key, i);
            if (!entry.second) join(i, entry.first->second);
        }
        for (unsigned i = 0; i < mesh->mNumFaces; ++i)
        {
            const auto &face = mesh->mFaces[i];
            for (unsigned j = 1; j < face.mNumIndices; ++j) join(face.mIndices[0], face.mIndices[j]);
        }
        std::map<unsigned, std::map<int, double>> scores;
        for (unsigned i = 0; i < vertices.size(); ++i)
            for (int j = 0; j < MAX_BONE_INFLUENCE; ++j)
                if (vertices[i].bone_ids[j] >= 0 && vertices[i].weights[j] > 0)
                    scores[find(i)][vertices[i].bone_ids[j]] += vertices[i].weights[j];
        std::map<unsigned, int> dominant;
        std::set<int> root_controls;
        if (mechanical_rig)
            for (const auto &entry : offsets)
                if (entry.first == "root.x" || entry.first == "root" || entry.first == "RootNode")
                    for (const auto &bone : entry.second) root_controls.insert(bone.id);
        for (const auto &component : scores)
        {
            double best = -1, total = 0;
            for (const auto &bone : component.second)
            {
                total += bone.second;
                if (bone.second > best) { best = bone.second; dominant[component.first] = bone.first; }
            }
            if (total <= 0)
                dominant.erase(component.first);
            else if (root_controls.count(dominant[component.first]))
            {
                // A root control can have large imported weights while the
                // shell belongs to an animated hip or spine joint.
                double next = 0;
                int next_id = -1;
                for (const auto &bone : component.second)
                    if (!root_controls.count(bone.first) && bone.second > next)
                    { next = bone.second; next_id = bone.first; }
                if (next_id >= 0 && next >= total * 0.1)
                    dominant[component.first] = next_id;
            }
        }
        for (unsigned i = 0; i < vertices.size(); ++i)
        {
            auto it = dominant.find(find(i));
            if (it != dominant.end()) vertices[i].rigid_bone_id = it->second;
        }
    }
    Model::Model(const char *path, const aiScene *scene)
    {
        load_model(path, scene);
    }

    Model::Model(const char *path)
    {
        load_model(path);
    }

    Model::~Model()
    {
        if (bone_texture_) glDeleteTextures(1, &bone_texture_);
        if (bone_buffer_) glDeleteBuffers(1, &bone_buffer_);
        root_node_.reset();
    }

    void Model::load_model(const char *path)
    {
        Assimp::Importer import;
        unsigned int assimp_read_flag = aiProcess_Triangulate |
                                        aiProcess_GenUVCoords |
                                        aiProcess_ValidateDataStructure |
                                        aiProcess_GenNormals |
                                        aiProcess_CalcTangentSpace;
        assimp_read_flag |= aiProcess_LimitBoneWeights;
        assimp_read_flag |= aiProcess_JoinIdenticalVertices;

        import.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
        const aiScene *scene = import.ReadFile(path, assimp_read_flag);

        // aiProcess_MakeLeftHanded;
        if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode)
        {
            root_node_ = nullptr;

#ifndef NDEBUG
            std::cout << "ERROR::ASSIMP::" << import.GetErrorString() << "\n";
#endif
            return;
        }
        load_model(path, scene);
    }

    void Model::load_model(const char *path, const aiScene *scene)
    {
        directory_ = std::filesystem::u8path(path);
        name_ = directory_.filename().u8string();
        // Optional material colors exported from the source application.
        // The sidecar is scoped to this file and never affects other models.
        auto palette_path = directory_;
        palette_path.replace_extension(".pixel3d-materials.json");
        std::ifstream palette_file(palette_path);
        Json::Value palette;
        Json::CharReaderBuilder reader;
        std::string errors;
        if (palette_file && Json::parseFromStream(reader, palette_file, &palette, &errors) && palette.isObject())
        {
            rigid_parts_ = palette.get("__rigidParts", false).asBool();
            for (const auto &name : palette.getMemberNames())
            {
                const auto &entry = palette[name];
                const auto &color = entry.isObject() ? entry["color"] : entry;
                if (!color.isArray() || color.size() != 4) continue;
                glm::vec4 value(1.0f);
                bool valid = true;
                for (unsigned int i = 0; i < 4; ++i)
                {
                    if (!color[i].isNumeric() || !std::isfinite(color[i].asFloat())) { valid = false; break; }
                    value[i] = std::clamp(color[i].asFloat(), 0.0f, 1.0f);
                }
                if (valid)
                {
                    material_colors_[name] = value;
                    if (entry.isObject() && entry["mask"].isString() && entry["maskColor"].isArray() && entry["maskColor"].size() >= 3)
                    {
                        const auto &c = entry["maskColor"];
                        if (c[0].isNumeric() && c[1].isNumeric() && c[2].isNumeric())
                            material_masks_[name] = {entry["mask"].asString(), glm::vec3(c[0].asFloat(), c[1].asFloat(), c[2].asFloat())};
                    }
                }
            }
        }
        // This mechanical rig has separately connected armor shells whose
        // imported skin weights stretch across distant joints. Enable rigid
        // shell playback for this rig family unless the sidecar overrides it.
        {
            bool left_arm = false, left_thigh = false, right_arm = false, right_thigh = false;
            std::function<void(const aiNode *)> inspect = [&](const aiNode *node) {
                std::string name = node->mName.C_Str();
                std::transform(name.begin(), name.end(), name.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                left_arm |= name == "arm_stretch.l";
                right_arm |= name == "arm_stretch.r";
                left_thigh |= name == "thigh_stretch.l";
                right_thigh |= name == "thigh_stretch.r";
                for (unsigned i = 0; i < node->mNumChildren; ++i) inspect(node->mChildren[i]);
            };
            inspect(scene->mRootNode);
            mechanical_rig_ = left_arm && right_arm && left_thigh && right_thigh;
            if (!palette.isObject() || !palette.isMember("__rigidParts"))
                rigid_parts_ = mechanical_rig_;
        }
        root_inverse_ = glm::inverse(AiMatToGlmMat(scene->mRootNode->mTransformation));
        bool has_skin = false;
        for (unsigned i = 0; i < scene->mNumMeshes; ++i) has_skin |= scene->mMeshes[i]->HasBones();
        if (!has_skin)
        {
            glm::vec3 low(std::numeric_limits<float>::max()), high(std::numeric_limits<float>::lowest());
            std::function<void(const aiNode *, const glm::mat4 &)> bounds =
                [&](const aiNode *node, const glm::mat4 &parent) {
                    glm::mat4 transform = parent * AiMatToGlmMat(node->mTransformation);
                    for (unsigned i = 0; i < node->mNumMeshes; ++i)
                    {
                        const auto *mesh = scene->mMeshes[node->mMeshes[i]];
                        for (unsigned j = 0; j < mesh->mNumVertices; ++j)
                        {
                            glm::vec3 p = glm::vec3(transform * glm::vec4(AiVecToGlmVec(mesh->mVertices[j]), 1));
                            low = glm::min(low, p); high = glm::max(high, p);
                        }
                    }
                    for (unsigned i = 0; i < node->mNumChildren; ++i) bounds(node->mChildren[i], transform);
                };
            bounds(scene->mRootNode, root_inverse_);
            float h = high.y - low.y;
            if (std::isfinite(h) && h > 0.0001f && (high.x-low.x)/h > .65f && (high.x-low.x)/h < 1.6f)
            {
                std::vector<glm::vec3> rig_vertices;
                float upper_min = high.x, upper_max = low.x, lower_min = high.x, lower_max = low.x;
                float top_min = high.x, top_max = low.x;
                std::function<void(const aiNode *, const glm::mat4 &)> profile =
                    [&](const aiNode *node, const glm::mat4 &parent) {
                        glm::mat4 transform = parent * AiMatToGlmMat(node->mTransformation);
                        for (unsigned i = 0; i < node->mNumMeshes; ++i)
                        {
                            const auto *mesh = scene->mMeshes[node->mMeshes[i]];
                            for (unsigned j = 0; j < mesh->mNumVertices; ++j)
                            {
                                glm::vec3 p = glm::vec3(transform * glm::vec4(AiVecToGlmVec(mesh->mVertices[j]), 1));
                                rig_vertices.push_back(p);
                                float y = (p.y-low.y)/h;
                                if (y > .68f && y < .88f) { upper_min=std::min(upper_min,p.x); upper_max=std::max(upper_max,p.x); }
                                if (y > .10f && y < .40f) { lower_min=std::min(lower_min,p.x); lower_max=std::max(lower_max,p.x); }
                                if (y > .91f) { top_min=std::min(top_min,p.x); top_max=std::max(top_max,p.x); }
                            }
                        }
                        for (unsigned i = 0; i < node->mNumChildren; ++i) profile(node->mChildren[i], transform);
                    };
                profile(scene->mRootNode, root_inverse_);
                if (upper_max-upper_min > .60f*h && lower_max-lower_min > 0 &&
                    lower_max-lower_min < .50f*h && top_max-top_min > 0 && top_max-top_min < .35f*h)
                {
                    auto_rig_.create(low, high, rig_vertices);
                    for (auto &joint : auto_rig_.joints)
                    {
                        joint.bone_id = bone_count_++;
                        BoneInfo info{joint.bone_id, glm::translate(glm::mat4(1), -joint.position)};
                        bone_info_map_[joint.name] = info;
                        bone_offsets_[joint.name].push_back(info);
                    }
                }
            }
        }
        process_node(root_node_, scene->mRootNode, scene, root_inverse_);
        if (is_auto_rigged())
        {
            std::vector<std::shared_ptr<ModelNode>> nodes;
            for (const auto &joint : auto_rig_.joints)
            {
                glm::vec3 local = joint.position;
                if (joint.parent >= 0) local -= auto_rig_.joints[joint.parent].position;
                auto node = std::make_shared<ModelNode>(glm::translate(glm::mat4(1), local), joint.name, 0);
                if (joint.parent < 0) root_node_->childrens.push_back(node);
                else nodes[joint.parent]->childrens.push_back(node);
                nodes.push_back(node);
            }
        }
        bind_bone_matrices_.assign(bone_count_, glm::mat4(1.0f));
        build_bind_pose(root_node_.get(), root_inverse_);
        use_bind_pose();
        textures_loaded_.clear();
    }

    void Model::build_bind_pose(const ModelNode *node, const glm::mat4 &parent)
    {
        const glm::mat4 transform = parent * node->initial_transformation;
        bind_node_transforms_[node->name] = transform;
        if (auto offsets = get_bone_offsets(node->name))
            for (const auto &bone : *offsets)
                bind_bone_matrices_[bone.id] = transform * bone.offset;
        for (const auto &child : node->childrens)
            build_bind_pose(child.get(), transform);
    }

    void Model::process_node(std::shared_ptr<ModelNode> &model_node, aiNode *ai_node, const aiScene *scene,
                             const glm::mat4 &parent_transform)
    {
        node_count_++;
        std::string model_name = std::string(ai_node->mName.C_Str());
        model_name = model_name.substr(model_name.find_last_of(':') + 1);
        auto find_mixamorig = model_name.find("mixamorig");
        if (find_mixamorig != std::string::npos)
        {
            model_name = model_name.substr(find_mixamorig + 9);
        }
        const glm::mat4 node_transform = parent_transform * AiMatToGlmMat(ai_node->mTransformation);
        model_node.reset(new ModelNode(AiMatToGlmMat(ai_node->mTransformation),
                                       model_name,
                                       ai_node->mNumChildren));

        // process all the node's meshes (if any)
        for (unsigned int i = 0; i < ai_node->mNumMeshes; i++)
        {
            aiMesh *mesh = scene->mMeshes[ai_node->mMeshes[i]];
            meshes_.emplace_back(process_mesh(mesh, scene, node_transform));
            if (!mesh->HasBones() && !is_auto_rigged() && std::abs(glm::determinant(node_transform)) > 0.0000001f)
                meshes_.back().set_bind_node(model_name, node_transform);
        }
        // then do the same for each of its children
        for (unsigned int i = 0; i < ai_node->mNumChildren; i++)
        {
            process_node(model_node->childrens[i], ai_node->mChildren[i], scene, node_transform);
        }
    }

    void Model::get_ai_node_for_anim(aiNode *ai_node, ModelNode *model_node, aiNode *parent_ai_node)
    {
        ai_node->mName = aiString(model_node->name.c_str());
        ai_node->mTransformation = GlmMatToAiMat(model_node->initial_transformation);
        ai_node->mParent = parent_ai_node;
        ai_node->mNumChildren = model_node->childrens.size();
        ai_node->mChildren = new aiNode *[ai_node->mNumChildren];

        for (unsigned int i = 0; i < ai_node->mNumChildren; i++)
        {
            ai_node->mChildren[i] = new aiNode();
            get_ai_node_for_anim(ai_node->mChildren[i], model_node->childrens[i].get(), ai_node);
        }
    }

    void Model::get_ai_root_node_for_anim(aiNode *ai_root_node)
    {
        get_ai_node_for_anim(ai_root_node, root_node_.get(), NULL);
    }

    Mesh Model::process_mesh(aiMesh *mesh, const aiScene *scene, const glm::mat4 &node_transform)
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        std::vector<Texture> textures;
        aiMaterial *material = scene->mMaterials[mesh->mMaterialIndex];
        unsigned int diffuse_uv = 0;
        aiString diffuse_path;
        if (material->GetTexture(aiTextureType_BASE_COLOR, 0, &diffuse_path, nullptr, &diffuse_uv) != AI_SUCCESS)
            material->GetTexture(aiTextureType_DIFFUSE, 0, &diffuse_path, nullptr, &diffuse_uv);
        if (diffuse_uv >= AI_MAX_NUMBER_OF_TEXTURECOORDS || !mesh->mTextureCoords[diffuse_uv])
            diffuse_uv = 0;

        // process vertex
        for (unsigned int i = 0; i < mesh->mNumVertices; i++)
        {
            Vertex vertex;
            glm::vec3 position = AiVecToGlmVec(mesh->mVertices[i]);
            if (!mesh->HasBones())
                position = glm::vec3(node_transform * glm::vec4(position, 1.0f));
            vertex.set_position(position);
            bounds_min_ = glm::min(bounds_min_, position);
            bounds_max_ = glm::max(bounds_max_, position);
            if (mesh->mNormals)
            {
                glm::vec3 normal = AiVecToGlmVec(mesh->mNormals[i]);
                if (!mesh->HasBones())
                    normal = glm::normalize(glm::transpose(glm::inverse(glm::mat3(node_transform))) * normal);
                vertex.set_normal(normal);
            }
            if (mesh->mTextureCoords[diffuse_uv])
            {
                vertex.set_texture_coords(glm::vec2{mesh->mTextureCoords[diffuse_uv][i].x, mesh->mTextureCoords[diffuse_uv][i].y});
            }
            if (mesh->mColors[0])
            {
                const aiColor4D color = mesh->mColors[0][i];
                vertex.set_color(glm::vec4(color.r, color.g, color.b, color.a));
            }
            if (mesh->mTangents)
            {
                glm::vec3 tangent(mesh->mTangents[i].x, mesh->mTangents[i].y, mesh->mTangents[i].z);
                if (!mesh->HasBones())
                    tangent = glm::normalize(glm::mat3(node_transform) * tangent);
                vertex.set_tangent(tangent);
            }
            if (mesh->mBitangents)
            {
                glm::vec3 bitangent(mesh->mBitangents[i].x, mesh->mBitangents[i].y, mesh->mBitangents[i].z);
                if (!mesh->HasBones())
                    bitangent = glm::normalize(glm::mat3(node_transform) * bitangent);
                vertex.set_bitangent(bitangent);
            }

            vertices.push_back(vertex);
        }

        if (is_auto_rigged() && !mesh->HasBones())
        {
            for (auto &vertex : vertices)
                for (const auto &weight : auto_rig_.weights(vertex.position))
                    if (weight.first >= 0) vertex.set_bone(auto_rig_.joints[weight.first].bone_id, weight.second);
        }
        else process_bone(mesh, scene, vertices);
        if (mesh->HasBones()) AssignRigidParts(mesh, vertices, bone_offsets_, mechanical_rig_);
        // The shader has a per-draw palette. Remap global bone IDs so a model
        // with many independently bound parts cannot exceed its uniform limit.
        std::map<int, int> local_ids;
        std::vector<int> palette;
        for (auto &vertex : vertices)
        {
            for (int &id : vertex.bone_ids)
                if (id >= 0)
                {
                    auto inserted = local_ids.emplace(id, static_cast<int>(palette.size()));
                    if (inserted.second) palette.push_back(id);
                    id = inserted.first->second;
                }
        }
        for (auto &vertex : vertices)
            if (vertex.rigid_bone_id >= 0)
            {
                auto it = local_ids.find(vertex.rigid_bone_id);
                vertex.rigid_bone_id = it == local_ids.end() ? -1 : it->second;
            }

        // process indices
        for (unsigned int i = 0; i < mesh->mNumFaces; i++)
        {
            aiFace face = mesh->mFaces[i];
            for (unsigned int j = 0; j < face.mNumIndices; j++)
                indices.push_back(face.mIndices[j]);
        }

        // process material
        glm::vec4 material_color(0.82f, 0.78f, 0.68f, 1.0f);
        aiColor4D base_color;
        if (aiGetMaterialColor(material, AI_MATKEY_BASE_COLOR, &base_color) == AI_SUCCESS ||
            aiGetMaterialColor(material, AI_MATKEY_COLOR_DIFFUSE, &base_color) == AI_SUCCESS)
            material_color = glm::vec4(base_color.r, base_color.g, base_color.b, base_color.a);
        aiString material_name;
        glm::vec3 mask_color(1.0f);
        if (material->Get(AI_MATKEY_NAME, material_name) == AI_SUCCESS)
        {
            auto color = material_colors_.find(material_name.C_Str());
            if (color != material_colors_.end()) material_color = color->second;
        }

        std::vector<Texture> diffuseMaps = load_material_textures(material, scene, aiTextureType_BASE_COLOR, "texture_diffuse");
        if (diffuseMaps.empty())
            diffuseMaps = load_material_textures(material, scene, aiTextureType_DIFFUSE, "texture_diffuse");
        if (!diffuseMaps.empty())
            material_color = glm::vec4(1.0f);
        textures.insert(textures.end(), diffuseMaps.begin(), diffuseMaps.end());

        std::vector<Texture> specularMaps = load_material_textures(material, scene, aiTextureType_SPECULAR, "texture_specular");
        textures.insert(textures.end(), specularMaps.begin(), specularMaps.end());

        std::vector<Texture> normalMaps = load_material_textures(material, scene, aiTextureType_HEIGHT, "texture_normal");
        textures.insert(textures.end(), normalMaps.begin(), normalMaps.end());

        std::vector<Texture> heightMaps = load_material_textures(material, scene, aiTextureType_AMBIENT, "texture_height");
        textures.insert(textures.end(), heightMaps.begin(), heightMaps.end());

        auto mask = material_masks_.find(material_name.C_Str());
        if (mask != material_masks_.end())
        {
            Texture texture;
            texture.path = mask->second.first;
            texture.type = "texture_mask";
            for (const auto &loaded : textures_loaded_)
                if (loaded.path == texture.path) { texture.id = loaded.id; break; }
            if (!texture.id)
            {
                texture.id = TextureFromFile(texture.path.c_str(), directory_, scene);
                if (texture.id) textures_loaded_.push_back(texture);
            }
            if (texture.id) textures.push_back(texture);
            mask_color = mask->second.second;
        }

        Mesh result(vertices, indices, textures, material_color);
        result.set_mask_color(mask_color);
        aiColor4D specular(0.15f, 0.15f, 0.15f, 1.0f), emission(0, 0, 0, 1);
        float shininess = 32.0f;
        aiGetMaterialColor(material, AI_MATKEY_COLOR_SPECULAR, &specular);
        aiGetMaterialColor(material, AI_MATKEY_COLOR_EMISSIVE, &emission);
        unsigned int count = 1;
        aiGetMaterialFloatArray(material, AI_MATKEY_SHININESS, &shininess, &count);
        result.set_surface(glm::vec3(specular.r, specular.g, specular.b),
                           glm::vec3(emission.r, emission.g, emission.b), shininess);
        result.set_bone_palette(std::move(palette));
        return result;
    }

    void Model::process_bone(aiMesh *mesh, const aiScene *scene, std::vector<Vertex> &vertices)
    {
        auto &bone_info_map = bone_info_map_;
        int &bone_count = bone_count_;
        int bone_num = mesh->mNumBones;
        for (int bone_idx = 0; bone_idx < bone_num; ++bone_idx)
        {
            int bone_id = -1;
            std::string bone_name = mesh->mBones[bone_idx]->mName.C_Str();
            bone_name = bone_name.substr(bone_name.find_last_of(':') + 1);
            auto find_mixamorig = bone_name.find("mixamorig");
            if (find_mixamorig != std::string::npos)
            {
                bone_name = bone_name.substr(find_mixamorig + 9);
            }
            const glm::mat4 offset = AiMatToGlmMat(mesh->mBones[bone_idx]->mOffsetMatrix);
            auto &offsets = bone_offsets_[bone_name];
            for (const auto &entry : offsets)
            {
                float difference = 0.0f;
                for (int column = 0; column < 4; ++column)
                    for (int row = 0; row < 4; ++row)
                        difference += std::abs(entry.offset[column][row] - offset[column][row]);
                if (difference < 0.0001f)
                {
                    bone_id = entry.id;
                    break;
                }
            }
            if (bone_id < 0)
            {
                BoneInfo new_bone_info{};
                new_bone_info.id = bone_count;
                new_bone_info.offset = offset;
                offsets.push_back(new_bone_info);
                if (bone_info_map.find(bone_name) == bone_info_map.end())
                    bone_info_map[bone_name] = new_bone_info;
                bone_id = bone_count;
                bone_count++;
            }

            assert(bone_id != -1);

            auto weights = mesh->mBones[bone_idx]->mWeights;
            int weights_num = mesh->mBones[bone_idx]->mNumWeights;

            for (int weight_idx = 0; weight_idx < weights_num; ++weight_idx)
            {
                int vertex_id = weights[weight_idx].mVertexId;
                float weight = weights[weight_idx].mWeight;

                assert(static_cast<size_t>(vertex_id) <= vertices.size());
                vertices[vertex_id].set_bone(bone_id, weight);
            }
        }
    }

    std::vector<Texture> Model::load_material_textures(aiMaterial *mat, const aiScene *scene, aiTextureType type,
                                                       std::string typeName)
    {
        std::vector<Texture> textures;
        for (unsigned int i = 0; i < mat->GetTextureCount(type); i++)
        {
            aiString str;
            mat->GetTexture(type, i, &str);
            bool skip = false;
            for (unsigned int j = 0; j < textures_loaded_.size(); j++)
            {
                if (std::strcmp(textures_loaded_[j].path.data(), str.C_Str()) == 0)
                {
                    if (textures_loaded_[j].id)
                    {
                        Texture reused = textures_loaded_[j];
                        reused.type = typeName;
                        textures.push_back(reused);
                    }
                    skip = true;
                    break;
                }
            }
            if (!skip)
            { // if texture hasn't been loaded already, load it
                Texture texture;
                texture.id = TextureFromFile(str.C_Str(), directory_, scene);
                texture.type = typeName;
                texture.path = std::string(str.C_Str());
                if (texture.id)
                    textures.push_back(texture);
                textures_loaded_.push_back(texture); // add to loaded textures
            }
        }
        return textures;
    }

    unsigned int TextureFromFile(const char *path, const std::filesystem::path &directory, const aiScene *scene)
    {
        const std::filesystem::path texture_path = std::filesystem::u8path(path ? path : "");
        std::filesystem::path resolved_path = texture_path;
        const std::filesystem::path model_directory = directory.parent_path();
        if (!texture_path.is_absolute())
        {
            resolved_path = model_directory / texture_path;
        }
        if (!std::filesystem::exists(resolved_path) && !texture_path.empty())
        {
            const auto filename = texture_path.filename();
            const std::filesystem::path candidates[] = {
                model_directory / filename,
                model_directory / "textures" / filename,
                model_directory / (directory.stem().wstring() + L".fbm") / filename
            };
            for (const auto &candidate : candidates)
                if (std::filesystem::exists(candidate))
                {
                    resolved_path = candidate;
                    break;
                }
        }

        unsigned int textureID = 0;

        int width = 0, height = 0, nrComponents = 0;
        unsigned char *data = nullptr;
        std::vector<unsigned char> encoded_file;
        std::ifstream texture_file(resolved_path, std::ios::binary | std::ios::ate);
        if (texture_file)
        {
            const auto file_size = texture_file.tellg();
            if (file_size > 0 && file_size <= std::numeric_limits<int>::max())
            {
                encoded_file.resize(static_cast<size_t>(file_size));
                texture_file.seekg(0, std::ios::beg);
                if (texture_file.read(reinterpret_cast<char *>(encoded_file.data()), file_size))
                {
                    data = stbi_load_from_memory(encoded_file.data(), static_cast<int>(encoded_file.size()),
                                                 &width, &height, &nrComponents, 4);
                }
            }
        }
        if (data)
        {
            glGenTextures(1, &textureID);
            glBindTexture(GL_TEXTURE_2D, textureID);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glGenerateMipmap(GL_TEXTURE_2D);

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
        else if (scene)
        {
            if (auto texture = scene->GetEmbeddedTexture(path))
            {
                LoadMemory(texture, &textureID);
            }
            else
            {
#ifndef NDEBUG
                std::cout << "Texture failed to load at path: "
                          << ":" << path << "\n";
#endif
            }
        }
        stbi_image_free(data);

        return textureID;
    }

    void LoadMemory(const aiTexture *texture, unsigned int *id)
    {
        unsigned char *image_data = nullptr;
        int width = 0, height = 0, components_per_pixel = 0;
        std::vector<unsigned char> raw_rgba;
        if (texture->mHeight == 0)
        {
            image_data = stbi_load_from_memory(reinterpret_cast<unsigned char *>(texture->pcData),
                                               texture->mWidth,
                                               &width,
                                               &height,
                                               &components_per_pixel,
                                               4);
            if (image_data)
                components_per_pixel = 4;
        }
        else
        {
            width = static_cast<int>(texture->mWidth);
            height = static_cast<int>(texture->mHeight);
            components_per_pixel = 4;
            raw_rgba.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);
            for (size_t i = 0; i < static_cast<size_t>(width) * static_cast<size_t>(height); ++i)
            {
                raw_rgba[i * 4u + 0u] = texture->pcData[i].r;
                raw_rgba[i * 4u + 1u] = texture->pcData[i].g;
                raw_rgba[i * 4u + 2u] = texture->pcData[i].b;
                raw_rgba[i * 4u + 3u] = texture->pcData[i].a;
            }
            image_data = raw_rgba.data();
        }

        if (!image_data || width <= 0 || height <= 0)
        {
            if (texture->mHeight == 0)
                stbi_image_free(image_data);
            return;
        }

        if (!*id)
            glGenTextures(1, id);
        glBindTexture(GL_TEXTURE_2D, *id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image_data);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        glGenerateMipmap(GL_TEXTURE_2D);

        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);

        glBindTexture(GL_TEXTURE_2D, 0);
        if (texture->mHeight == 0)
            stbi_image_free(image_data);
    }
}
namespace glcpp
{
    void Model::draw(Shader &shader, const glm::mat4 &view, const glm::mat4 &projection, const glm::mat4 &transform)
    {
        shader.use();
        shader.set_mat4("projection", projection);
        shader.set_mat4("view", view);
        shader.set_mat4("model", transform);
        shader.set_int("useRigidParts", rigid_parts_ && rigid_pose_ ? 1 : 0);
        shader.set_int("useDualQuaternionSkinning", is_auto_rigged() ? 1 : 0);
        // Keep the buffer sampler on a distinct unit even for unskinned meshes.
        if (!bone_buffer_)
        {
            glGenBuffers(1, &bone_buffer_);
            glGenTextures(1, &bone_texture_);
            GLint units = 0;
            glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &units);
            bone_texture_unit_ = units - 1;
            const glm::mat4 identity(1.0f);
            glBindBuffer(GL_TEXTURE_BUFFER, bone_buffer_);
            glBufferData(GL_TEXTURE_BUFFER, sizeof(identity), &identity, GL_STREAM_DRAW);
        }
        glActiveTexture(GL_TEXTURE0 + bone_texture_unit_);
        glBindTexture(GL_TEXTURE_BUFFER, bone_texture_);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, bone_buffer_);
        shader.set_int("boneMatrixBuffer", bone_texture_unit_);
        glActiveTexture(GL_TEXTURE0);
        for (auto &mesh : meshes_)
        {
            glm::mat4 rigid(1.0f);
            auto node = node_transforms_.find(mesh.get_node_name());
            if (!mesh.get_node_name().empty() && node != node_transforms_.end())
                rigid = node->second * mesh.get_inverse_bind_node();
            shader.set_mat4("rigidTransform", rigid);
            const auto &palette = mesh.get_bone_palette();
            int matrix_count = 0;
            if (!palette.empty() && !bone_matrices_.empty())
            {
                std::vector<glm::mat4> matrices;
                matrices.reserve(palette.size());
                for (int id : palette)
                    matrices.push_back(bone_matrices_[id]);
                glBindBuffer(GL_TEXTURE_BUFFER, bone_buffer_);
                glBufferData(GL_TEXTURE_BUFFER, matrices.size() * sizeof(glm::mat4), matrices.data(), GL_STREAM_DRAW);
                matrix_count = static_cast<int>(matrices.size());
            }
            shader.set_int("boneMatrixCount", matrix_count);
            mesh.draw(shader);
        }
    }

    void Model::draw(Shader &shader)
    {
        for (unsigned int i = 0; i < meshes_.size(); i++)
            meshes_[i].draw(shader);
    }

    std::map<std::string, BoneInfo> &Model::get_mutable_bone_info_map()
    {
        return bone_info_map_;
    }

    const std::map<std::string, BoneInfo> &Model::get_bone_info_map() const
    {
        return bone_info_map_;
    }

    const BoneInfo *Model::get_pointer_bone_info(const std::string &bone_name) const
    {
        auto it = bone_info_map_.find(bone_name);
        if (it != bone_info_map_.end())
        {
            return &it->second;
        }
        return nullptr;
    }

    const std::vector<BoneInfo> *Model::get_bone_offsets(const std::string &bone_name) const
    {
        auto it = bone_offsets_.find(bone_name);
        return it == bone_offsets_.end() ? nullptr : &it->second;
    }

    int &Model::get_mutable_bone_count()
    {
        return bone_count_;
    }

    const ModelNode *Model::get_root_node() const
    {
        return root_node_.get();
    }
    std::shared_ptr<ModelNode> &Model::get_mutable_root_node()
    {
        return root_node_;
    }
    const std::string &Model::get_name() const
    {
        return name_;
    }
}
