#include "core/machine_names.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <string_view>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#else
#error "godotGubbins builds for Windows and Linux only."
#endif

namespace gubbins {

namespace {

void add(std::vector<std::string> &names, std::string name) {
	if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end()) {
		names.push_back(std::move(name));
	}
}

/// `text` without the spaces around it.
std::string trimmed(const std::string &text) {
	constexpr const char *SPACES = " \t\r\n";
	const std::size_t first = text.find_first_not_of(SPACES);
	return first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(SPACES) - first + 1);
}

#if defined(_WIN32)
std::string utf8_of(std::wstring_view wide) {
	const int length = static_cast<int>(wide.size());
	const int bytes = length == 0 ? 0 : WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, nullptr, 0, nullptr, nullptr);
	std::string utf8(static_cast<std::size_t>(std::max(bytes, 0)), '\0');
	if (bytes > 0) {
		WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, utf8.data(), bytes, nullptr, nullptr);
	}
	return utf8;
}

/// The computer's name in `format`, in UTF-8, or empty where Windows gives none.
std::string computer_name(COMPUTER_NAME_FORMAT format) {
	DWORD length = 0;
	// Asked with no buffer, it answers the length the name needs, its terminating NUL included.
	GetComputerNameExW(format, nullptr, &length);
	if (length == 0) {
		return std::string();
	}
	std::wstring wide(length, L'\0');
	if (!GetComputerNameExW(format, wide.data(), &length) || length == 0) {
		return std::string();
	}
	return utf8_of(std::wstring_view(wide).substr(0, length));
}
#endif

} // namespace

std::string environment_value(const char *name) {
#if defined(_WIN32)
	// The program's own copy of the environment is in the code page of the system, which lacks most letters.
	const std::wstring wide_name(name, name + std::string_view(name).size());
	std::wstring wide(static_cast<std::size_t>(GetEnvironmentVariableW(wide_name.c_str(), nullptr, 0)), L'\0');
	if (wide.empty()) {
		return {};
	}
	wide.resize(static_cast<std::size_t>(GetEnvironmentVariableW(wide_name.c_str(), wide.data(), static_cast<DWORD>(wide.size()))));
	return utf8_of(wide);
#else
	const char *value = std::getenv(name);
	return value == nullptr ? std::string() : std::string(value);
#endif
}

logic::RedactionInputs machine_redaction_inputs() {
	logic::RedactionInputs inputs;
	for (const char *name : { "USERNAME", "USER", "LOGNAME" }) {
		add(inputs.user_names, trimmed(environment_value(name)));
	}
	// The home folder's own name: on most machines the account's, and the one a path shows.
	for (const char *name : { "USERPROFILE", "HOME" }) {
		std::string home = environment_value(name);
		if (!home.empty() && (home.back() == '/' || home.back() == '\\')) {
			home.pop_back();
		}
		add(inputs.user_names, home.substr(home.find_last_of("/\\") + 1));
	}
	// The machine's names from the system itself, which a desktop launch's environment often lacks, then the
	// environment's.
	inputs.host_names = machine_host_names();
	for (const char *name : { "COMPUTERNAME", "HOSTNAME", "HOST" }) {
		add(inputs.host_names, trimmed(environment_value(name)));
	}
	return inputs;
}

std::vector<std::string> machine_host_names() {
	std::vector<std::string> names;
#if defined(_WIN32)
	for (const COMPUTER_NAME_FORMAT format :
			{ ComputerNameNetBIOS, ComputerNameDnsHostname, ComputerNameDnsFullyQualified }) {
		add(names, computer_name(format));
	}
#else
	// POSIX caps a host name at 255 bytes; the last byte is kept a NUL, as a name cut short may lack its own.
	std::array<char, 256> name{};
	if (gethostname(name.data(), name.size() - 1) == 0) {
		add(names, std::string(name.data()));
	}
#endif
	return names;
}

} // namespace gubbins
