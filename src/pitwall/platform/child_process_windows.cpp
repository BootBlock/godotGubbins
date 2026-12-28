#include "pitwall/platform/child_process.h"

#include <algorithm>
#include <cwctype>
#include <string_view>

#include "modules/remote/platform/system.h"
#include "modules/remote/platform/windows_text.h"

namespace gubbins::pitwall {

namespace {

using remote::wide_of;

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

/// `argument` as the program that starts takes it apart again (`CommandLineToArgvW`).
std::wstring quoted(const std::wstring &argument) {
	if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
		return argument;
	}
	std::wstring text = L"\"";
	std::size_t slashes = 0;
	for (const wchar_t character : argument) {
		if (character == L'\\') {
			++slashes;
			continue;
		}
		// Slashes count double only before a quote.
		text.append(character == L'"' ? slashes * 2 + 1 : slashes, L'\\');
		slashes = 0;
		text.push_back(character);
	}
	text.append(slashes * 2, L'\\');
	return text + L"\"";
}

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

/// The attributes of a start: the only handles that the program inherits, and the job that holds it and all that it starts.
class Attributes {
public:
	Attributes(std::vector<HANDLE> inherited, HANDLE job) : inherited_(std::move(inherited)), job_(job) {
		SIZE_T size = 0;
		InitializeProcThreadAttributeList(nullptr, COUNT, 0, &size);
		memory_.resize(size);
		is_ready_ = InitializeProcThreadAttributeList(list(), COUNT, 0, &size) != 0;
		is_complete_ = is_ready_ &&
				UpdateProcThreadAttribute(list(), 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited_.data(), inherited_.size() * sizeof(HANDLE), nullptr, nullptr) != 0 &&
				UpdateProcThreadAttribute(list(), 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &job_, sizeof(job_), nullptr, nullptr) != 0;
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
	static constexpr DWORD COUNT = 2;
	/// The list keeps pointers to these.
	std::vector<HANDLE> inherited_;
	HANDLE job_;
	std::vector<unsigned char> memory_;
	bool is_ready_ = false;
	bool is_complete_ = false;
};

std::optional<std::int64_t> exit_code_of(const Handle &process) {
	DWORD code = 0;
	if (WaitForSingleObject(process.get(), 0) != WAIT_OBJECT_0 || GetExitCodeProcess(process.get(), &code) == 0) {
		return std::nullopt;
	}
	return static_cast<std::int64_t>(code);
}

} // namespace

struct ChildProcess::Impl {
	Handle process;
	Handle job;
};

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
	Attributes attributes({ input.get(), output.get() }, impl->job.get());
	if (!attributes.is_complete()) {
		problem = "Windows refused the start (" + std::to_string(GetLastError()) + ").";
		return nullptr;
	}
	std::wstring command;
	for (const std::string &argument : start.command) {
		command += (command.empty() ? L"" : L" ") + quoted(wide_of(argument));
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
	if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
				environment.data(), wide_of(start.folder).c_str(), &info.StartupInfo, &started) == 0) {
		const DWORD error = GetLastError();
		problem = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? "The program to start was not found."
																				 : "Windows refused the start (" + std::to_string(error) + ").";
		return nullptr;
	}
	CloseHandle(started.hThread);
	impl->process = Handle(started.hProcess);
	return std::unique_ptr<ChildProcess>(new ChildProcess(std::move(impl)));
}

bool ChildProcess::has_ended() {
	if (WaitForSingleObject(impl_->process.get(), 0) != WAIT_OBJECT_0) {
		return false;
	}
	JOBOBJECT_BASIC_ACCOUNTING_INFORMATION count{};
	return QueryInformationJobObject(impl_->job.get(), JobObjectBasicAccountingInformation, &count, sizeof(count), nullptr) == 0 || count.ActiveProcesses == 0;
}

std::optional<std::int64_t> ChildProcess::exit_code() {
	return exit_code_of(impl_->process);
}

void ChildProcess::end_all() {
	TerminateJobObject(impl_->job.get(), 1);
	// A program of the Microsoft Store may have left the job.
	TerminateProcess(impl_->process.get(), 1);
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
	return exit_code_of(impl_->process);
}

void end_process(std::int64_t id, std::uint64_t start) {
	// The handle keeps the id from another process while the start is compared.
	const Handle process(OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(id)));
	if (process.is_open() && remote::process_start(id) == start) {
		TerminateProcess(process.get(), 1);
	}
}

} // namespace gubbins::pitwall
