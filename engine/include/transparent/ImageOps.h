#pragma once

#include "transparent/Image.h"

#include <array>

namespace transparent {

using Colour = std::array<std::uint8_t, 3>;

// Mask is Gray8, no trace of the old background stays in soft edges or in hidden pixels
// Returns RGBA at the image's bit depth with the mask multiplied into any existing alpha
Image cutOut(ImageView image, ImageView mask);

// Puts an image with alpha on a solid colour, returns RGB
Image flatten(ImageView image, Colour colour);

// Out-of-focus blur behind the mask's subject, strength runs from 0 to 1
// Depth is optional, with it the blur grows with distance from the subject
Image blurBackground(ImageView image, ImageView mask, ImageView depth, float strength);

Image resize(ImageView image, Size target);

// amount 0 returns a, 1 returns b, both must share size and format
Image blend(ImageView a, ImageView b, float amount);

// Takes RGB from colour and alpha from alpha, resizing the alpha to fit
Image withAlpha(ImageView colour, ImageView alpha);

} // namespace transparent
