#include "modules/gpu_passes/logic/pass_table.h"

#include <algorithm>
#include <iterator>

namespace gubbins::gpu_passes {

MarkId PassTable::intern(std::string_view name) {
	if (const auto found = ids_.find(name); found != ids_.end()) {
		return found->second;
	}
	const auto id = static_cast<MarkId>(names_.size());
	const MarkName read = grammar_.read(name);
	Name entry;
	entry.kind = read.kind;
	entry.frame_begin = name == FRAME_BEGIN;
	if (read.kind == MarkKind::BEGIN || read.kind == MarkKind::END) {
		for (const std::string_view level : read.levels) {
			entry.pass = pass_under(entry.pass, level, false);
		}
		if (entry.pass != NO_PASS) {
			passes_[entry.pass].timed = true;
		}
	} else if (!read.levels.empty()) {
		entry.text = read.levels.back();
	}
	names_.push_back(std::move(entry));
	ids_.emplace(name, id);
	return id;
}

PassId PassTable::pass_under(PassId parent, std::string_view name, bool renderer) {
	// A renderer's pass and a pair may share a name: the mark in front keeps their places apart.
	std::pair<PassId, std::string> place(parent, (renderer ? "r" : "p") + std::string(name));
	if (const auto found = places_.find(place); found != places_.end()) {
		return found->second;
	}
	const auto pass = static_cast<PassId>(passes_.size());
	passes_.push_back({ parent, std::string(name), renderer, false });
	times_.emplace_back();
	open_.emplace_back();
	places_.emplace(std::move(place), pass);
	return pass;
}

PassId PassTable::renderer_pass(MarkId name) {
	const PassId group = groups_.empty() ? NO_PASS : groups_.back().pass;
	const std::pair<PassId, MarkId> place(group, name);
	if (const auto found = renderer_passes_.find(place); found != renderer_passes_.end()) {
		return found->second;
	}
	const PassId pass = pass_under(group, names_[name].text, true);
	renderer_passes_.emplace(place, pass);
	return pass;
}

void PassTable::read(std::span<const Mark> marks) {
	std::fill(times_.begin(), times_.end(), PassTime{});
	std::fill(open_.begin(), open_.end(), Open{});
	groups_.clear();
	spans_.clear();
	point_ = NO_PASS;
	any_pairs_ = 0;
	any_nsec_ = 0;
	renderer_marks_ = false;
	const bool spans = marks.size() > 1 && marks.back().gpu_nsec >= marks.front().gpu_nsec;
	frame_nsec_.reset();
	if (spans) {
		frame_nsec_ = marks.back().gpu_nsec - marks.front().gpu_nsec;
	}
	for (std::size_t index = 0; index < marks.size(); ++index) {
		const Mark &mark = marks[index];
		const Name &name = names_[mark.name];
		renderer_marks_ = renderer_marks_ || name.frame_begin;
		switch (name.kind) {
			case MarkKind::BEGIN:
				begin_pair(name.pass, mark.gpu_nsec);
				break;
			case MarkKind::END:
				end_pair(name.pass, mark.gpu_nsec);
				break;
			case MarkKind::POINT:
				end_point(mark.gpu_nsec);
				// The frame's last mark only ends what came before it: nothing says how long it lasts itself.
				if (index + 1 < marks.size()) {
					begin_point(renderer_pass(mark.name), mark.gpu_nsec);
				}
				break;
			case MarkKind::GROUP_OPEN:
				end_point(mark.gpu_nsec);
				groups_.push_back({ renderer_pass(mark.name), mark.gpu_nsec });
				break;
			case MarkKind::GROUP_CLOSE:
				end_point(mark.gpu_nsec);
				close_group(name.text, mark.gpu_nsec);
				break;
			case MarkKind::EDGE:
				end_point(mark.gpu_nsec);
				break;
		}
	}
	if (!marks.empty()) {
		end_point(marks.back().gpu_nsec);
	}
	for (PassId pass = 0; pass < open_.size(); ++pass) {
		if (open_[pass].pairs > 0) {
			see(pass, false);
		}
	}
	for (PassId pass = 0; pass < times_.size(); ++pass) {
		PassTime &time = times_[pass];
		time.own_known = time.known && (any_pairs_ == 0 || !passes_[pass].renderer);
		time.nsec = time.known ? time.nsec : 0;
		time.own_nsec = time.own_known ? time.own_nsec : 0;
	}
}

void PassTable::begin_pair(PassId pass, std::uint64_t now) {
	see(pass, true);
	if (open_[pass].pairs++ == 0) {
		open_[pass].own_since = now;
	}
	for (PassId level = pass; level != NO_PASS; level = passes_[level].parent) {
		if (open_[level].covers++ == 0) {
			open_[level].since = now;
		}
	}
	if (any_pairs_++ == 0) {
		any_since_ = now;
	}
}

void PassTable::end_pair(PassId pass, std::uint64_t now) {
	if (open_[pass].pairs == 0) {
		see(pass, false);
		return;
	}
	if (--open_[pass].pairs == 0) {
		keep_span(pass, open_[pass].own_since, now);
	}
	for (PassId level = pass; level != NO_PASS; level = passes_[level].parent) {
		Open &open = open_[level];
		if (--open.covers > 0) {
			continue;
		}
		if (now < open.since) {
			see(level, false);
			continue;
		}
		times_[level].nsec += now - open.since;
		times_[level].own_nsec = times_[level].nsec;
	}
	if (--any_pairs_ == 0 && now >= any_since_) {
		any_nsec_ += now - any_since_;
	}
}

void PassTable::begin_point(PassId pass, std::uint64_t now) {
	see(pass, true);
	passes_[pass].timed = true;
	point_ = pass;
	point_since_ = now;
	point_paired_ = paired_until(now);
}

void PassTable::end_point(std::uint64_t now) {
	if (point_ == NO_PASS) {
		return;
	}
	const PassId pass = point_;
	point_ = NO_PASS;
	const std::uint64_t paired = paired_until(now) - point_paired_;
	if (now < point_since_ || paired > now - point_since_) {
		see(pass, false);
		return;
	}
	const std::uint64_t lasted = now - point_since_;
	keep_span(pass, point_since_, now);
	for (PassId level = pass; level != NO_PASS; level = passes_[level].parent) {
		times_[level].nsec += lasted;
		times_[level].own_nsec += lasted - paired;
	}
}

void PassTable::close_group(const std::string &text, std::uint64_t now) {
	const auto same = [this, &text](const Group &group) { return passes_[group.pass].name == text; };
	const auto opened = std::find_if(groups_.rbegin(), groups_.rend(), same);
	if (opened == groups_.rend()) {
		return;
	}
	const auto first = std::next(opened).base();
	for (auto group = groups_.end(); group != first;) {
		--group;
		keep_span(group->pass, group->since, now);
	}
	groups_.erase(first, groups_.end());
}

void PassTable::keep_span(PassId pass, std::uint64_t begin, std::uint64_t end) {
	if (keeps_spans_ && end >= begin) {
		spans_.push_back({ pass, begin, end });
	}
}

std::uint64_t PassTable::paired_until(std::uint64_t now) const {
	return any_nsec_ + (any_pairs_ > 0 && now > any_since_ ? now - any_since_ : 0);
}

void PassTable::see(PassId pass, bool known) {
	for (PassId level = pass; level != NO_PASS; level = passes_[level].parent) {
		PassTime &time = times_[level];
		time.known = known && (time.known || !time.seen);
		time.seen = true;
	}
}

std::string PassTable::path_of(PassId pass) const {
	std::string path = passes_[pass].name;
	for (PassId level = passes_[pass].parent; level != NO_PASS; level = passes_[level].parent) {
		path.insert(0, passes_[level].name + '/');
	}
	return path;
}

} // namespace gubbins::gpu_passes
