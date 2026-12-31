#pragma once

// NMS_VR=xr: the headset of an OpenXR runtime, for the game's OpenVR (tools/recomp/runtime/vr.c) and for our pictures of its frames. A frame begins where the game
// waits for its poses, on one of its threads, and ends where it shows its own, on another; the next does not begin before that.

#include "render/render.h"
#include "scene/items.h"
#include "xr/xr_session.h"

#include <condition_variable>
#include <memory>
#include <mutex>

namespace nms {

class Headset {
public:
    static Headset* get(); // null: none asked for, or no device yet
    bool next(NmsHeadset* to); // waits; false: nothing is shown now
    void shake(int hand, float how_much, float hz, float seconds);

    // Of the frame begun, on the thread that shows it:
    bool begun(); // there is one
    int most_width() const { return session_->most_eye_width(); }   // of target()
    int most_height() const { return session_->most_eye_height(); }
    SDL_GPUTexture* target(int width, int height); // two layers of that size; null: nothing is to be drawn. What draws into it is submitted before end()
    SDL_GPUTextureFormat format() const { return session_->eye_format(); }
    int width() const { return session_->eye(0).width; }   // of an eye, as the runtime recommends
    int height() const { return session_->eye(0).height; }
    // The eyes as they are now in place of the game's, whose cameras say where in its world the head is.
    void place(View& left, View& right);
    void end();
    double frame_ms() const { return session_->frame_interval() * 1000 * session_->refreshes_per_frame(); } // between two that keep up

private:
    struct Shake { float how_much = 0, hz = 0, seconds = 0; };
    std::unique_ptr<gt3r::xr::Session> session_;
    bool failed_ = false, begun_ = false;
    std::mutex lock_;
    std::condition_variable ended_;
    Shake shakes_[2];
    gt3r::render::Mat4 head_; // as the game was given it for this frame
};

} // namespace nms
