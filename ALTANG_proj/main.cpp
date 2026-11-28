#include "app/Application.h"
#include "app/WebPlayer.h"

#include <exception>
#include <iostream>
#include <string_view>

int main(int argc, char* argv[]) {
    const bool smokeTest = argc == 2 && std::string_view(argv[1]) == "--smoke-test";
    const bool baselineProof = argc == 2 && std::string_view(argv[1]) == "--baseline-test";
    const bool webProof = argc == 2 && std::string_view(argv[1]) == "--web-ui-test";
    if (argc > 1 && !smokeTest && !baselineProof && !webProof) {
        std::cerr << "Usage: altang_player [--smoke-test|--baseline-test|--web-ui-test]\n";
        return 2;
    }
    try {
        if(smokeTest||baselineProof)return altang::Application{}.run(smokeTest,baselineProof);
        return altang::runWebPlayer(webProof);
    } catch (const std::exception& error) {
        std::cerr << "ALTANG: " << error.what() << '\n';
        return 1;
    }
}
