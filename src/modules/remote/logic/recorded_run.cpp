#include "modules/remote/logic/recorded_run.h"

#include <array>
#include <bit>
#include <cstring>
#include <utility>

#include "modules/remote/logic/message.h"

namespace gubbins::remote {

namespace {

/// The first bytes: what it is, and the version of its layout.
constexpr std::uint64_t LAYOUT = 0x316e757277746970;

// Each number has its mark at worst, and the paths need little beside them.
static_assert(ValueRecord::MOST_NUMBERS * (sizeof(std::uint64_t) + 1) < OPEN_LIMITS.block_bytes / 2);

/// The numbers of a value that go into the bytes.
std::size_t kept_parts(ValueKind kind) {
	return kind == ValueKind::NONE ? 0 : part_count(kind);
}

class Packer {
public:
	void byte(std::uint8_t value) { bytes_.push_back(static_cast<char>(value)); }
	template <typename Number>
	void number(Number value) {
		static_assert(sizeof(Number) == sizeof(std::uint64_t));
		const auto raw = std::bit_cast<std::array<char, sizeof(Number)>>(value);
		bytes_.append(raw.data(), raw.size());
	}
	void text(const std::string &value) {
		number(static_cast<std::uint64_t>(value.size()));
		bytes_ += value;
	}
	std::string take() { return std::move(bytes_); }

private:
	std::string bytes_;
};

/// Reads what `Packer` wrote. After the first part that is missing, it gives zeros and `is_good` is false.
class Unpacker {
public:
	explicit Unpacker(std::string_view bytes) : rest_(bytes) {}

	std::uint8_t byte() {
		const std::string_view raw = take(1);
		return raw.empty() ? std::uint8_t{ 0 } : static_cast<std::uint8_t>(raw.front());
	}
	template <typename Number>
	Number number() {
		static_assert(sizeof(Number) == sizeof(std::uint64_t));
		Number value{};
		if (const std::string_view raw = take(sizeof(Number)); !raw.empty()) {
			std::memcpy(&value, raw.data(), sizeof(Number));
		}
		return value;
	}
	std::string text() { return std::string(take(number<std::uint64_t>())); }
	/// A count of things that take at least `least_bytes` each, so that a wrong one takes no memory.
	std::size_t count(std::size_t least_bytes) {
		const auto value = number<std::uint64_t>();
		is_good_ = is_good_ && value <= rest_.size() / least_bytes;
		return is_good_ ? static_cast<std::size_t>(value) : 0;
	}
	bool is_good() const { return is_good_; }
	bool is_over() const { return rest_.empty(); }

private:
	std::string_view take(std::uint64_t size) {
		if (!is_good_ || size > rest_.size()) {
			is_good_ = false;
			return {};
		}
		const std::string_view taken = rest_.substr(0, static_cast<std::size_t>(size));
		rest_.remove_prefix(taken.size());
		return taken;
	}

	std::string_view rest_;
	bool is_good_ = true;
};

void pack(Packer &out, const Reading &reading) {
	if (reading.kind == ValueKind::NONE) {
		out.byte(0);
		return;
	}
	out.byte(static_cast<std::uint8_t>(1 + static_cast<std::uint8_t>(reading.precision)));
	if (reading.precision == Precision::WHOLE) {
		out.number(reading.whole);
		return;
	}
	for (std::size_t part = 0; part < kept_parts(reading.kind); ++part) {
		out.number(reading.parts[part]);
	}
}

/// Answers false for bytes that say what cannot be.
bool unpack(Unpacker &in, ValueKind kind, Reading &reading) {
	const std::uint8_t mark = in.byte();
	if (mark == 0) {
		return in.is_good();
	}
	if (mark > 1 + static_cast<std::uint8_t>(Precision::WHOLE) || kind == ValueKind::NONE) {
		return false;
	}
	reading.kind = kind;
	reading.precision = static_cast<Precision>(mark - 1);
	if (reading.precision == Precision::WHOLE) {
		reading.whole = in.number<std::int64_t>();
		reading.parts[0] = static_cast<double>(reading.whole);
		return in.is_good() && kind == ValueKind::NUMBER;
	}
	for (std::size_t part = 0; part < kept_parts(kind); ++part) {
		reading.parts[part] = in.number<double>();
	}
	return in.is_good();
}

} // namespace

std::string packed_run(const ValueRecord &record, std::int64_t ticks_per_second) {
	Packer out;
	const std::int64_t first = record.dropped() + 1;
	out.number(LAYOUT);
	out.number(ticks_per_second);
	out.number(record.first_frame());
	out.number(first);
	out.number(static_cast<std::uint64_t>(record.figures().size()));
	for (const ValueFigures &figures : record.figures()) {
		out.text(figures.value.path);
		out.text(figures.value.property);
		out.byte(static_cast<std::uint8_t>(figures.value.kind));
	}
	out.number(static_cast<std::uint64_t>(record.inputs().size()));
	for (const ValueRecord::Input &input : record.inputs()) {
		out.number(input.step);
		out.number(input.what);
	}
	out.number(static_cast<std::uint64_t>(record.steps() - record.dropped()));
	for (std::int64_t step = first; step <= record.steps(); ++step) {
		for (std::size_t value = 0; value < record.figures().size(); ++value) {
			pack(out, record.reading(step, value));
		}
	}
	return out.take();
}

std::optional<RecordedRun> unpacked_run(std::string_view bytes) {
	Unpacker in(bytes);
	RecordedRun run;
	if (in.number<std::uint64_t>() != LAYOUT) {
		return std::nullopt;
	}
	run.ticks_per_second = in.number<std::int64_t>();
	run.first_frame = in.number<std::int64_t>();
	run.first = in.number<std::int64_t>();
	constexpr std::size_t LEAST_VALUE = 2 * sizeof(std::uint64_t) + 1;
	run.values.resize(in.count(LEAST_VALUE));
	for (RecordedRun::Value &value : run.values) {
		value.path = in.text();
		value.property = in.text();
		const std::uint8_t kind = in.byte();
		if (kind > static_cast<std::uint8_t>(ValueKind::QUATERNION)) {
			return std::nullopt;
		}
		value.kind = static_cast<ValueKind>(kind);
	}
	run.inputs.resize(in.count(2 * sizeof(std::uint64_t)));
	for (ValueRecord::Input &input : run.inputs) {
		input.step = in.number<std::int64_t>();
		input.what = in.number<std::uint64_t>();
	}
	if (!in.is_good() || run.values.empty() || run.first < 1) {
		return std::nullopt;
	}
	const std::size_t rows = in.count(run.values.size());
	run.steps = run.first - 1 + static_cast<std::int64_t>(rows);
	run.readings.resize(rows * run.values.size());
	for (std::size_t index = 0; index < run.readings.size(); ++index) {
		if (!unpack(in, run.values[index % run.values.size()].kind, run.readings[index])) {
			return std::nullopt;
		}
	}
	return in.is_good() && in.is_over() ? std::optional(std::move(run)) : std::nullopt;
}

std::uint64_t input_number(std::string_view text) {
	// FNV-1a, because `std::hash` may differ from one build to the next.
	std::uint64_t number = 14695981039346656037U;
	for (const char character : text) {
		number = (number ^ static_cast<unsigned char>(character)) * 1099511628211U;
	}
	return number;
}

} // namespace gubbins::remote
