#include <exception>

#include "mutt/whippet/runner.h"

int main(int count, char** arguments) {
    try {
        return mutt::whippet::runGame({arguments + 1, arguments + count});
    } catch (const std::exception& error) {
        MUTT_LOG_ERROR("whippet", "the game stopped: {}", error.what());
        return mutt::whippet::InvalidStart;
    }
}
