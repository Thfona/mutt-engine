#include <exception>

#include "mutt/beagle/log.h"
#include "mutt/shepherd/run_editor.h"

int main(int count, char** arguments) {
    try {
        return mutt::shepherd::runEditor({arguments + 1, arguments + count});
    } catch (const std::exception& error) {
        MUTT_LOG_ERROR("shepherd", "the editor stopped: {}", error.what());
        return 1;
    }
}
