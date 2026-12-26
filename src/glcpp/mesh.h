#ifndef MESH_H
#define MESH_H

#include <glad/glad.h> // holds all OpenGL type declarations

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <string>
#include <vector>

#define MAX_BONE_INFLUENCE 4

namespace glcpp
{
    class Shader;
    struct Vertex
    {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 tex_coords;
        glm::vec4 color{1.0f};
        // tangent
        glm::vec3 tangent;
        // bitangent
        glm::vec3 bitangent;
        // bone indexes which will influence this vertex
        int bone_ids[MAX_BONE_INFLUENCE];
        // weights from each bone
        float weights[MAX_BONE_INFLUENCE];
        int rigid_bone_id{-1};

        Vertex()
            : tex_coords(glm::vec2(0.0f, 0.0f))
        {
            init_bone();
        }

        void init_bone()
        {
            for (int i = 0; i < MAX_BONE_INFLUENCE; i++)
            {
                bone_ids[i] = -1;
                weights[i] = 0.0f;
            }
        }
        void set_bone(int boneId, float weight)
        {
            if (weight <= 0.0f) return;
            for (int i = 0; i < MAX_BONE_INFLUENCE; i++)
            {
                if (bone_ids[i] < 0)
                {
                    bone_ids[i] = boneId;
                    weights[i] = weight;
                    break;
                }
            }
        }
        void set_position(const glm::vec3 &vec)
        {
            position = vec;
        }
        void set_normal(const glm::vec3 &vec)
        {
            normal = vec;
        }
        void set_texture_coords(const glm::vec2 &vec)
        {
            tex_coords = vec;
        }
        void set_color(const glm::vec4 &value) { color = value; }
        void set_tangent(const glm::vec3 &vec)
        {
            tangent = vec;
        }
        void set_bitangent(const glm::vec3 &vec)
        {
            bitangent = vec;
        }
    };
    struct Texture
    {
        unsigned int id{0};
        std::string type{""};
        std::string path{""};
    };

    class Mesh
    {

    public:
        Mesh(std::vector<Vertex> vertices, std::vector<unsigned int> indices, std::vector<Texture> textures,
             const glm::vec4 &material_color = glm::vec4(0.82f, 0.78f, 0.68f, 1.0f));
        ~Mesh() = default;
        void draw(Shader &shader);
        void set_bind_node(const std::string &name, const glm::mat4 &transform)
        { node_name_ = name; inverse_bind_node_ = glm::inverse(transform); }
        const std::string &get_node_name() const { return node_name_; }
        const glm::mat4 &get_inverse_bind_node() const { return inverse_bind_node_; }
        void set_bone_palette(std::vector<int> palette) { bone_palette_ = std::move(palette); }
        const std::vector<int> &get_bone_palette() const { return bone_palette_; }
        void set_surface(const glm::vec3 &specular, const glm::vec3 &emission, float shininess)
        { specular_ = specular; emission_ = emission; shininess_ = shininess; }
        void set_mask_color(const glm::vec3 &color) { mask_color_ = color; }

    private:
        std::vector<Vertex> vertices_;
        std::vector<unsigned int> indices_;
        std::vector<Texture> textures_;
        glm::vec4 material_color_;
        glm::vec3 specular_{0.15f};
        glm::vec3 emission_{0.0f};
        glm::vec3 mask_color_{1.0f};
        float shininess_{32.0f};
        std::string node_name_;
        std::vector<int> bone_palette_;
        glm::mat4 inverse_bind_node_{1.0f};
        unsigned int VAO_, VBO_, EBO_;

        // setup vao, vbo, ebo => vertex attribute
        void setup_mesh();
    };
}

#endif
