#ifndef SRC_MP2MM_H
#define SRC_MP2MM_H

#include <iostream>
#include <filesystem>
#include <thread>
#include <atomic>

class Mp2mm
{
public:
        Mp2mm() = default;
        ~Mp2mm();
        static void executeProcess(std::string process_name, std::string arg, std::atomic<bool> &is_done);
        bool open(bool live = false);
        bool is_running() const { return !is_done_.load(); }

private:
        std::thread worker_;
        std::atomic<bool> is_done_{true};
};

#endif
