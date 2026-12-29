#include "core/platform/unseen_process.h"

#include <array>
#include <map>

#include "core/platform/windows_text.h"

namespace gubbins::unseen_process {

namespace {

constexpr const wchar_t *DESKTOP_NAME = L"godotGubbins";

/// The desktop, the job that ends the programs with this one, and the programs, until this program ends.
struct Started {
	HDESK desktop = nullptr;
	HANDLE job = nullptr;
	std::map<std::int32_t, HANDLE> processes;
};

Started &started() {
	static Started all;
	return all;
}

/// Makes what `start` needs, once. False where the system gives no desktop.
bool prepare() {
	Started &all = started();
	if (all.job == nullptr) {
		all.job = CreateJobObjectW(nullptr, nullptr);
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
		limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(all.job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
	}
	if (all.desktop == nullptr) {
		all.desktop = CreateDesktopW(DESKTOP_NAME, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
	}
	return all.job != nullptr && all.desktop != nullptr;
}

} // namespace

bool is_supported() {
	return true;
}

std::int32_t start(const std::string &program, const std::vector<std::string> &arguments) {
	if (!prepare()) {
		return -1;
	}
	std::wstring line = argument_text(wide_of(program));
	for (const std::string &argument : arguments) {
		line += L" " + argument_text(wide_of(argument));
	}
	std::wstring desktop = DESKTOP_NAME;
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	startup.lpDesktop = desktop.data();
	PROCESS_INFORMATION process{};
	// Suspended until the job holds it, so that it can start nothing outside the job.
	if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &startup, &process) == 0) {
		return -1;
	}
	AssignProcessToJobObject(started().job, process.hProcess);
	ResumeThread(process.hThread);
	CloseHandle(process.hThread);
	const auto id = static_cast<std::int32_t>(process.dwProcessId);
	started().processes[id] = process.hProcess;
	return id;
}

bool is_known(std::int32_t id) {
	return started().processes.contains(id);
}

std::optional<std::int32_t> exit_code(std::int32_t id) {
	const HANDLE process = started().processes.at(id);
	DWORD code = 0;
	if (WaitForSingleObject(process, 0) != WAIT_OBJECT_0 || GetExitCodeProcess(process, &code) == 0) {
		return std::nullopt;
	}
	return static_cast<std::int32_t>(code);
}

void stop(std::int32_t id) {
	constexpr UINT KILLED = 1;
	TerminateProcess(started().processes.at(id), KILLED);
}

bool is_unseen() {
	constexpr std::size_t MOST_LETTERS = 64;
	std::array<wchar_t, MOST_LETTERS> name{};
	return GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, name.data(),
				   static_cast<DWORD>(sizeof(name)), nullptr) != 0 &&
			std::wstring_view(name.data()) == DESKTOP_NAME;
}

} // namespace gubbins::unseen_process
