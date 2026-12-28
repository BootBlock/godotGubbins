#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gubbins::pitwall {

/// A program that this one started, with all that it starts: a script may stand between this program and the game.
/// It inherits nothing but an empty input and its output file, so it never keeps a connection or the client's channel open.
/// Letting go of this does not end it.
class ChildProcess {
public:
	struct Start {
		/// The program, a path or a name to search, then its arguments.
		std::vector<std::string> command;
		std::string folder;
		/// The file at whose end all output is written.
		std::string output;
		/// Added to this program's own environment.
		std::vector<std::pair<std::string, std::string>> environment;
	};

	/// Null with the reason in `problem`.
	static std::unique_ptr<ChildProcess> start(const Start &start, std::string &problem);
	~ChildProcess();
	ChildProcess(const ChildProcess &) = delete;
	ChildProcess &operator=(const ChildProcess &) = delete;

	/// Whether the program and all that it started are gone. From any thread.
	bool has_ended();
	/// What the program gave at its end. Nothing while it runs, or where a signal ended it.
	std::optional<std::int64_t> exit_code();
	/// Ends the program and all that it started, at once.
	void end_all();

private:
	struct Impl;
	explicit ChildProcess(std::unique_ptr<Impl> impl);
	std::unique_ptr<Impl> impl_;
};

/// A process that another program started, held so that its exit code can be read after its end.
class HeldProcess {
public:
	/// Null where the process `id` that started at `start` (`remote::process_start`) is gone, or the system refuses it.
	/// Null on Linux, where only the program that started a process can read its exit code.
	static std::unique_ptr<HeldProcess> hold(std::int64_t id, std::uint64_t start);
	~HeldProcess();
	HeldProcess(const HeldProcess &) = delete;
	HeldProcess &operator=(const HeldProcess &) = delete;

	/// Nothing while it runs. From any thread.
	std::optional<std::int64_t> exit_code() const;

private:
	struct Impl;
	explicit HeldProcess(std::unique_ptr<Impl> impl);
	std::unique_ptr<Impl> impl_;
};

/// Ends the process `id` at once, if it is still the one that started at `start` (`remote::process_start`).
void end_process(std::int64_t id, std::uint64_t start);

} // namespace gubbins::pitwall
