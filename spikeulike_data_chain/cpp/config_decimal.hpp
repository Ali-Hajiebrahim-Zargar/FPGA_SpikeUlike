#pragma once

#include <cmath>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace spikeulike {

// Configuration files use a decimal point regardless of the user's locale.
// Parse the entire value without changing the process-wide numeric locale.
inline double parseConfigDecimal(const std::string& text,
                                 const char* error = "Invalid number") {
    std::istringstream input(text);
    input.imbue(std::locale::classic());
    double result = 0.0;
    if (!(input >> result) || !input.eof() || !std::isfinite(result))
        throw std::invalid_argument(error);
    return result;
}

} // namespace spikeulike
