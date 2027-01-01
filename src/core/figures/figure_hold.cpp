#include "core/figures/figure_hold.h"

#include <algorithm>
#include <iterator>

#include <godot_cpp/core/error_macros.hpp>

namespace gubbins {

namespace {

bool holds(const std::vector<godot::Ref<GubbinsSource>> &sources, const godot::Ref<GubbinsSource> &source) {
	return std::find(sources.begin(), sources.end(), source) != sources.end();
}

} // namespace

FigureHold::~FigureHold() {
	release();
}

void FigureHold::set_probes(const godot::Ref<GubbinsProbes> &probes) {
	ERR_FAIL_COND_MSG(holding_, "godotGubbins: a reader's probes change only while it holds nothing.");
	probes_ = probes;
}

void FigureHold::begin() {
	sources_.clear();
	if (holding_) {
		// Held until their successors are: a feed let go here would drop its family's holds to none and forget what it
		// measured, though the same figures are declared again.
		retiring_.insert(
				retiring_.end(), std::make_move_iterator(feeds_.begin()), std::make_move_iterator(feeds_.end()));
	}
	feeds_.clear();
	retiring_declared_ = holding_ ? std::move(declared_) : std::vector<Declared>();
	declared_.clear();
	needs_sampler_ = false;
	needs_render_time_ = false;
	needs_census_ = false;
}

FigureFeed *FigureHold::need(const Figure &figure, const GubbinsHost &host) {
	needs_sampler_ = needs_sampler_ || figure.needs_sampler();
	needs_render_time_ = needs_render_time_ || figure.needs_render_time();
	needs_census_ = needs_census_ || figure.needs_census();
	add_source_once(sources_, figure.source_object);
	if (figure.family == nullptr) {
		return nullptr;
	}
	FigureFeed *feed = feed_of(feeds_, figure.family);
	if (feed == nullptr) {
		feeds_.push_back(figure.family->make_feed(host));
		feed = feeds_.back().get();
		for (const godot::Ref<GubbinsSource> &source : feed->sources()) {
			add_source_once(sources_, source);
		}
	}
	feed->declare(figure);
	declared_.push_back({ figure.family, figure.name, figure.monitor });
	return feed;
}

std::vector<FigureHold::Declared> FigureHold::declared_of(const std::vector<Declared> &all, const FigureFamily *family) {
	std::vector<Declared> some;
	std::copy_if(all.begin(), all.end(), std::back_inserter(some), [family](const Declared &one) { return one.family == family; });
	return some;
}

void FigureHold::keep_same_feeds() {
	for (std::size_t place = retiring_.size(); place-- > 0;) {
		const FigureFamily *family = &retiring_[place]->family();
		const auto next = std::find_if(feeds_.begin(), feeds_.end(), [family](const std::unique_ptr<FigureFeed> &feed) { return &feed->family() == family; });
		if (next != feeds_.end() && declared_of(declared_, family) == declared_of(retiring_declared_, family)) {
			*next = std::move(retiring_[place]);
			retiring_.erase(retiring_.begin() + static_cast<std::ptrdiff_t>(place));
		}
	}
}

void FigureHold::hold(const godot::RID &viewport) {
	if (probes_.is_null()) {
		probes_ = GubbinsProbes::get_shared();
	}
	const bool starting = !holding_;
	holding_ = true;
	hold_sampler(needs_sampler_);
	hold_census(needs_census_);
	hold_render_time(needs_render_time_ ? viewport : godot::RID());
	// The new sources are shown before the old are hidden, so a source read before and after is never hidden between.
	for (const godot::Ref<GubbinsSource> &source : sources_) {
		if (!holds(shown_, source)) {
			source->acquire_shown();
		}
	}
	for (const godot::Ref<GubbinsSource> &source : shown_) {
		if (!holds(sources_, source)) {
			source->release_shown();
		}
	}
	shown_ = sources_;
	for (const std::unique_ptr<FigureFeed> &feed : feeds_) {
		feed->set_held(true);
		if (starting) {
			feed->restart();
		}
	}
	drop_retiring();
}

void FigureHold::release() {
	if (!holding_) {
		return;
	}
	holding_ = false;
	for (const std::unique_ptr<FigureFeed> &feed : feeds_) {
		feed->set_held(false);
	}
	drop_retiring();
	for (const godot::Ref<GubbinsSource> &source : shown_) {
		source->release_shown();
	}
	shown_.clear();
	hold_render_time(godot::RID());
	hold_census(false);
	hold_sampler(false);
}

void FigureHold::drop_retiring() {
	for (const std::unique_ptr<FigureFeed> &feed : retiring_) {
		feed->set_held(false);
	}
	retiring_.clear();
}

FigureContext FigureHold::context() const {
	return FigureContext{ sampler_.ptr(), render_time_viewport_, census_.ptr(), feeds_ };
}

void FigureHold::hold_sampler(bool held) {
	if (held && sampler_.is_null()) {
		sampler_ = probes_->acquire_sampler();
	} else if (!held && sampler_.is_valid()) {
		sampler_.unref();
		probes_->release_sampler();
	}
}

void FigureHold::hold_census(bool held) {
	if (held && census_.is_null()) {
		census_ = probes_->acquire_census();
	} else if (!held && census_.is_valid()) {
		census_.unref();
		probes_->release_census();
	}
}

void FigureHold::hold_render_time(const godot::RID &viewport) {
	if (viewport == render_time_viewport_) {
		return;
	}
	if (render_time_viewport_.is_valid()) {
		probes_->release_render_time(render_time_viewport_);
	}
	render_time_viewport_ = viewport;
	if (render_time_viewport_.is_valid()) {
		probes_->acquire_render_time(render_time_viewport_);
	}
}

} // namespace gubbins
