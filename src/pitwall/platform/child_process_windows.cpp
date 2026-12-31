#include "pitwall/platform/child_process.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <mutex>
#include <string_view>

#include "modules/remote/platform/system.h"
#include "core/platform/windows_text.h"

#include <tlhelp32.h>

namespace gubbins::pitwall {

namespace {

/// A handle that closes with its owner.
class Handle {
public:
	Handle() = default;
	explicit Handle(HANDLE handle) : handle_(handle == INVALID_HANDLE_VALUE ? nullptr : handle) {}
	~Handle() {
		if (handle_ != nullptr) {
			CloseHandle(handle_);
		}
	}
	Handle(Handle &&other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}
	Handle &operator=(Handle &&other) noexcept {
		std::swap(handle_, other.handle_);
		return *this;
	}
	HANDLE get() const { return handle_; }
	bool is_open() const { return handle_ != nullptr; }

private:
	HANDLE handle_ = nullptr;
};

/// This program's environment with `added` in it, as `CreateProcessW` takes it.
std::wstring environment_with(const std::vector<std::pair<std::string, std::string>> &added) {
	std::wstring block;
	wchar_t *own = GetEnvironmentStringsW();
	for (const wchar_t *entry = own; entry != nullptr && *entry != L'\0'; entry += std::wstring_view(entry).size() + 1) {
		const std::wstring_view text(entry);
		const bool is_replaced = std::any_of(added.begin(), added.end(), [text](const auto &one) {
			const std::wstring name = wide_of(one.first) + L"=";
			return text.size() >= name.size() &&
					CompareStringOrdinal(text.data(), static_cast<int>(name.size()), name.data(), static_cast<int>(name.size()), TRUE) == CSTR_EQUAL;
		});
		if (!is_replaced) {
			block.append(text).push_back(L'\0');
		}
	}
	FreeEnvironmentStringsW(own);
	for (const auto &[name, value] : added) {
		block.append(wide_of(name) + L"=" + wide_of(value)).push_back(L'\0');
	}
	block.push_back(L'\0');
	return block;
}

/// Whether `program` is a batch file, whose arguments the command processor would read as commands.
bool is_batch(std::wstring program) {
	std::transform(program.begin(), program.end(), program.begin(), [](wchar_t character) { return static_cast<wchar_t>(std::towlower(character)); });
	return program.ends_with(L".bat") || program.ends_with(L".cmd");
}

/// The attributes of a start: the only handles that the program inherits.
class Attributes {
public:
	explicit Attributes(std::vector<HANDLE> inherited) : inherited_(std::move(inherited)) {
		SIZE_T size = 0;
		InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
		memory_.resize(size);
		is_ready_ = InitializeProcThreadAttributeList(list(), 1, 0, &size) != 0;
		is_complete_ = is_ready_ &&
				UpdateProcThreadAttribute(list(), 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited_.data(), inherited_.size() * sizeof(HANDLE), nullptr, nullptr) != 0;
	}
	~Attributes() {
		if (is_ready_) {
			DeleteProcThreadAttributeList(list());
		}
	}
	Attributes(const Attributes &) = delete;
	Attributes &operator=(const Attributes &) = delete;

	bool is_complete() const { return is_complete_; }
	LPPROC_THREAD_ATTRIBUTE_LIST list() { return reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory_.data()); }

private:
	/// The list keeps a pointer to these.
	std::vector<HANDLE> inherited_;
	std::vector<unsigned char> memory_;
	bool is_ready_ = false;
	bool is_complete_ = false;
};

/// When the process of `handle` started, or 0 where the system does not say.
std::uint64_t start_of(HANDLE handle) {
	FILETIME made{};
	FILETIME ended{};
	FILETIME kernel{};
	FILETIME user{};
	if (GetProcessTimes(handle, &made, &ended, &kernel, &user) == 0) {
		return 0;
	}
	return (static_cast<std::uint64_t>(made.dwHighDateTime) << 32) | made.dwLowDateTime;
}

/// A process of the tree below the started program. The handle keeps its id from any later process.
struct Held {
	Handle process;
	DWORD id = 0;
	std::uint64_t start = 0;
};

std::optional<std::int64_t> exit_code_of(HANDLE process) {
	DWORD code = 0;
	if (WaitForSingleObject(process, 0) != WAIT_OBJECT_0 || GetExitCodeProcess(process, &code) == 0) {
		return std::nullopt;
	}
	return static_cast<std::int64_t>(code);
}

} // namespace

