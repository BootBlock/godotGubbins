#include "modules/capture/logic/scope_notes.h"

#include <limits>

namespace gubbins::capture {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

double share_percent(std::uint64_t part, std::uint64_t whole) {
	return whole > 0 ? static_cast<double>(part) * 100.0 / static_cast<double>(whole) : NOT_MEASURED;
}

} // namespace

void NoteCounts::add(const ScopeSpan &span, const SpanNotes &notes) {
	if (notes.sight != Sight::UNKNOWN) {
		++judged;
		if (notes.sight == Sight::UNSEEN) {
			++unseen;
		}
	}
	if (notes.change != Change::NOT_NOTED) {
		++noted;
		if (notes.change == Change::UNCHANGED) {
			++unchanged;
		}
	}
	if (span.has_elements()) {
		++counted;
		elements += span.elements;
	}
}

NoteCounts &NoteCounts::operator+=(const NoteCounts &other) {
	judged += other.judged;
	unseen += other.unseen;
	noted += other.noted;
	unchanged += other.unchanged;
	counted += other.counted;
	elements += other.elements;
	return *this;
}

NoteCounts &NoteCounts::operator-=(const NoteCounts &other) {
	judged -= other.judged;
	unseen -= other.unseen;
	noted -= other.noted;
	unchanged -= other.unchanged;
	counted -= other.counted;
	elements -= other.elements;
	return *this;
}

void ChangeNotes::clear() {
	results_.clear();
	ordinals_.fill(0);
	added_ = 0;
}

void ChangeNotes::forget(ScopeId id) {
	const std::uint32_t name = id;
	results_.erase_if(
			[name](const FrameKey &key, const NotedResult & /*result*/) { return (key.second & NAME_BITS) == name; });
	ordinals_[id] = 0;
}

Change ChangeNotes::note(ScopeId id, std::uint64_t subject, std::uint32_t result_hash, bool in_physics) {
	const FrameKey key = subject != 0 ? FrameKey{ subject, BY_OBJECT | id } :
										FrameKey{ ordinals_[id]++, in_physics ? OF_PHYSICS | id : id };
	const FrameTable<NotedResult>::Inserted kept = results_.insert(key);
	if (kept.value == nullptr) {
		overflowed_ = true;
		return Change::NOT_NOTED;
	}
	const bool unchanged = !kept.added && kept.value->hash == result_hash;
	if (kept.added) {
		++added_;
	}
	*kept.value = NotedResult{ result_hash, frame_ };
	return unchanged ? Change::UNCHANGED : Change::CHANGED;
}

void NoteWindow::push(const NoteCounts &frame) {
	if (count_ == frames_.size()) {
		sum_ -= frames_[next_];
	} else {
		++count_;
	}
	frames_[next_] = frame;
	sum_ += frame;
	next_ = (next_ + 1) % frames_.size();
}

void NoteWindow::clear() {
	next_ = 0;
	count_ = 0;
	sum_ = NoteCounts{};
}

double NoteWindow::unseen_percent() const {
	return share_percent(sum_.unseen, sum_.judged);
}

double NoteWindow::unchanged_percent() const {
	return share_percent(sum_.unchanged, sum_.noted);
}

double NoteWindow::mean_elements() const {
	return sum_.counted > 0 ? static_cast<double>(sum_.elements) / static_cast<double>(sum_.counted) : NOT_MEASURED;
}

} // namespace gubbins::capture
