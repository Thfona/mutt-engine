#include "mutt/whippet/runner.h"
#include "spinner.h"

int main(int count, char** arguments) {
    mutt::whippet::Host host;
    host.modules.push_back(std::make_unique<sample::SpinnerModule>());
    return mutt::whippet::runGame({arguments + 1, arguments + count}, std::move(host));
}
