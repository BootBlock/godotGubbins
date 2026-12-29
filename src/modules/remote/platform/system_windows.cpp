#include "modules/remote/platform/system.h"

#include <array>
#include <utility>

#include "core/machine_names.h"
#include "modules/remote/platform/windows_text.h"

#include <bcrypt.h>
#include <shellapi.h>

namespace gubbins::remote {

namespace {

/// Makes `folder`, with the rights of the folder above it: that of the local application data is the user's own.
std::string made(std::string folder) {
	return CreateDirectoryW(wide_of(folder).c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS
			? std::move(folder)
			: std::string();
}

/// A handle that closes with its owner.
struct Handle {
	explicit Handle(HANDLE handle) : value(handle) {}
	~Handle() {
		if (is_open()) {
			CloseHandle(value);
		}
	}
	Handle(const Handle &) = delete;
	Handle &operator=(const Handle &) = delete;
	bool is_open() const { return value != nullptr && value != INVALID_HANDLE_VALUE; }
	HANDLE value;
};

} // namespace

bool random_bytes(TokenBytes &bytes) {
	return BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

std::string private_folder() {
	const std::string base = environment_value("LOCALAPPDATA");
	return base.empty() ? std::string() : made(base + "\\godotGubbins");
}

std::string private_subfolder(const std::string &folder, std::string_view name) {
	return folder.empty() ? std::string() : made(folder + "\\" + std::string(name));
}

std::string socket_address(const std::string & /*folder*/, std::string_view id, std::string_view random) {
	return "\\\\.\\pipe\\godotGubbins-" + std::string(id) + "-" + std::string(random);
}

void remove_dead_socket(const std::string & /*folder*/, const std::string & /*address*/) {
	// A pipe goes with its process.
}

bool write_private_file(const std::string &path, std::string_view text) {
	const std::wstring target = wide_of(path);
	const std::wstring draft = target + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
	bool whole = false;
	{
		const Handle file(
				CreateFileW(draft.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
		DWORD written = 0;
		whole = file.is_open() &&
				WriteFile(file.value, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) != 0 &&
				written == text.size();
	}
	if (whole && MoveFileExW(draft.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING) != 0) {
		return true;
	}
	DeleteFileW(draft.c_str());
	return false;
}

std::optional<std::string> read_file(const std::string &path, std::size_t most_bytes) {
	const Handle file(CreateFileW(wide_of(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
	LARGE_INTEGER size{};
	if (!file.is_open() || GetFileSizeEx(file.value, &size) == 0 || size.QuadPart > static_cast<LONGLONG>(most_bytes)) {
		return std::nullopt;
	}
	std::string text(static_cast<std::size_t>(size.QuadPart), '\0');
	DWORD count = 0;
	if (ReadFile(file.value, text.data(), static_cast<DWORD>(text.size()), &count, nullptr) == 0) {
		return std::nullopt;
	}
	text.resize(count);
	return text;
}

std::vector<std::string> command_line() {
	std::vector<std::string> arguments;
	int count = 0;
	wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &count);
	for (int index = 0; wide != nullptr && index < count; ++index) {
		arguments.push_back(narrow_of(wide[index]));
	}
	LocalFree(wide);
	return arguments;
}

void end_own_process() {
	TerminateProcess(GetCurrentProcess(), 1);
}

std::int64_t own_process_id() {
	return static_cast<std::int64_t>(GetCurrentProcessId());
}

std::optional<std::uint64_t> process_start(std::int64_t id) {
	const Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(id)));
	FILETIME created{};
	FILETIME ended{};
	FILETIME kernel{};
	FILETIME user{};
	// A process that ended stays while anybody holds a handle to it: then its end is set.
	if (!process.is_open() || GetProcessTimes(process.value, &created, &ended, &kernel, &user) == 0 ||
			(ended.dwLowDateTime | ended.dwHighDateTime) != 0) {
		return std::nullopt;
	}
	return (std::uint64_t{ created.dwHighDateTime } << 32) | created.dwLowDateTime;
}

namespace {

/// The class that Windows gives each dialog box.
constexpr const wchar_t *DIALOG_CLASS = L"#32770";
/// The text of a message box is its control with this number.
constexpr int MESSAGE_ID = 0xFFFF;
/// The most characters of a title and of a text.
constexpr std::size_t MOST_CHARACTERS = 1'024;
/// How long a window may take to give its text.
constexpr UINT TEXT_MS = 200;

/// Asks `window` for its text. A window that does not answer in time gives nothing.
std::optional<std::string> text_of(HWND window) {
	std::wstring text(MOST_CHARACTERS, L'\0');
	DWORD_PTR length = 0;
	if (SendMessageTimeoutW(window, WM_GETTEXT, text.size(), reinterpret_cast<LPARAM>(text.data()), SMTO_ABORTIFHUNG, TEXT_MS, &length) == 0) {
		return std::nullopt;
	}
	return narrow_of(std::wstring_view(text).substr(0, length));
}

/// The text of a message box. A dialog of a newer kind draws all in one control, and has none.
std::optional<std::string> message_of(HWND dialog) {
	for (const wchar_t *drawn : { L"DirectUIHWND", L"DUIViewWndClassName" }) {
		if (FindWindowExW(dialog, nullptr, drawn, nullptr) != nullptr) {
			return std::nullopt;
		}
	}
	const HWND message = GetDlgItem(dialog, MESSAGE_ID);
	return message == nullptr ? std::nullopt : text_of(message);
}

BOOL CALLBACK add_dialog(HWND window, LPARAM dialogs) {
	DWORD process = 0;
	GetWindowThreadProcessId(window, &process);
	if (process != GetCurrentProcessId() || IsWindowVisible(window) == 0) {
		return TRUE;
	}
	std::array<wchar_t, 16> name{};
	GetClassNameW(window, name.data(), static_cast<int>(name.size()));
	if (std::wstring_view(name.data()) == DIALOG_CLASS) {
		reinterpret_cast<std::vector<SystemDialog> *>(dialogs)->push_back({ text_of(window).value_or(""), message_of(window) });
	}
	return TRUE;
}

} // namespace

std::optional<std::vector<SystemDialog>> system_dialogs() {
	std::vector<SystemDialog> dialogs;
	EnumWindows(&add_dialog, reinterpret_cast<LPARAM>(&dialogs));
	return dialogs;
}

void name_this_thread(const char *name) {
	SetThreadDescription(GetCurrentThread(), wide_of(name).c_str());
}

} // namespace gubbins::remote
