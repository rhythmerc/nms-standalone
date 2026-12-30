#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace nms {

// The recompiled game in this app: libnms.so (tools/recomp/quest.sh) from the app's files, on a thread of its own. `args`: "game", then
// settings for the runtime and the renderer, NAME=value each. Beside it in `files`: game/, the copy tools/setup/slim.py makes, and record.
int host_game(const std::filesystem::path& files, const std::vector<std::string>& args);

} // namespace nms
