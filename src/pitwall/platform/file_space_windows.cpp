#include "pitwall/platform/file_space.h"

#include "modules/remote/platform/windows_text.h"

#include <winioctl.h>

namespace gubbins::pitwall {

bool free_file_start(const std::string &path, std::uint64_t bytes) {
	const HANDLE file = CreateFileW(remote::wide_of(path).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return false;
	}
	FILE_ZERO_DATA_INFORMATION range{};
	range.BeyondFinalZero.QuadPart = static_cast<LONGLONG>(bytes);
	DWORD count = 0;
	// Only in a sparse file does the zeroed part give its space back.
	const bool is_done = DeviceIoControl(file, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &count, nullptr) != 0 &&
			DeviceIoControl(file, FSCTL_SET_ZERO_DATA, &range, sizeof(range), nullptr, 0, &count, nullptr) != 0;
	CloseHandle(file);
	return is_done;
}

} // namespace gubbins::pitwall
