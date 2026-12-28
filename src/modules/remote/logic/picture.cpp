#include "modules/remote/logic/picture.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace gubbins::remote {

namespace {

constexpr std::size_t CHANNELS = 4;
constexpr std::size_t SHOWN_CHANNELS = 3;

/// The number that a half float stands for, from 0 to 1. What is no number is 0.
float value_of_half(std::uint32_t half) {
	const std::uint32_t exponent = (half >> 10) & 0x1F;
	const auto fraction = static_cast<float>(half & 0x3FF);
	const bool is_negative = (half & 0x8000) != 0;
	const bool is_nan = exponent == 0x1F && fraction > 0.0F;
	if (is_negative || is_nan) {
		return 0.0F;
	}
	const float value = exponent == 0 ? std::ldexp(fraction, -24) : std::ldexp(1024.0F + fraction, static_cast<int>(exponent) - 25);
	return std::min(value, 1.0F);
}

/// The byte value, not yet rounded, that a screen needs for each half float of linear light.
const std::vector<float> &screen_values() {
	static const std::vector<float> values = [] {
		std::vector<float> all(std::size_t{ 1 } << 16);
		for (std::size_t half = 0; half < all.size(); ++half) {
			const float light = value_of_half(static_cast<std::uint32_t>(half));
			all[half] = 255.0F * (light <= 0.0031308F ? light * 12.92F : 1.055F * std::pow(light, 1.0F / 2.4F) - 0.055F);
		}
		return all;
	}();
	return values;
}

struct ReadByte {
	static constexpr std::size_t BYTES = 1;
	float operator()(const std::uint8_t *at) const { return static_cast<float>(*at); }
};

struct ReadHalf {
	static constexpr std::size_t BYTES = 2;
	const float *values;
	float operator()(const std::uint8_t *at) const {
		std::uint16_t half = 0;
		std::memcpy(&half, at, sizeof(half));
		return values[half];
	}
};

/// The part of a side of the source that one pixel of the result covers.
struct Span {
	std::int32_t first = 0;
	std::int32_t last = 0;
	/// How much of the first and of the last one it covers. All between are covered whole.
	float first_part = 1.0F;
	float last_part = 1.0F;
	float part(std::int32_t at) const { return at == first ? first_part : at == last ? last_part : 1.0F; }
};

std::vector<Span> spans(std::int32_t from, std::int32_t to) {
	std::vector<Span> all(static_cast<std::size_t>(to));
	for (std::int64_t index = 0; index < to; ++index) {
		// In parts of a source pixel, of which each has `to`.
		const std::int64_t start = index * from;
		const std::int64_t end = start + from;
		Span &span = all[static_cast<std::size_t>(index)];
		span.first = static_cast<std::int32_t>(start / to);
		span.last = static_cast<std::int32_t>((end - 1) / to);
		span.first_part = static_cast<float>(std::min<std::int64_t>(end, (std::int64_t{ span.first } + 1) * to) - start) / static_cast<float>(to);
		span.last_part = static_cast<float>(end - std::int64_t{ span.last } * to) / static_cast<float>(to);
	}
	return all;
}

template <typename Read>
std::string shrink(const std::uint8_t *bytes, PictureSize size, PictureSize to, Read read) {
	const std::vector<Span> columns = spans(size.width, to.width);
	const std::vector<Span> rows = spans(size.height, to.height);
	const std::size_t pixel_bytes = CHANNELS * Read::BYTES;
	const std::size_t row_bytes = static_cast<std::size_t>(size.width) * pixel_bytes;
	const float whole = static_cast<float>(size.width) / static_cast<float>(to.width) * static_cast<float>(size.height) / static_cast<float>(to.height);
	std::vector<float> sums(static_cast<std::size_t>(to.width) * SHOWN_CHANNELS);
	std::string result(sums.size() * static_cast<std::size_t>(to.height), '\0');
	auto out = result.begin();
	for (const Span &row : rows) {
		std::fill(sums.begin(), sums.end(), 0.0F);
		for (std::int32_t y = row.first; y <= row.last; ++y) {
			const std::uint8_t *line = bytes + static_cast<std::size_t>(y) * row_bytes;
			const float row_part = row.part(y);
			float *sum = sums.data();
			for (const Span &column : columns) {
				float pixel[SHOWN_CHANNELS] = {};
				for (std::int32_t x = column.first; x <= column.last; ++x) {
					const std::uint8_t *at = line + static_cast<std::size_t>(x) * pixel_bytes;
					const float part = column.part(x);
					for (std::size_t channel = 0; channel < SHOWN_CHANNELS; ++channel) {
						pixel[channel] += part * read(at + channel * Read::BYTES);
					}
				}
				for (const float value : pixel) {
					*sum++ += row_part * value;
				}
			}
		}
		for (const float sum : sums) {
			*out++ = static_cast<char>(static_cast<unsigned char>(std::clamp(sum / whole + 0.5F, 0.0F, 255.0F)));
		}
	}
	return result;
}

} // namespace

PictureSize fitted(PictureSize size, std::int32_t most_side) {
	const std::int64_t longest = std::max(size.width, size.height);
	if (longest <= most_side) {
		return size;
	}
	const auto side = [longest, most_side](std::int64_t length) {
		return static_cast<std::int32_t>(std::max<std::int64_t>(1, (length * most_side + longest / 2) / longest));
	};
	return { side(size.width), side(size.height) };
}

std::optional<std::string> shrunk(const std::uint8_t *bytes, std::size_t length, PixelForm form, PictureSize size, PictureSize to) {
	const std::size_t value_bytes = form == PixelForm::RGBA8 ? ReadByte::BYTES : ReadHalf::BYTES;
	if (to.width <= 0 || to.height <= 0 || to.width > size.width || to.height > size.height ||
			length != static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * CHANNELS * value_bytes) {
		return std::nullopt;
	}
	return form == PixelForm::RGBA8 ? shrink(bytes, size, to, ReadByte()) : shrink(bytes, size, to, ReadHalf{ screen_values().data() });
}

} // namespace gubbins::remote
