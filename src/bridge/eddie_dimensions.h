#pragma once

namespace blvr_rig {
// Presentation dimensions in meters. Retail geometry is authored for a
// stylized third-person character: its 29 cm hands and 184 cm guitar are too
// large at tracked-hand distance. Keep the silhouette, with adult arm reach
// and a separate, consistently scaled hand/held-item size.
constexpr float EyeHeightMeters = 1.72f;
// The collar and held fingers can be less than 10 cm from an eye. Retail's
// chase-camera near plane slices those surfaces open during downward gaze.
constexpr float NearClipMeters = .02f;
constexpr float HandLengthMeters = .21f;
constexpr unsigned GripCalibrationVersion = 2;
}
