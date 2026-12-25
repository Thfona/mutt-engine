#include <cstdio>
#include <exception>

#include "mutt/kelpie/runner.h"

int main(int count, char** arguments) {
    try {
        return mutt::kelpie::runServer({arguments + 1, arguments + count});
    } catch (const std::exception& error) {
        std::fprintf(stderr, "mutt_mcp stopped: %s\n", error.what());
        return 1;
    }
}
