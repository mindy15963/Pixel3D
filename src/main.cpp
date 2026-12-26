#include "pixel3d.h"
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#endif

int main()
{
#ifdef _WIN32
    wchar_t executable_path[MAX_PATH]{};
    const DWORD path_length = GetModuleFileNameW(nullptr, executable_path, MAX_PATH);
    if (path_length > 0 && path_length < MAX_PATH)
        std::filesystem::current_path(std::filesystem::path(executable_path).parent_path());
#endif
    setlocale(LC_ALL, ".utf8");
    Pixel3D::get_instance()->init(1400, 800, "Pixel3D");
    Pixel3D::get_instance()->loop();
    Pixel3D::destroy_instance();
    return 0;
}