/// The started program and all below it. A program of the Microsoft Store starts its own outside the job, so the tree
/// is followed as well: what left the job is put into it where Windows allows that, and is held in any case.
struct ChildProcess::Impl {
	/// The time between two looks at the tree. Each look lists every process of the system.
	static constexpr std::chrono::milliseconds LOOK_AT_LEAST{ 250 };

	Handle job;
	std::mutex mutex;
	/// The started program, then each process found outside the job.
	std::vector<Held> tree;
	std::chrono::steady_clock::time_point looked{};

	/// The started program. Its handle never changes, but the list may move it.
	HANDLE program = nullptr;

	/// Holds each process outside the job that one of `tree` started. Whether there was a new one. With `mutex` held.
	bool gather();
	/// As `gather`, but not again within `LOOK_AT_LEAST`.
	void look();
};

bool ChildProcess::Impl::gather() {
	looked = std::chrono::steady_clock::now();
	const std::size_t known = tree.size();
	// They have ended before the list is taken, so all that they ever started is in it, and they are let go below. The
	// program itself stays, because its exit code is read.
	std::vector<DWORD> done;
	for (const Held &held : tree) {
		if (held.process.get() != program && WaitForSingleObject(held.process.get(), 0) == WAIT_OBJECT_0) {
			done.push_back(held.id);
		}
	}
	const Handle list(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
	if (!list.is_open()) {
		return false;
	}
	std::vector<std::pair<DWORD, DWORD>> all;
	PROCESSENTRY32W entry{};
	entry.dwSize = sizeof(entry);
	for (BOOL more = Process32FirstW(list.get(), &entry); more != 0; more = Process32NextW(list.get(), &entry)) {
		all.emplace_back(entry.th32ProcessID, entry.th32ParentProcessID);
	}
	// The list grows while it is walked, so a child of a new one is found in the same look.
	for (std::size_t index = 0; index < tree.size(); ++index) {
		const DWORD parent = tree[index].id;
		const std::uint64_t parent_start = tree[index].start;
		for (const auto &[id, parent_id] : all) {
			if (parent_id != parent || std::any_of(tree.begin(), tree.end(), [id](const Held &held) { return held.id == id; })) {
				continue;
			}
			Handle child(OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, id));
			BOOL is_in_job = FALSE;
			// An older process with the id of this parent as its own parent's belongs to an earlier process of that id.
			const std::uint64_t start = child.is_open() ? start_of(child.get()) : 0;
			if (start < parent_start || start == 0 || IsProcessInJob(child.get(), job.get(), &is_in_job) == 0) {
				continue;
			}
			if (is_in_job == FALSE) {
				// Refused where its launcher holds it in another job. It is ended through its handle then.
				AssignProcessToJobObject(job.get(), child.get());
			}
			tree.push_back({ std::move(child), id, start });
		}
	}
	const bool is_new = tree.size() > known;
	std::erase_if(tree, [&done](const Held &held) { return std::find(done.begin(), done.end(), held.id) != done.end(); });
	return is_new;
}

void ChildProcess::Impl::look() {
	if (std::chrono::steady_clock::now() - looked >= LOOK_AT_LEAST) {
		gather();
	}
}

