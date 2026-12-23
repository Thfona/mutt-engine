// Overwrites one file forever, alternating between two contents. The test kills it at arbitrary moments.

#include <string>

#include "mutt/newfoundland/file_system.h"

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    const mutt::newfoundland::FileSystem files;
    const std::string contents[] = {std::string(200'000, 'a'), std::string(300'000, 'b')};
    for (unsigned i = 0;; ++i) {
        if (!files.writeAtomic(argv[1], contents[i % 2])) {
            // Virus scanners can hold a file for a moment on Windows, so this is not fatal.
            continue;
        }
    }
}
