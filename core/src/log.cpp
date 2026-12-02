#include <stratum/core/foundation.hpp>

#include <Windows.h>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <syncstream>

namespace stratum {
Logger::Logger(const fs::path& directory, Level minimum) : minimum_(minimum) {
    fs::create_directories(directory);
    path_ = directory / ("stratum-" + std::to_string(GetCurrentProcessId()) + ".log");
    file_.open(path_, std::ios::binary | std::ios::app);
    if (!file_) throw std::runtime_error("Cannot open log file: " + utf8(path_));
    file_.exceptions(std::ios::badbit | std::ios::failbit);
}

Logger::~Logger() {
    try { flush(); }
    catch (...) { std::cerr << "Could not flush Stratum log on shutdown\n"; }
}

void Logger::write(Level level, std::string_view category, std::string_view message) {
    if (level < minimum_) return;
    const auto timestamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
    gmtime_s(&utc, &timestamp);
    std::ostringstream output;
    output << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ") << " [" << name(level) << "] ["
           << category << "] ";
    for (char byte : message) output << ((byte == '\r' || byte == '\n') ? ' ' : byte);
    output << '\n';
    const auto line = output.str();

    std::lock_guard lock(mutex_);
    std::osyncstream(level >= Level::error ? std::cerr : std::cout) << line;
    file_ << line;
    if (level >= Level::error) file_.flush();
}

void Logger::flush() {
    std::lock_guard lock(mutex_);
    file_.flush();
    std::cout.flush();
    std::cerr.flush();
}
}
