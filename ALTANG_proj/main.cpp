#include "app/Application.h"

#include <exception>
#include <iostream>
#include <string_view>

int main(int argc, char* argv[]) {
    const bool smokeTest = argc == 2 && std::string_view(argv[1]) == "--smoke-test";
    const bool baselineProof = argc == 2 && std::string_view(argv[1]) == "--baseline-test";
    if (argc > 1 && !smokeTest && !baselineProof) {
        std::cerr << "Usage: altang_player [--smoke-test|--baseline-test]\n";
        return 2;
    }
    try {
        return altang::Application{}.run(smokeTest,baselineProof);
    } catch (const std::exception& error) {
        std::cerr << "ALTANG: " << error.what() << '\n';
        return 1;
    }
}
