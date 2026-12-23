// The fxMation calculator face (644x1250) and its parts as vector scenes.
#pragma once
#include <string>
#include <vector>

#include "geometry.h"

namespace fxr {

constexpr int kFaceW = 644, kFaceH = 1250;

// The full face. lettering: key legends and the labels above the keys, as outlines from the keycap
// font at font_path (fxMation Keys, SIL OFL 1.1). Without it the face is blank (shapes only).
Scene build_face(const std::string& font_path, bool lettering);

// The face without any key, ring or cursor pad: case, body and screen (644x1250, opaque).
Scene build_face_base();

// Each kind of key, blank, on a transparent background at its size on the face: black function
// key, round key in its ring, white key (and its blue and = colours), cursor pad (d-pad).
struct Part {
    std::string name;  // file stem, e.g. "Black_face_key"
    Scene scene;
};
std::vector<Part> face_parts();

// The screen module alone (bezel and LCD glass, 478x248) on a transparent background.
Scene build_display();

}  // namespace fxr
