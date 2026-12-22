#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/diagnose/gubbins_finding.h"

namespace gubbins {

/// The evidence of one finding, as a prompt states it and a bundle exports it: the finding itself (its rule, cost,
/// measured values and "Bound by" verdict), where the game ran (the engine's version, the renderer, the platform, and
/// the hardware as classes: the processor's vendor and logical cores, the graphics adapter's vendor and whether it is
/// integrated, the memory's tier; never a model, a serial, a machine's name or a user's), the scene and the node paths
/// involved, and the file name of an exported bundle.
///
/// `gather` reads it all from the running game; a test or a tool sets every field itself, so a prompt built from it is
/// the same on every machine.
class GubbinsEvidence : public godot::RefCounted {
	GDCLASS(GubbinsEvidence, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The evidence of `finding` in the running game: the environment and hardware classes now, the current scene's
	/// file and its root's node path.
	static godot::Ref<GubbinsEvidence> gather(const godot::Ref<GubbinsFinding> &finding);

	void set_finding(const godot::Ref<GubbinsFinding> &finding) { finding_ = finding; }
	godot::Ref<GubbinsFinding> get_finding() const { return finding_; }
	void set_engine(const godot::String &engine) { engine_ = engine; }
	godot::String get_engine() const { return engine_; }
	void set_renderer(const godot::String &renderer) { renderer_ = renderer; }
	godot::String get_renderer() const { return renderer_; }
	void set_platform(const godot::String &platform) { platform_ = platform; }
	godot::String get_platform() const { return platform_; }
	/// The processor's class: its vendor and logical cores ("AMD, 16 logical cores").
	void set_cpu(const godot::String &cpu) { cpu_ = cpu; }
	godot::String get_cpu() const { return cpu_; }
	/// The graphics adapter's class: its vendor, and whether it is integrated where that is known ("NVIDIA, discrete").
	void set_gpu(const godot::String &gpu) { gpu_ = gpu; }
	godot::String get_gpu() const { return gpu_; }
	/// The physical memory's tier ("32 GiB class").
	void set_memory(const godot::String &memory) { memory_ = memory; }
	godot::String get_memory() const { return memory_; }
	/// The headset's runtime, model and refresh rate; empty where no headset was measured.
	void set_headset(const godot::String &headset) { headset_ = headset; }
	godot::String get_headset() const { return headset_; }
	/// The scene the finding was raised in (`res://...`), or empty.
	void set_scene_path(const godot::String &path) { scene_path_ = path; }
	godot::String get_scene_path() const { return scene_path_; }
	/// The node paths involved (`/root/Main/...`).
	void set_node_paths(const godot::PackedStringArray &paths) { node_paths_ = paths; }
	godot::PackedStringArray get_node_paths() const { return node_paths_; }
	/// The file name (never a path) of the bundle exported for it (`GubbinsEvidenceWriter.write`), or empty.
	void set_evidence_file(const godot::String &file) { evidence_file_ = file; }
	godot::String get_evidence_file() const { return evidence_file_; }

	/// Everything it holds as plain data, as a bundle's JSON writes it: an unmeasured value is null. A native subclass
	/// that holds more adds it here, so its bundle holds it too.
	virtual godot::Dictionary to_dictionary() const;

protected:
	/// Fills it with `finding` and the running game's facts, as `gather` does: a subclass's own gathering starts here.
	void gather_facts(const godot::Ref<GubbinsFinding> &finding);

private:
	godot::Ref<GubbinsFinding> finding_;
	godot::String engine_;
	godot::String renderer_;
	godot::String platform_;
	godot::String cpu_;
	godot::String gpu_;
	godot::String memory_;
	godot::String headset_;
	godot::String scene_path_;
	godot::PackedStringArray node_paths_;
	godot::String evidence_file_;
};

} // namespace gubbins