ChildProcess::ChildProcess(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ChildProcess::~ChildProcess() = default;

std::unique_ptr<ChildProcess> ChildProcess::start(const Start &start, std::string &problem) {
	const std::wstring program = wide_of(start.command.front());
	if (is_batch(program)) {
		problem = "A batch file cannot start the game safely. Use a program or a PowerShell script.";
		return nullptr;
	}
	SECURITY_ATTRIBUTES inheritable{ sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
	const Handle input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, nullptr));
	const Handle output(CreateFileW(wide_of(start.output).c_str(), FILE_APPEND_DATA | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			&inheritable, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
	auto impl = std::make_unique<Impl>();
	impl->job = Handle(CreateJobObjectW(nullptr, nullptr));
	if (!input.is_open() || !output.is_open() || !impl->job.is_open()) {
		problem = "The output file could not be made.";
		return nullptr;
	}
	Attributes attributes({ input.get(), output.get() });
	if (!attributes.is_complete()) {
		problem = "Windows refused the start (" + std::to_string(GetLastError()) + ").";
		return nullptr;
	}
	std::wstring command;
	for (const std::string &argument : start.command) {
		command += (command.empty() ? L"" : L" ") + argument_text(wide_of(argument));
	}
	std::wstring environment = environment_with(start.environment);
	STARTUPINFOEXW info{};
	info.StartupInfo.cb = sizeof(info);
	info.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	info.StartupInfo.hStdInput = input.get();
	info.StartupInfo.hStdOutput = output.get();
	info.StartupInfo.hStdError = output.get();
	info.lpAttributeList = attributes.list();
	PROCESS_INFORMATION started{};
	if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
				environment.data(), wide_of(start.folder).c_str(), &info.StartupInfo, &started) == 0) {
		const DWORD error = GetLastError();
		problem = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? "The program to start was not found."
																				 : "Windows refused the start (" + std::to_string(error) + ").";
		return nullptr;
	}
	const Handle thread(started.hThread);
	Handle process(started.hProcess);
	// Halted until it is in the job. Windows refuses a program of the Microsoft Store that is put into a job at its start.
	if (AssignProcessToJobObject(impl->job.get(), started.hProcess) == 0 || ResumeThread(started.hThread) == static_cast<DWORD>(-1)) {
		problem = "Windows refused the start (" + std::to_string(GetLastError()) + ").";
		TerminateProcess(started.hProcess, 1);
		return nullptr;
	}
	const std::uint64_t made = start_of(process.get());
	impl->program = process.get();
	impl->tree.push_back({ std::move(process), started.dwProcessId, made });
	return std::unique_ptr<ChildProcess>(new ChildProcess(std::move(impl)));
}

bool ChildProcess::has_ended() {
	const std::lock_guard lock(impl_->mutex);
	impl_->look();
	const bool is_tree_gone = std::all_of(impl_->tree.begin(), impl_->tree.end(),
			[](const Held &held) { return WaitForSingleObject(held.process.get(), 0) == WAIT_OBJECT_0; });
	if (!is_tree_gone) {
		return false;
	}
	JOBOBJECT_BASIC_ACCOUNTING_INFORMATION count{};
	return QueryInformationJobObject(impl_->job.get(), JobObjectBasicAccountingInformation, &count, sizeof(count), nullptr) == 0 || count.ActiveProcesses == 0;
}

std::optional<std::int64_t> ChildProcess::exit_code() {
	return exit_code_of(impl_->program);
}

void ChildProcess::end_all() {
	const std::lock_guard lock(impl_->mutex);
	// Again while there was a new one: a process may start another one until it is ended itself.
	do {
		impl_->gather();
		TerminateJobObject(impl_->job.get(), 1);
		for (const Held &held : impl_->tree) {
			TerminateProcess(held.process.get(), 1);
		}
	} while (impl_->gather());
}

struct HeldProcess::Impl {
	Handle process;
};

HeldProcess::HeldProcess(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
HeldProcess::~HeldProcess() = default;

std::unique_ptr<HeldProcess> HeldProcess::hold(std::int64_t id, std::uint64_t start) {
	auto impl = std::make_unique<Impl>();
	impl->process = Handle(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(id)));
	// The handle keeps the id from another process while the start is compared.
	if (!impl->process.is_open() || remote::process_start(id) != start) {
		return nullptr;
	}
	return std::unique_ptr<HeldProcess>(new HeldProcess(std::move(impl)));
}

std::optional<std::int64_t> HeldProcess::exit_code() const {
	return exit_code_of(impl_->process.get());
}

void end_process(std::int64_t id, std::uint64_t start) {
	// The handle keeps the id from another process while the start is compared.
	const Handle process(OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(id)));
	if (process.is_open() && remote::process_start(id) == start) {
		TerminateProcess(process.get(), 1);
	}
}

} // namespace gubbins::pitwall
