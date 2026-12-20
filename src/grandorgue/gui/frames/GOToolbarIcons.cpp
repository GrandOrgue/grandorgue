/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).
 */

#include "GOToolbarIcons.h"

#include <cmath>
#include <functional>
#include <vector>

#include <wx/bitmap.h>
#include <wx/image.h>

namespace {

struct Color {
  unsigned char r, g, b;
};

const Color RED = {0xD0, 0x20, 0x20};
const Color DARK = {0x30, 0x30, 0x30};
const Color GREEN = {0x20, 0x90, 0x30};
const Color YELLOW = {0xE0, 0xB0, 0x30};

// a shape in unit coordinates (0..1 on both axes); returns true if the point
// is inside the shape
using Shape = std::function<bool(double x, double y)>;

struct Layer {
  Shape shape;
  Color color;
};

bool in_circle(double x, double y, double cx, double cy, double r) {
  return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

bool in_rect(double x, double y, double x0, double y0, double x1, double y1) {
  return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

std::vector<Layer> layers_for(GOToolbarIcons::Kind kind) {
  using K = GOToolbarIcons::Kind;

  std::vector<Layer> layers;

  switch (kind) {
  case K::RECORD:
    layers = {
      {[](double x, double y) { return in_circle(x, y, .5, .5, .36); }, RED}};
    break;
  case K::RECORD_RENAME:
    layers = {
      {[](double x, double y) { return in_circle(x, y, .32, .5, .26); }, RED},
      {[](double x, double y) {
         return in_rect(x, y, .66, .25, .94, .33)
           || in_rect(x, y, .66, .46, .94, .54)
           || in_rect(x, y, .66, .67, .94, .75);
       },
       DARK}};
    break;
  case K::STOP:
    layers = {
      {[](double x, double y) { return in_rect(x, y, .2, .2, .8, .8); }, DARK}};
    break;
  case K::PLAY:
    // triangle (.22,.15) (.22,.85) (.85,.5)
    layers = {
      {[](double x, double y) {
         return x >= .22 && x <= .85
           && std::fabs(y - .5) <= .35 * (.85 - x) / (.85 - .22);
       },
       GREEN}};
    break;
  case K::PAUSE:
    layers = {
      {[](double x, double y) {
         return in_rect(x, y, .22, .18, .42, .82)
           || in_rect(x, y, .58, .18, .78, .82);
       },
       DARK}};
    break;
  case K::OPEN:
    layers = {
      {[](double x, double y) {
         return in_rect(x, y, .08, .22, .45, .34)
           || in_rect(x, y, .08, .3, .92, .82);
       },
       DARK},
      {[](double x, double y) { return in_rect(x, y, .14, .38, .86, .76); },
       YELLOW},
      // a small note head and stem, meaning "MIDI file"
      {[](double x, double y) {
         return in_circle(x, y, .45, .66, .08)
           || in_rect(x, y, .5, .42, .55, .66);
       },
       DARK}};
    break;
  }
  return layers;
}

wxBitmap render(GOToolbarIcons::Kind kind, int size) {
  const std::vector<Layer> layers = layers_for(kind);
  const int nSubsamples = 4; // supersampling factor per axis for anti-aliasing
  wxImage img(size, size);

  img.InitAlpha();
  for (int yI = 0; yI < size; yI++)
    for (int xI = 0; xI < size; xI++) {
      double r = 0, g = 0, b = 0, nCovered = 0;

      for (int subYI = 0; subYI < nSubsamples; subYI++)
        for (int subXI = 0; subXI < nSubsamples; subXI++) {
          const double x = (xI + (subXI + .5) / nSubsamples) / size;
          const double y = (yI + (subYI + .5) / nSubsamples) / size;
          const Layer *pTop = nullptr;

          // the last layer containing the point wins
          for (const Layer &layer : layers)
            if (layer.shape(x, y))
              pTop = &layer;
          if (pTop) {
            r += pTop->color.r;
            g += pTop->color.g;
            b += pTop->color.b;
            nCovered += 1;
          }
        }
      if (nCovered > 0) {
        img.SetRGB(xI, yI, r / nCovered, g / nCovered, b / nCovered);
        img.SetAlpha(
          xI,
          yI,
          (unsigned char)(255.0 * nCovered / (nSubsamples * nSubsamples)));
      } else {
        img.SetRGB(xI, yI, 0, 0, 0);
        img.SetAlpha(xI, yI, 0);
      }
    }
  return wxBitmap(img);
}

} // namespace

wxBitmapBundle GOToolbarIcons::Get(Kind kind) {
  wxVector<wxBitmap> bitmaps;

  for (int size : {16, 24, 32, 48})
    bitmaps.push_back(render(kind, size));
  return wxBitmapBundle::FromBitmaps(bitmaps);
}
