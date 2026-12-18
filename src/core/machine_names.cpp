#include "core/machine_names.h"

#include <algorithm>
#include <array>
#include <initializer_list>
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

#if defined(_WIN32)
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
	const int wide_length = static_cast<int>(length);
	const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_length, nullptr, 0, nullptr, nullptr);
	if (bytes <= 0) {
		return std::string();
	}
	std::string utf8(static_cast<std::size_t>(bytes), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_length, utf8.data(), bytes, nullptr, nullptr);
	return utf8;
}
#endif

} // namespace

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
