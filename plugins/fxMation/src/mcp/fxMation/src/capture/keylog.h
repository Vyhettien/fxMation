// Key log picture of a recording: what was pressed and what it gave. Each step (one fx_press call)
// is a row of key caps, wrapped when long, with the LCD it ended on to its right; the problem
// statement, when given, heads the picture in a panel. Dark, in the recordings' colours. Written as
// JPEG by write_outputs().
#pragma once
#include <string>
#include <vector>

#include "capture/jpeg.h"
#include "capture/recorder.h"

namespace fx::capture {

struct KeylogStep {
    std::vector<Caption> keys;  // combined keys merged (only within the step)
    size_t frame = 0;           // index in the timeline's frames: the screen the step ended on
};

// Splits a timeline into steps. A step ends where an fx_press call ended (the result marks); a
// timeline without marks (fxMation-capture) ends one where the next key came at least result_hold_s
// later (the screen was read); else it is one step. Its screen is the last one before the next
// step's first key (a long calculation may finish after the call returned), or the last one.
// Steps without keys are dropped. captions: key_captions() of the timeline.
std::vector<KeylogStep> keylog_steps(const Timeline& tl, const std::vector<KeyCaption>& captions,
                                     double result_hold_s);

// The picture as packed RGB. strip: the caps (any font scale; the layout scales with it). lcd: how
// the screens are drawn (scale, icons, art; captions are ignored). title: the problem statement,
// UTF-8, may be empty; drawn with a Windows font in a panel on top, under `label` (e.g. "Đề bài"; empty
// = none) with its line breaks kept. The picture widens for it, up to twice the rows' width, then the
// text wraps. Throws fx::Error if steps is empty.
RgbPixels render_keylog(const Timeline& tl, const std::vector<KeylogStep>& steps, const KeyStrip& strip,
                        const RenderOptions& lcd, const std::string& title, const std::string& label = {});

}  // namespace fx::capture
