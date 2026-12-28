// Pins how a picture of the graphics card becomes one for an agent. The regressions each catches: colours in another order
// or too dark (linear light taken for a screen's), a picture that is moved or stretched as it shrinks, a thin line that is
// lost, and a read past the end of bytes that do not fit their size.
#include <doctest/doctest.h>

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

#include "modules/remote/logic/picture.h"

using namespace gubbins::remote;

namespace {

std::vector<std::uint8_t> bytes_of(std::initializer_list<int> values) {
	return std::vector<std::uint8_t>(values.begin(), values.end());
}

std::vector<int> pixels(const std::vector<std::uint8_t> &bytes, PixelForm form, PictureSize size, PictureSize to) {
	const std::string shown = shrunk(bytes.data(), bytes.size(), form, size, to).value_or("");
	std::vector<int> values;
	for (const char value : shown) {
		values.push_back(static_cast<unsigned char>(value));
	}
	return values;
}

/// The bytes of one half float a pixel channel, the low byte first.
std::vector<std::uint8_t> halves(std::initializer_list<int> values) {
	std::vector<std::uint8_t> bytes;
	for (const int value : values) {
		bytes.push_back(static_cast<std::uint8_t>(value & 0xFF));
		bytes.push_back(static_cast<std::uint8_t>(value >> 8));
	}
	return bytes;
}

} // namespace

TEST_CASE("the longest side of a picture has its limit, and the form stays") {
	CHECK(fitted({ 2560, 1440 }, 1024) == PictureSize{ 1024, 576 });
	CHECK(fitted({ 1080, 1920 }, 960) == PictureSize{ 540, 960 });
	CHECK(fitted({ 800, 600 }, 1024) == PictureSize{ 800, 600 });
	CHECK(fitted({ 4000, 1 }, 100) == PictureSize{ 100, 1 });
}

TEST_CASE("a picture of the same size keeps its colours, without the alpha") {
	CHECK(pixels(bytes_of({ 255, 0, 7, 9, 1, 200, 40, 255 }), PixelForm::RGBA8, { 2, 1 }, { 2, 1 }) == std::vector<int>{ 255, 0, 7, 1, 200, 40 });
}

TEST_CASE("each pixel of a smaller picture is the mean of what it covers") {
	// Three columns become two: the middle one belongs to both, by halves.
	CHECK(pixels(bytes_of({ 90, 0, 0, 0, 30, 0, 0, 0, 0, 60, 0, 0 }), PixelForm::RGBA8, { 3, 1 }, { 2, 1 }) == std::vector<int>{ 70, 0, 0, 10, 40, 0 });
	CHECK(pixels(bytes_of({ 90, 0, 0, 0, 30, 0, 0, 0, 0, 60, 0, 0 }), PixelForm::RGBA8, { 1, 3 }, { 1, 2 }) == std::vector<int>{ 70, 0, 0, 10, 40, 0 });
	CHECK(pixels(std::vector<std::uint8_t>(std::size_t{ 64 } * 37 * 4, 255), PixelForm::RGBA8, { 64, 37 }, { 1, 1 }) == std::vector<int>{ 255, 255, 255 });
}

TEST_CASE("linear light becomes what a screen shows") {
	// 1, 0.5 and 0.21404 (a screen's middle grey), then 8 (too bright), -1 and no number.
	CHECK(pixels(halves({ 0x3C00, 0x3800, 0x32DA, 0x3C00, 0x4800, 0xBC00, 0x7E00, 0 }), PixelForm::RGBA16F, { 2, 1 }, { 2, 1 }) ==
			std::vector<int>{ 255, 188, 128, 255, 0, 0 });
	// Light past the screen's white counts as white in a mean.
	CHECK(pixels(halves({ 0x4800, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }), PixelForm::RGBA16F, { 4, 1 }, { 1, 1 }) == std::vector<int>{ 64, 0, 0 });
}

TEST_CASE("bytes that do not fit their size are no picture") {
	const std::vector<std::uint8_t> bytes(16, 1);
	CHECK(shrunk(bytes.data(), bytes.size(), PixelForm::RGBA8, { 2, 2 }, { 2, 2 }).has_value());
	CHECK_FALSE(shrunk(bytes.data(), bytes.size(), PixelForm::RGBA8, { 3, 2 }, { 2, 2 }).has_value());
	CHECK_FALSE(shrunk(bytes.data(), bytes.size(), PixelForm::RGBA16F, { 2, 2 }, { 2, 2 }).has_value());
	CHECK_FALSE(shrunk(bytes.data(), bytes.size(), PixelForm::RGBA8, { 2, 2 }, { 0, 0 }).has_value());
	CHECK_FALSE(shrunk(bytes.data(), bytes.size(), PixelForm::RGBA8, { 2, 2 }, { 4, 4 }).has_value());
}
