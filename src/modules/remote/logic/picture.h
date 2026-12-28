#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace gubbins::remote {

/// How the bytes of a picture from the graphics card are to be read: four numbers a pixel, the last one unused.
enum class PixelForm : std::uint8_t {
	RGBA8, ///< As a screen shows them.
	RGBA16F, ///< Half floats of linear light (a viewport with HDR).
};

struct PictureSize {
	std::int32_t width = 0;
	std::int32_t height = 0;
	bool operator==(const PictureSize &) const = default;
};

/// The size of a picture whose longest side is at most `most_side`. A smaller picture keeps its own.
PictureSize fitted(PictureSize size, std::int32_t most_side);

/// The picture in the smaller size `to`, as three bytes a pixel (red, green, blue) for a screen. Each pixel is the mean of
/// all that it covers, so a thin line stays visible. Light past what a screen shows is cut. Nothing where `length` is not
/// that of the size, or `to` is empty or larger.
std::optional<std::string> shrunk(const std::uint8_t *bytes, std::size_t length, PixelForm form, PictureSize size, PictureSize to);

} // namespace gubbins::remote
