#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "mutt/basenji/result.h"

namespace mutt::bernard {

struct ProgramDetails {
    std::string name;
    std::string version;
    std::string copyright;
    std::string fileName;
    // PNG files, one for each size.
    struct Icon {
        int size = 0;
        std::vector<std::byte> png;
    };
    std::vector<Icon> icons;
};

// Changes the icon and the properties of a program file. Only Windows keeps them there, so other systems do nothing.
Result<void> setProgramDetails(const std::string& path, const ProgramDetails& details);

}  // namespace mutt::bernard
