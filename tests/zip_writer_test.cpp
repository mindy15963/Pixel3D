#include "../src/glcpp/zip_writer.h"

int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    auto path = std::filesystem::u8path(argv[1]).parent_path() / std::filesystem::u8path(u8"한글_시퀀스.zip");
    glcpp::ZipWriter writer(path);
    const std::vector<unsigned char> data{'t', 'e', 's', 't'};
    return writer.add(u8"프레임_000001.png", data) && writer.finish() ? 0 : 2;
}
