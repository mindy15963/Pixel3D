#ifndef GLCPP_ZIP_WRITER_H
#define GLCPP_ZIP_WRITER_H

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace glcpp
{
    // ZIP32 archive with UTF-8 names and raw DEFLATE entries.
    class ZipWriter
    {
    public:
        explicit ZipWriter(const std::filesystem::path &path);
        bool add(const std::string &name, const std::vector<unsigned char> &data);
        bool finish();
    private:
        struct Entry { std::string name; uint32_t crc, compressed, size, offset; };
        std::ofstream stream_;
        std::vector<Entry> entries_;
        void u16(uint16_t value);
        void u32(uint32_t value);
    };
}
#endif
