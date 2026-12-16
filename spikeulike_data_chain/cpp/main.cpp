#include "programming_chain.hpp"
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: spikeulike_chain <configuration-directory>\n";
        return 2;
    }
    try {
        std::cout << spikeulike::generateBitSequence(spikeulike::Configuration::load(argv[1])) << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
