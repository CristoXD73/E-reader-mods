#pragma once

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <Logging.h>

#include <cstring>

#include "CrossPointSettings.h"

namespace freeink {
extern bool quickImage;
}

// The same planes in one refresh that wipes every point and has all four greys. False: this panel cannot.
inline bool showPicture(GfxRenderer& renderer, const uint8_t* planes, const size_t plane, const bool quick) {
  if (!renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Direct).supported() ||
      !renderer.displayGrayscaleBase(HalDisplay::GrayscaleMode::Direct))
    return false;
  const unsigned long from = millis();
  uint8_t* frame = renderer.getFrameBuffer();
  for (size_t i = 0; i < plane; ++i) frame[i] = planes[i] | planes[i + plane];
  renderer.copyGrayscaleLsbBuffers();
  for (size_t i = 0; i < plane; ++i) frame[i] = (planes[i] | planes[i + plane]) ^ planes[i + plane * 2];
  renderer.copyGrayscaleMsbBuffers();
  const unsigned long sentAt = millis();
  freeink::quickImage = quick;
  renderer.displayGrayBuffer();
  freeink::quickImage = false;
  memcpy(frame, planes, plane);
  renderer.cleanupGrayscaleWithFrameBuffer();
  LOG_INF("PAGE", "picture sent in %lu ms, panel %lu ms", sentAt - from, millis() - sentAt);
  return true;
}

// Shows a page in greys from three planes in the panel's own order, one after the other in memory: black and white (a
// set bit is white) and the two masks for the greys. The frame holds the first plane afterwards.
inline void showPlanes(GfxRenderer& renderer, const uint8_t* planes, const size_t plane, int& pagesUntilFullRefresh) {
  uint8_t* frame = renderer.getFrameBuffer();
  memcpy(frame, planes, plane);
  if (pagesUntilFullRefresh <= 1) {
    if (renderer.grayscaleCapabilities().base == HalDisplay::GrayscaleBase::Combined) {
      renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
    } else {
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
      renderer.preconditionGrayscale();
    }
    pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
  } else {
    renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
    pagesUntilFullRefresh--;
  }
  const unsigned long baseAt = millis();
  memcpy(frame, planes + plane, plane);
  renderer.copyGrayscaleLsbBuffers();
  memcpy(frame, planes + plane * 2, plane);
  renderer.copyGrayscaleMsbBuffers();
  const unsigned long sentAt = millis();
  renderer.displayGrayBuffer();
  const unsigned long startedAt = millis();
  memcpy(frame, planes, plane);
  renderer.cleanupGrayscaleWithFrameBuffer();
  LOG_INF("PAGE", "planes %lu ms, start %lu ms, panel %lu ms", sentAt - baseAt, startedAt - sentAt, millis() - startedAt);
}
