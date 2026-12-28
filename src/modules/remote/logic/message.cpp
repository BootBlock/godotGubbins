#include "modules/remote/logic/message.h"

namespace gubbins::remote {

namespace {

void append_number(std::string &out, std::size_t value) {
	for (int shift = 0; shift < 32; shift += 8) {
		out.push_back(static_cast<char>((value >> shift) & 0xFFu));
	}
}

std::uint32_t number_at(std::string_view bytes, std::size_t at) {
	std::uint32_t value = 0;
	for (std::size_t i = 0; i < 4; ++i) {
		value |= std::uint32_t{ static_cast<unsigned char>(bytes[at + i]) } << (8 * i);
	}
	return value;
}

} // namespace

bool append_message(std::string &out, std::string_view json, std::string_view block) {
	if (json.size() > OPEN_LIMITS.json_bytes || block.size() > OPEN_LIMITS.block_bytes) {
		return false;
	}
	out.reserve(out.size() + MESSAGE_HEADER_BYTES + json.size() + block.size());
	append_number(out, MESSAGE_VERSION);
	append_number(out, json.size());
	append_number(out, block.size());
	out.append(json);
	out.append(block);
	return true;
}

void MessageReader::add(std::string_view bytes) {
	json_ = block_ = {};
	if (refused_ != ReadState::NEEDS_MORE) {
		return;
	}
	bytes_.erase(0, start_);
	start_ = 0;
	bytes_.append(bytes);
}

ReadState MessageReader::next() {
	json_ = block_ = {};
	if (refused_ != ReadState::NEEDS_MORE) {
		return refused_;
	}
	const std::string_view rest = std::string_view(bytes_).substr(start_);
	if (rest.size() < MESSAGE_HEADER_BYTES) {
		return ReadState::NEEDS_MORE;
	}
	if (number_at(rest, 0) != MESSAGE_VERSION) {
		return refuse(ReadState::WRONG_VERSION);
	}
	const std::size_t json_size = number_at(rest, 4);
	const std::size_t block_size = number_at(rest, 8);
	if (json_size > limits_.json_bytes || block_size > limits_.block_bytes) {
		return refuse(ReadState::TOO_LARGE);
	}
	const std::size_t size = MESSAGE_HEADER_BYTES + json_size + block_size;
	if (rest.size() < size) {
		return ReadState::NEEDS_MORE;
	}
	json_ = rest.substr(MESSAGE_HEADER_BYTES, json_size);
	block_ = rest.substr(MESSAGE_HEADER_BYTES + json_size, block_size);
	start_ += size;
	return ReadState::READY;
}

ReadState MessageReader::refuse(ReadState why) {
	refused_ = why;
	std::string().swap(bytes_);
	start_ = 0;
	return why;
}

} // namespace gubbins::remote
