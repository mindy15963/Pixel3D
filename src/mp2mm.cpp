#include "mp2mm.h"
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#endif

Mp2mm::~Mp2mm()
{
    if (worker_.joinable())
    {
        worker_.join();
    }
}
void Mp2mm::executeProcess(std::string process_name, std::string arg, std::atomic<bool> &is_done)
{

    std::filesystem::path process = std::filesystem::u8path(process_name);
#ifdef _WIN32
    std::wstring command = L"\"" + process.wstring() + L"\"";
    if (!arg.empty())
    {
        int wide_size = MultiByteToWideChar(CP_UTF8, 0, arg.c_str(), -1, nullptr, 0);
        std::wstring wide_arg(static_cast<size_t>(wide_size), L'\0');
        if (wide_size > 0)
        {
            MultiByteToWideChar(CP_UTF8, 0, arg.c_str(), -1, wide_arg.data(), wide_size);
            wide_arg.resize(static_cast<size_t>(wide_size - 1));
            command += L" " + wide_arg;
        }
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (CreateProcessW(process.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                       process.parent_path().c_str(), &startup, &child))
    {
        WaitForSingleObject(child.hProcess, INFINITE);
        DWORD exit_code = 0;
        GetExitCodeProcess(child.hProcess, &exit_code);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        if (exit_code != 0)
        {
            const std::wstring message = L"MP2MM closed with error code " + std::to_wstring(exit_code) +
                                         L". Check the Python environment and packaged MediaPipe models.";
            MessageBoxW(nullptr, message.c_str(), L"MP2MM exited with an error", MB_OK | MB_ICONERROR);
        }
    }
    else
    {
        MessageBoxW(nullptr, L"Windows could not start the MP2MM process. Check the Python environment or packaged companion files.", L"MP2MM launch failed", MB_OK | MB_ICONERROR);
    }
#else
    const std::string shell_command = "\"" + process.string() + "\" " + arg;
    std::system(shell_command.c_str());
#endif
    is_done = true;
}
bool Mp2mm::open(bool live)
{
    if (is_done_)
    {
        is_done_ = false;
        if (worker_.joinable())
        {
#ifndef NDEBUG
            std::cout << "begin: thread.join\n";
#endif
            worker_.join();
#ifndef NDEBUG
            std::cout << "end: thread.join\n";
#endif
        }
        std::filesystem::path app_dir = std::filesystem::current_path();
#ifdef _WIN32
        wchar_t executable_path[MAX_PATH]{};
        const DWORD path_length = GetModuleFileNameW(nullptr, executable_path, MAX_PATH);
        if (path_length > 0 && path_length < MAX_PATH)
            app_dir = std::filesystem::path(executable_path).parent_path();
#endif
        const auto model_path = app_dir / "model.json";
        const auto output_path = app_dir / "anim.json";
        if (!std::filesystem::exists(model_path))
        {
#ifdef _WIN32
            MessageBoxW(nullptr, L"No model binding-pose JSON was found. Load a rigged model first, then try Capture again.", L"MP2MM", MB_OK | MB_ICONWARNING);
#endif
            is_done_ = true;
            return false;
        }

        std::filesystem::path process = app_dir / "mp2mm" / "mp2mm.exe";
#ifndef _WIN32
        process = app_dir / "mp2mm" / "mp2mm";
#endif
        std::string arguments;
        auto encode_path = [](const std::filesystem::path &path) {
            const auto utf8 = path.u8string();
            return std::string(reinterpret_cast<const char *>(utf8.data()), utf8.size());
        };
        const std::string model_utf8 = encode_path(model_path);
        const std::string output_utf8 = encode_path(output_path);
        arguments = "--arg1 \"" + model_utf8 + "\" --arg2 \"" + output_utf8 + "\"";

        if (live) arguments += " --live";

        if (!std::filesystem::exists(process))
        {
            const auto source = app_dir / ".." / ".." / "mp2mm-src" / "src" / "main.py";
#ifdef _WIN32
            wchar_t python_env[MAX_PATH]{};
            const DWORD env_length = GetEnvironmentVariableW(L"MP2MM_PYTHON", python_env, MAX_PATH);
            if (env_length > 0 && env_length < MAX_PATH && std::filesystem::exists(source))
            {
                process = std::filesystem::path(python_env);
                arguments = "\"" + encode_path(source) + "\" " + arguments;
            }
            else
            {
#ifdef _WIN32
                MessageBoxW(nullptr,
                    L"The MP2MM companion app is not installed in this build. Build/package it with BUILD_MP2MM_PACKAGE=ON, or set MP2MM_PYTHON to a Python 3.13 environment containing the dependencies from mp2mm-requirements.txt.",
                    L"MP2MM unavailable", MB_OK | MB_ICONERROR);
#endif
                is_done_ = true;
                return false;
            }
#else
            is_done_ = true;
            return false;
#endif
        }

        const auto process_utf8 = encode_path(process);
        worker_ = std::thread(executeProcess, process_utf8, arguments, std::ref(is_done_));

        return true;
    }
    else
    {
#ifndef NDEBUG
        std::cout << "Capture is running.\n";
#endif
    }
    return false;
}
