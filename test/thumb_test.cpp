// Linux/desktop check for the thumbnail renderer: glb -> png.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "model.h"
#include "thumb_render.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage: thumb_test in.glb out.png [size]\n"); return 2; }
  std::ifstream f(argv[1], std::ios::binary);
  std::vector<unsigned char> buf((std::istreambuf_iterator<char>(f)), {});
  auto t0 = std::chrono::steady_clock::now();
  glbv::LoadResult r = glbv::LoadModelFromMemory(buf.data(), buf.size(), {});
  if (!r.ok) { std::fprintf(stderr, "load failed: %s\n", r.error.c_str()); return 1; }
  auto t1 = std::chrono::steady_clock::now();
  glbv::ThumbOptions o; if (argc > 3) o.size = std::atoi(argv[3]);
  std::vector<uint32_t> px;
  if (!glbv::RenderThumbnail(r.model, o, px)) { std::fprintf(stderr, "render: nothing\n"); return 1; }
  auto t2 = std::chrono::steady_clock::now();
  std::vector<unsigned char> rgba(px.size() * 4);
  for (size_t i = 0; i < px.size(); i++) {
    uint32_t p = px[i]; unsigned a = p >> 24;
    auto un = [&](unsigned c) { return a ? (unsigned char)std::min(255u, c * 255 / a) : 0; };
    rgba[i*4] = un((p >> 16) & 255); rgba[i*4+1] = un((p >> 8) & 255); rgba[i*4+2] = un(p & 255); rgba[i*4+3] = a;
  }
  stbi_write_png(argv[2], o.size, o.size, 4, rgba.data(), o.size * 4);
  auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
  std::printf("tris=%zu load=%.1fms render=%.1fms\n", r.model.totalTriangles, ms(t0, t1), ms(t1, t2));
}
