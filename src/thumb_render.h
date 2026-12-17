// CPU software renderer for Explorer thumbnails (no GPU / no window needed).
#pragma once
#include <cstdint>
#include <vector>

#include "model.h"

namespace glbv {

struct ThumbOptions {
  int size = 256;                     // output is size x size
  int supersample = 2;                // 1..4, box-filtered down
  size_t maxTriangles = 3000000;      // above this: give up (caller shows icon)
};

// Renders the bind pose from a 3/4 view, tightly framed, on a transparent
// background. Output: size*size pixels, 0xAARRGGBB premultiplied, row 0 = top
// (the layout HBITMAP/WTSAT_ARGB expects). Returns false if nothing drawable.
bool RenderThumbnail(const Model& model, const ThumbOptions& opts,
                     std::vector<uint32_t>& outArgb);

}  // namespace glbv
