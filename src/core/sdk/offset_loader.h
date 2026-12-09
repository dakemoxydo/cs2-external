#pragma once
#include "offset_file_loader.h"
#include "offset_parser.h"
#include "offset_applier.h"
#include <stop_token>

namespace SDK {

class OffsetLoader {
public:
    bool LoadOffsets(const std::stop_token &stopToken = {});
    bool ReloadOffsets();
    bool ForceUpdateFromGitHub(const std::stop_token &stopToken = {});

private:
    OffsetFileLoader fileLoader;
    OffsetParser parser;
    OffsetApplier applier;
};

} // namespace SDK
