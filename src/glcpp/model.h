#ifndef GLCPP_MODEL_H
#define GLCPP_MODEL_H

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include <filesystem>
#include <map>
#include <string>
#include <limits>

#include "component/transform_component.h"

#include "mesh.h"
#include "auto_rig.hpp"

namespace glcpp
{
    class Animation;
    class AnimationComponent;
    class Shader;
    // can't load "../"
    unsigned int TextureFromFile(const char *path, const std::filesystem::path &directory, const aiScene *scene);
    void LoadMemory(const aiTexture *texture, unsigned int *id);
    struct BoneInfo
    {
        /*id is index in finalBoneMatrices*/
        int id;

        /*offset matrix transforms vertex from model space to bone space*/
        glm::mat4 offset;

        const glm::mat4 &get_offset() const
        {
            return offset;
        }
        const int &get_id() const
        {
            return id;
        }
    };
    struct ModelNode
    {
        glm::mat4 initial_transformation;
        std::string name;
        std::vector<std::shared_ptr<ModelNode>> childrens;
        ModelNode(const glm::mat4 &initial_transform, const std::string &node_name, unsigned int num_children)
            : initial_transformation(initial_transform), name(node_name)
        {
            childrens.resize(num_children);
        }
        ~ModelNode()
        {
            childrens.clear();
        }
    };

    /**
     * load_model => process_node => process_mesh(mesh... vertices, indices, textures...)
     */
    class Model
    {
    public:
        Model(const char *path);
        Model(const char *path, const aiScene *scene);
        ~Model();

        void draw(Shader &shader, const glm::mat4 &view, const glm::mat4 &projection, const glm::mat4 &transform);
        void draw(Shader &shader);

        const std::map<std::string, BoneInfo> &get_bone_info_map() const;
        const BoneInfo *get_pointer_bone_info(const std::string &bone_name) const;
        const std::vector<BoneInfo> *get_bone_offsets(const std::string &bone_name) const;
        std::map<std::string, BoneInfo> &get_mutable_bone_info_map();
        int &get_mutable_bone_count();
        const ModelNode *get_root_node() const;
        std::shared_ptr<ModelNode> &get_mutable_root_node();
        void get_ai_node_for_anim(aiNode *ai_node, ModelNode *model_node, aiNode *parent_ai_node);
        void get_ai_root_node_for_anim(aiNode *ai_node);
        const std::string &get_name() const;
        const glm::vec3 &get_bounds_min() const { return bounds_min_; }
        const glm::vec3 &get_bounds_max() const { return bounds_max_; }
        const glm::mat4 &get_root_inverse() const { return root_inverse_; }
        void set_node_transform(const std::string &name, const glm::mat4 &transform) { node_transforms_[name] = transform; }
        void set_bone_matrices(const std::vector<glm::mat4> &matrices) { bone_matrices_ = matrices; }
        int get_bone_count() const { return bone_count_; }
        bool &rigid_parts() { return rigid_parts_; }
        bool is_auto_rigged() const { return !auto_rig_.joints.empty(); }
        const AutoRig &get_auto_rig() const { return auto_rig_; }
        void set_rigid_pose(bool value) { rigid_pose_ = value; }
        void use_bind_pose() { node_transforms_ = bind_node_transforms_; bone_matrices_ = bind_bone_matrices_; rigid_pose_ = false; }

    private:
        void load_model(const char *path);
        void load_model(const char *path, const aiScene *scene);
        /**
         * @brief 루트노드를 처음에 입력받아, 자식노드들을 순회하면서 메쉬들을 찾음
         *
         * @param node
         * @param scene
         */
        void process_node(std::shared_ptr<ModelNode> &model_node, aiNode *ai_node, const aiScene *scene,
                          const glm::mat4 &parent_transform);
        /**
         * @brief 모든 vertex 데이터를 얻고, mesh의 indices를 얻고, 연관된 material(texture) 데이터를 얻음
         *
         * @param mesh
         * @param scene
         * @return Mesh
         */
        Mesh process_mesh(aiMesh *mesh, const aiScene *scene, const glm::mat4 &node_transform);
        /**
         * @brief bone_info_map_에 bone 데이터를 넣고, vertex에 영향을 주는 bone과 그의 영향(가중치)을 집어넣음
         *
         * @param mesh
         * @param scene
         * @param vertices
         */
        void process_bone(aiMesh *mesh, const aiScene *scene, std::vector<Vertex> &vertices);

        std::vector<Texture> load_material_textures(aiMaterial *mat, const aiScene *scene, aiTextureType type,
                                                    std::string typeName);
        std::shared_ptr<ModelNode> root_node_;
        std::vector<Mesh> meshes_;
        std::map<std::string, glm::mat4> node_transforms_;
        std::map<std::string, glm::mat4> bind_node_transforms_;
        std::vector<glm::mat4> bone_matrices_;
        std::vector<glm::mat4> bind_bone_matrices_;
        unsigned int bone_buffer_{0};
        unsigned int bone_texture_{0};
        int bone_texture_unit_{0};
        void build_bind_pose(const ModelNode *node, const glm::mat4 &parent);
        std::map<std::string, BoneInfo> bone_info_map_;
        std::map<std::string, std::vector<BoneInfo>> bone_offsets_;
        std::filesystem::path directory_;
        std::vector<Texture> textures_loaded_;
        std::map<std::string, glm::vec4> material_colors_;
        std::map<std::string, std::pair<std::string, glm::vec3>> material_masks_;
        bool rigid_parts_{false};
        bool mechanical_rig_{false};
        AutoRig auto_rig_;
        bool rigid_pose_{false};
        std::string name_;
        int bone_count_ = 0;
        int node_count_ = 0;
        glm::mat4 root_inverse_{1.0f};
        glm::vec3 bounds_min_{std::numeric_limits<float>::max()};
        glm::vec3 bounds_max_{std::numeric_limits<float>::lowest()};
    };
};

#endif
