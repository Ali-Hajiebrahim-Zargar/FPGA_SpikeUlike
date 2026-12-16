#pragma once

#include <boost/json.hpp>
#include <filesystem>
#include <string>

namespace spikeulike {

// Keep the existing JSON schema and array order. No GUI or FPGA dependency.
struct Configuration {
    boost::json::object global;
    boost::json::array biases, voltages, taxels;

    static Configuration load(const std::filesystem::path& directory);
};

// The first character is the first transmitted bit.
std::string generateBitSequence(const Configuration& config);

} // namespace spikeulike
