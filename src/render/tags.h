#pragma once

// A place to come back to: where the player stands and what they look at, with the picture of it, a copy of the saves as they are, and the developer's settings.
// A folder each in NMS_TAGS (or `tags` beside NMS_HOME), named by the time: tag.txt, seen.ppm (both eyes side by side), HelloGames. tools/quest/tags.sh fetches them and goes there.

#include "scene/items.h"

#include <string>

namespace nms {

// `settings`: more lines for it. Gives the folder's name, or nothing.
std::string drop_tag(const Memory& memory, const View& view, const std::string& settings);
std::string tags_folder();
bool torch_on(const Memory& memory); // so the game says
void set_torch(const Memory& memory, bool on); // (for comparisons: the game may turn it on again by itself)

// To the place in the file `go` there (a tag.txt): puts the player there. It faces what was looked at only once the game has turned the body under the head: called again with what is
// seen now until that is so. False: done, or no such place here.
class Going {
public:
    void begin(const Memory& memory, int which); // `which`: of several, go, go2, go3 ...
    void step(const Memory& memory, const View& view); // each frame
private:
    std::array<float, 3> at_{}, look_{}, dir_{};
    int left_ = 0, wait_ = 0, again_ = 0;
    void put(const Memory& memory);
};

} // namespace nms
