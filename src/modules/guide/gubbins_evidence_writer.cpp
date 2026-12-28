#include "modules/guide/gubbins_evidence_writer.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/gubbins_modules.h"
#include "core/gubbins_probes.h"
#include "core/gubbins_sampler.h"
#include "core/logic/fixed_ring.h"
#include "core/text.h"
#include "modules/guide/guide_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_WRITTEN = "written";

constexpr std::string_view JSON_EXTENSION = ".json";
constexpr std::string_view CSV_EXTENSION = ".csv";
constexpr std::array<std::string_view, 2> EXTENSIONS{ JSON_EXTENSION, CSV_EXTENSION };

/// The parts of the frame the CSV holds, in its columns' order, and their headings.
constexpr std::array<GubbinsSampler::Part, 5> CSV_PARTS{ GubbinsSampler::PART_FRAME, GubbinsSampler::PART_PHYSICS,
	GubbinsSampler::PART_PROCESS, GubbinsSampler::PART_DRAW, GubbinsSampler::PART_WORK };
constexpr std::string_view CSV_HEADING = "frame,frame_ms,physics_ms,process_ms,draw_ms,work_ms\n";

/// `rule_id` as part of a file name: letters, digits, `-` and `_`, anything else `_`.
godot::String file_safe(const godot::String &rule_id) {
	godot::String safe;
	for (int64_t index = 0; index < rule_id.length(); ++index) {
		const char32_t c = rule_id[index];
		const bool kept = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
				c == '_';
		safe += kept ? godot::String::chr(c) : godot::String("_");
	}
	return safe.is_empty() ? godot::String("finding") : safe;
}

/// One bundle: a copy of the evidence and of each part's history, oldest first, one a `CSV_PARTS`.
class EvidenceJob : public WriteJob {
public:
	godot::Dictionary bundle;
	std::array<std::vector<float>, CSV_PARTS.size()> parts;

protected:
	godot::Error write() override {
		const godot::Error error = write_json(JSON_EXTENSION, utf8_of(godot::JSON::stringify(bundle, "\t", false)));
		return error != godot::OK ? error : write_clean(CSV_EXTENSION, frames_csv());
	}

private:
	std::string frames_csv() const {
		std::string csv(CSV_HEADING);
		std::size_t rows = 0;
		for (const std::vector<float> &part : parts) {
			rows = std::max(rows, part.size());
		}
		std::array<char, 32> number{};
		for (std::size_t row = 0; row < rows; ++row) {
			csv += std::to_string(row);
			for (const std::vector<float> &part : parts) {
				csv += ',';
				const float value = row < part.size() ? part[row] : std::nanf("");
				if (std::isfinite(value)) {
					const std::to_chars_result written = std::to_chars(number.data(), number.data() + number.size(),
							value, std::chars_format::fixed, 3);
					csv.append(number.data(), written.ptr);
				}
			}
			csv += '\n';
		}
		return csv;
	}
};

} // namespace

void GubbinsEvidenceWriter::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("write", "evidence"), &GubbinsEvidenceWriter::write);
	ClassDB::bind_method(D_METHOD("is_writing"), &GubbinsEvidenceWriter::is_writing);
	ClassDB::bind_method(D_METHOD("wait"), &GubbinsEvidenceWriter::wait);
	ClassDB::bind_method(D_METHOD("set_redactor", "redactor"), &GubbinsEvidenceWriter::set_redactor);
	ClassDB::bind_method(D_METHOD("get_redactor"), &GubbinsEvidenceWriter::get_redactor);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "redactor", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsRedactor",
						 godot::PROPERTY_USAGE_NONE),
			"set_redactor", "get_redactor");
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_WRITTEN, PropertyInfo(Variant::STRING, "file_name"),
			PropertyInfo(Variant::INT, "error")));
}

GubbinsEvidenceWriter::GubbinsEvidenceWriter() : files_(*this, &GubbinsEvidenceWriter::announce) {}

void GubbinsEvidenceWriter::announce(godot::Object &owner, const WriteJob &job) {
	owner.emit_signal(SIGNAL_WRITTEN, job.file_name(JSON_EXTENSION), job.error());
}

godot::String GubbinsEvidenceWriter::write(const godot::Ref<GubbinsEvidence> &evidence) {
	if (!GubbinsModules::is_active(GUIDE_MODULE) || evidence.is_null() || evidence->get_finding().is_null()) {
		return godot::String();
	}
	auto job = std::make_unique<EvidenceJob>();
	// The frame history, only where the sampler is on already: holding it once more turns nothing on or off.
	const godot::Ref<GubbinsProbes> probes = GubbinsProbes::get_shared();
	if (probes.is_valid() && probes->is_sampler_on()) {
		const godot::Ref<GubbinsSampler> sampler = probes->acquire_sampler();
		for (std::size_t part = 0; part < CSV_PARTS.size(); ++part) {
			const logic::FixedRing &history = sampler->history(CSV_PARTS[part]);
			job->parts[part].resize(history.count());
			history.copy_to(job->parts[part].data());
		}
		probes->release_sampler();
	}
	const godot::String name =
			files_.free_name(FOLDER, file_safe(evidence->get_finding()->get_rule_id()), EXTENSIONS);
	evidence->set_evidence_file(name + string_of(JSON_EXTENSION));
	job->bundle = evidence->to_dictionary();
	job->bundle["frames_file"] = name + string_of(CSV_EXTENSION);
	files_.start<GubbinsEvidenceWriter>(std::move(job), FOLDER, name, files_.redaction(redactor_));
	return name + string_of(JSON_EXTENSION);
}

} // namespace gubbins
