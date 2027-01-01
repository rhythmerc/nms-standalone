#pragma once

// NMS_VR=xr: the headset of an OpenXR runtime, for the game's OpenVR (tools/recomp/runtime/vr.c) and for our pictures of its frames.

#include "render/dev_panel.h"
#include "render/lenses.h"
#include "render/render.h"
#include "scene/items.h"
#include "xr/xr_session.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>

namespace nms {

// The runtime's frames are begun and ended on the thread that draws (render.cpp). The game asks for its poses on a thread of its own, mostly while the frame before is still
// drawn: it is told where the head will be when its next one is due, and that is drawn from there.
class Headset {
public:
    static Headset* get(); // null: none asked for, or no device yet
    struct Given { bool any = false; gt3r::xr::Session::Ahead at; gt3r::render::Mat4 head; }; // what the game was told, and makes a frame with
    bool next(NmsHeadset* to); // for the game's next frame; false: nothing is shown now
    Given handed();            // the game has made that frame, and it is to be drawn: what it was given
    void shake(int hand, float how_much, float hz, float seconds);

    // On the thread that draws. begin() waits for the display; false: no frame is made now.
    bool begin();
    void wear(const Given& given); // the frame begun shows a picture made with this
    int most_width() const { return session_->most_eye_width(); }   // of target()
    int most_height() const { return session_->most_eye_height(); }
    SDL_GPUTexture* target(int width, int height); // two layers of that size; null: nothing is to be drawn. What draws into it is submitted before end()
    SDL_GPUTextureFormat format() const { return session_->eye_format(); }
    int width() const { return session_->eye(0).width; }   // of an eye, as the runtime recommends
    int height() const { return session_->eye(0).height; }
    // The eyes as they are now in place of the game's, whose cameras say where in its world the head is.
    void place(View& left, View& right);
    // How large the eyes were drawn and how large they are shown, each frame: told that it follows the load, the headset gives the GPU its highest clocks.
    void sizes(int drawn_w, int drawn_h, int shown_w, int shown_h) { session_->set_eye_array_area(shown_w, shown_h), session_->set_drawn_size(drawn_w, drawn_h); }
    // What the eyes' lenses show of pictures with these views, a little `wider`, at a depth (Temporal::lenses, SceneRenderer::hidden).
    gt3r::render::Lenses::Numbers lenses(const View& left, const View& right, float wider, float depth);
    void end();
    void drawn() { const std::lock_guard hold(lock_); ended_count_++; } // one of the game's frames is done with, shown or not
    double frame_ms() const { return session_->frame_interval() * 1000 * session_->refreshes_per_frame(); } // between two that keep up

private:
    struct Shake { float how_much = 0, hz = 0, seconds = 0; };
    std::unique_ptr<gt3r::xr::Session> session_;
    bool failed_ = false;
    std::atomic<bool> ready_{false}; // session_ is there, and stays
    std::int64_t due_ = 0;           // when what begin() last began is shown (XrTime), and which of the game's frames, by count, that is
    std::uint64_t due_is_ = 0, handed_ = 0, ended_count_ = 0;
    bool shows_ = false;
    std::uint64_t dev_since_ = 0; // when they went down; 0: that was a tag
    bool dev_ = false, dev_held_ = false; // the developer's panel is open (dev_panel.h); both sticks are down
    DevPointer dev_pointer_;
    Given given_;
    std::mutex lock_;
    std::condition_variable began_;
    Shake shakes_[2];
    gt3r::render::Lenses lenses_;
    int lens_changes_ = -1;
    gt3r::render::Mat4 head_; // as the game was given it for this frame
};

} // namespace nms
