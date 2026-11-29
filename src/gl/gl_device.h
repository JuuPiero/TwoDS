// TwoDS - the Opengl3DS device (3DS builds only).
#pragma once
#include "two/device.h"

namespace two {
struct RendererOptions;
Device* createGLDevice(const RendererOptions& o);
}  // namespace two
