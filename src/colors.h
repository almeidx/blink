#pragma once

#include <QColor>

#include <array>

namespace blink {

// Marks recording: the region selection for a recording, and the frame around the area being recorded.
inline const QColor kRecordingColor(0xda, 0x44, 0x53);

// What is drawn onto a screenshot during region selection can take these; the first is the default.
inline constexpr std::array<QRgb, 6> kAnnotationColors{0xffed1c24, 0xfffdbc4b, 0xff11d116, 0xff1d99f3, 0xfffcfcfc, 0xff232629};

} // namespace blink
