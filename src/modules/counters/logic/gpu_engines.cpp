#include "modules/counters/logic/gpu_engines.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gubbins::counters {

namespace {

/// Reads the text of a name in order, each step failing once one has.
class NameReader {
public:
	explicit NameReader(std::wstring_view text) : rest_(text) {}

	/// Takes `text` from the front.
	bool literal(std::wstring_view text) {
		if (!rest_.starts_with(text)) {
			return false;
		}
		rest_.remove_prefix(text.size());
		return true;
	}

	/// Takes a number of one digit or more in `base` (10 or 16) that fits 32 bits into `value`.
	bool number(std::uint32_t base, std::uint32_t &value) {
		std::uint64_t total = 0;
		std::size_t digits = 0;
		while (digits < rest_.size()) {
			const std::uint32_t digit = digit_of(rest_[digits]);
			if (digit >= base) {
				break;
			}
			total = total * base + digit;
			if (total > std::numeric_limits<std::uint32_t>::max()) {
				return false;
			}
			++digits;
		}
		if (digits == 0) {
			return false;
		}
		rest_.remove_prefix(digits);
		value = static_cast<std::uint32_t>(total);
		return true;
	}

	std::wstring_view rest() const { return rest_; }

private:
	/// The value of the digit `c` in a base up to 16, or 16 and past for a character that is none.
	static std::uint32_t digit_of(wchar_t c) {
		if (c >= L'0' && c <= L'9') {
			return static_cast<std::uint32_t>(c - L'0');
		}
		if (c >= L'a' && c <= L'f') {
			return static_cast<std::uint32_t>(c - L'a') + 10;
		}
		if (c >= L'A' && c <= L'F') {
			return static_cast<std::uint32_t>(c - L'A') + 10;
		}
		return 16;
	}

	std::wstring_view rest_;
};

std::wstring_view trimmed(std::wstring_view text) {
	constexpr std::wstring_view SPACE = L" \t\r\n";
	const auto blank = [&](wchar_t c) { return c == L'\0' || SPACE.find(c) != std::wstring_view::npos; };
	while (!text.empty() && blank(text.front())) {
		text.remove_prefix(1);
	}
	while (!text.empty() && blank(text.back())) {
		text.remove_suffix(1);
	}
	return text;
}

} // namespace

std::optional<GpuEngineInstance> parse_gpu_engine_instance(std::wstring_view name) {
	NameReader reader(name);
	GpuEngineInstance instance;
	if (!reader.literal(L"pid_") || !reader.number(10, instance.pid) || !reader.literal(L"_luid_0x") ||
			!reader.number(16, instance.luid.high) || !reader.literal(L"_0x") || !reader.number(16, instance.luid.low) ||
			!reader.literal(L"_phys_") || !reader.number(10, instance.phys) || !reader.literal(L"_eng_") ||
			!reader.number(10, instance.engine) || !reader.literal(L"_engtype_")) {
		return std::nullopt;
	}
	instance.type = reader.rest();
	return instance;
}

bool same_adapter_name(std::wstring_view platform, std::wstring_view engine) {
	const std::wstring_view wanted = trimmed(engine);
	return !wanted.empty() && trimmed(platform) == wanted;
}

void GpuEngineLoad::begin(AdapterLuid adapter, std::uint32_t own_pid) {
	adapter_ = adapter;
	own_pid_ = own_pid;
	engines_.clear();
	matched_ = 0;
	malformed_ = 0;
}

void GpuEngineLoad::add(std::wstring_view name, double percent) {
	const std::optional<GpuEngineInstance> instance = parse_gpu_engine_instance(name);
	if (!instance.has_value()) {
		++malformed_;
		return;
	}
	if (instance->luid != adapter_) {
		return;
	}
	++matched_;
	const double load = std::isfinite(percent) && percent > 0.0 ? percent : 0.0;
	const double others = instance->pid == own_pid_ ? 0.0 : load;
	const auto found = std::find_if(engines_.begin(), engines_.end(), [&](const Engine &engine) {
		return engine.phys == instance->phys && engine.engine == instance->engine;
	});
	if (found != engines_.end()) {
		found->percent += load;
		found->others += others;
	} else {
		engines_.push_back(Engine{ instance->phys, instance->engine, load, others });
	}
}

double GpuEngineLoad::busiest() const {
	return most(&Engine::percent);
}

double GpuEngineLoad::busiest_of_others() const {
	return most(&Engine::others);
}

double GpuEngineLoad::most(double Engine::*share) const {
	if (matched_ == 0) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	double highest = 0.0;
	for (const Engine &engine : engines_) {
		highest = std::max(highest, engine.*share);
	}
	return std::min(highest, 100.0);
}

void put_gpu_load(const EngineArrayRead &read, const GpuEngineLoad &load, CounterId id, CounterReading &reading) {
	switch (read.status) {
		case EngineArrayStatus::NO_SPAN_YET:
			reading.fail(id, CounterReason::NOT_READ_YET);
			return;
		case EngineArrayStatus::NO_DATA:
			reading.fail(id, CounterReason::DRIVER_GIVES_NONE, read.platform_status);
			return;
		case EngineArrayStatus::CALL_FAILED:
			reading.fail(id, CounterReason::CALL_FAILED, read.platform_status);
			return;
		case EngineArrayStatus::READ:
			break;
	}
	const double percent = id == CounterId::GPU_LOAD_OTHERS ? load.busiest_of_others() : load.busiest();
	if (!std::isnan(percent)) {
		reading.set(id, percent);
	} else {
		// No instance of the adapter: a driver that gives none, unless an instance had no value yet.
		reading.fail(id,
				read.every_valid ? CounterReason::DRIVER_GIVES_NONE : CounterReason::NOT_READ_YET);
	}
}

} // namespace gubbins::counters
