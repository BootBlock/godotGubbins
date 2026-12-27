// Pins the reading of Linux's /proc and /sys texts by the counters. The regressions each catches: a process whose name
// holds a space or a ')' read from the wrong field (the name counted to its first ')' rather than its last); a field
// of a text a full buffer cut short read as a smaller number rather than missing; a `kB` field read as bytes, or a
// field of another unit taken as KiB; a missing smaps_rollup field read as 0 rather than unknown; the machine's total
// counting the guests twice, or a /proc/stat with too few fields, or a per-processor line, read as the machine's; a
// sysfs number misread in hexadecimal or without its line; one DRM client open through two files counted twice, or a
// client of another device counted, or no client's video memory read as 0; DRM sizes in KiB or MiB not scaled; the
// engine's vendor's name matched to the wrong PCI vendor, or a name of none matched to one; and a graphics device
// guessed: another vendor's card, any card for a vendor not known, or one of two cards of the engine's vendor.
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

#include "modules/counters/logic/proc_text.h"

using gubbins::counters::drm_memory_bytes;
using gubbins::counters::DrmCardChoice;
using gubbins::counters::DrmClient;
using gubbins::counters::DrmVramSum;
using gubbins::counters::find_keyed_number;
using gubbins::counters::find_kib_field;
using gubbins::counters::KeyedNumber;
using gubbins::counters::MachineTicks;
using gubbins::counters::parse_drm_client;
using gubbins::counters::parse_machine_ticks;
using gubbins::counters::parse_process_ticks;
using gubbins::counters::parse_sysfs_number;
using gubbins::counters::path_leaf;
using gubbins::counters::pci_vendor_of;
using gubbins::counters::ProcessTicks;

namespace {

/// A `/proc/<pid>/stat` line of the process named `name`, its user time `user` and system time `system` ticks.
std::string stat_line(std::string_view name, std::string_view user, std::string_view system) {
	std::string line = "4242 (";
	line += name;
	// state ppid pgrp session tty_nr tpgid flags minflt cminflt majflt cmajflt utime stime cutime cstime ...
	line += ") S 1 4242 4242 0 -1 4194560 9001 0 12 0 ";
	line += user;
	line += ' ';
	line += system;
	line += " 0 0 20 0 9 0 777 123456789 2048 18446744073709551615\n";
	return line;
}

/// A `smaps_rollup` text with each of its private fields in `fields` (a field left out where its text is empty).
std::string smaps_rollup(std::string_view clean, std::string_view dirty) {
	std::string text = "55d0c0de0000-7ffd0c0de000 ---p 00000000 00:00 0                          [rollup]\n"
					   "Rss:              812344 kB\n"
					   "Pss:              790001 kB\n"
					   "Shared_Clean:      20480 kB\n"
					   "Shared_Dirty:       1024 kB\n";
	if (!clean.empty()) {
		text += "Private_Clean:     ";
		text += clean;
		text += " kB\n";
	}
	if (!dirty.empty()) {
		text += "Private_Dirty:     ";
		text += dirty;
		text += " kB\n";
	}
	text += "Referenced:       800000 kB\nAnonymous:        700000 kB\nSwap:                  0 kB\n";
	return text;
}

/// An `fdinfo` text of a DRM file of the client `id` on the device `pdev`, holding `vram` of video memory.
std::string drm_fdinfo(std::string_view id, std::string_view pdev, std::string_view vram) {
	std::string text = "pos:\t0\nflags:\t02100002\nmnt_id:\t26\nino:\t1047\ndrm-driver:\tamdgpu\n";
	if (!pdev.empty()) {
		text += "drm-pdev:\t";
		text += pdev;
		text += '\n';
	}
	text += "drm-client-id:\t";
	text += id;
	text += "\ndrm-memory-gtt: \t1024 KiB\n";
	if (!vram.empty()) {
		text += "drm-memory-vram:\t";
		text += vram;
		text += '\n';
	}
	text += "drm-engine-gfx:\t123456789 ns\n";
	return text;
}

constexpr std::string_view OURS = "0000:03:00.0";
constexpr std::string_view THEIRS = "0000:0a:00.0";

} // namespace

TEST_CASE("a process's times are counted from the last ')' of its name") {
	for (const std::string_view name : { std::string_view("godot"), std::string_view("my game"),
				 std::string_view("a) b (c"), std::string_view(") ) )") }) {
		CAPTURE(name);
		const std::optional<ProcessTicks> ticks = parse_process_ticks(stat_line(name, "1500", "250"));
		REQUIRE(ticks.has_value());
		CHECK(ticks->user == 1500);
		CHECK(ticks->system == 250);
		CHECK(ticks->total() == 1750);
	}
}

TEST_CASE("a stat text cut short, or not a stat text, gives no times") {
	const std::string whole = stat_line("game", "1500", "2500");
	const std::size_t system_at = whole.find(" 2500 ") + 1;
	CHECK_FALSE(parse_process_ticks(whole.substr(0, system_at + 2)).has_value()); // "25" of "2500"
	CHECK_FALSE(parse_process_ticks(whole.substr(0, system_at + 4)).has_value()); // the field's end unseen
	CHECK(parse_process_ticks(whole.substr(0, system_at + 5)).has_value());
	CHECK_FALSE(parse_process_ticks("4242 game S 1 2 3").has_value());
	CHECK_FALSE(parse_process_ticks(stat_line("game", "-3", "1")).has_value());
	CHECK_FALSE(parse_process_ticks(stat_line("game", "12x", "1")).has_value());
}

TEST_CASE("a kB field is read in bytes, and only from a whole line in kB") {
	const std::string status = "Name:\tmy game\nVmPeak:\t 2000000 kB\nVmRSS:\t  812344 kB\nThreads:\t42\n";
	CHECK(find_kib_field(status, "VmRSS") == 812344LL * 1024);
	CHECK_FALSE(find_kib_field(status, "Threads").has_value()); // no unit
	CHECK_FALSE(find_kib_field(status, "VmSwap").has_value());
	CHECK_FALSE(find_kib_field(status, "VmRS").has_value()); // a key is a whole key
	CHECK_FALSE(find_kib_field("VmRSS:\t  812344 MB\n", "VmRSS").has_value());
	CHECK_FALSE(find_kib_field("VmRSS:\t  812344 kB", "VmRSS").has_value()); // its line cut short
	CHECK_FALSE(find_kib_field("VmRSS:\t  8123", "VmRSS").has_value());
	CHECK_FALSE(find_kib_field("VmRSS:\t 99999999999999999999 kB\n", "VmRSS").has_value());
	CHECK_FALSE(find_kib_field("VmRSS:\t 9007199254740993 kB\n", "VmRSS").has_value()); // past 64 bits in bytes
	const std::optional<KeyedNumber> threads = find_keyed_number(status, "Threads");
	REQUIRE(threads.has_value());
	CHECK(threads->number == 42);
	CHECK(threads->unit.empty());
}

TEST_CASE("smaps_rollup's private fields are read, and a missing one is missing") {
	const std::string both = smaps_rollup("4096", "65536");
	CHECK(find_kib_field(both, "Private_Clean") == 4096LL * 1024);
	CHECK(find_kib_field(both, "Private_Dirty") == 65536LL * 1024);
	CHECK_FALSE(find_kib_field(smaps_rollup("4096", ""), "Private_Dirty").has_value());
	CHECK_FALSE(find_kib_field(smaps_rollup("", "65536"), "Private_Clean").has_value());
	// A buffer that filled cut the text inside the dirty pages' line.
	const std::size_t dirty_at = both.find("Private_Dirty");
	CHECK_FALSE(find_kib_field(both.substr(0, dirty_at + 22), "Private_Dirty").has_value());
	CHECK(find_kib_field(both.substr(0, dirty_at + 22), "Private_Clean") == 4096LL * 1024);
}

TEST_CASE("the machine's times come from the cpu line, the guests not counted twice") {
	// user nice system idle iowait irq softirq steal guest guest_nice
	const std::optional<MachineTicks> ticks =
			parse_machine_ticks("cpu  1000 20 300 5000 400 10 30 40 600 7\ncpu0 500 10 150 2500 200 5 15 20 300 3\n");
	REQUIRE(ticks.has_value());
	CHECK(ticks->total == 1000 + 20 + 300 + 5000 + 400 + 10 + 30 + 40);
	CHECK(ticks->idle == 5000);
	CHECK(ticks->iowait == 400);
	const std::optional<MachineTicks> old = parse_machine_ticks("cpu 10 0 5 80 5\n");
	REQUIRE(old.has_value());
	CHECK(old->total == 100);
	CHECK_FALSE(parse_machine_ticks("cpu 10 0 5 80\n").has_value()); // no I/O wait
	CHECK_FALSE(parse_machine_ticks("cpu0 500 10 150 2500 200 5 15 20\n").has_value());
	CHECK_FALSE(parse_machine_ticks("cpu  1000 20 300 5000 400 10").has_value()); // cut short
	CHECK_FALSE(parse_machine_ticks("intr 1000 20 300 5000 400\n").has_value());
	CHECK_FALSE(parse_machine_ticks("cpu  1000 20 x 5000 400\n").has_value());
}

TEST_CASE("a sysfs file's number is read in decimal or hexadecimal, from its whole line") {
	CHECK(parse_sysfs_number("42\n") == 42);
	CHECK(parse_sysfs_number("0x1002\n") == 0x1002);
	CHECK(parse_sysfs_number("17163091968\n") == 17163091968LL);
	CHECK_FALSE(parse_sysfs_number("42").has_value());
	CHECK_FALSE(parse_sysfs_number("\n").has_value());
	CHECK_FALSE(parse_sysfs_number("0x\n").has_value());
	CHECK_FALSE(parse_sysfs_number("busy\n").has_value());
	CHECK_FALSE(parse_sysfs_number("-1\n").has_value());
}

TEST_CASE("an fdinfo names its DRM client, its device and its video memory") {
	const std::optional<DrmClient> client = parse_drm_client(drm_fdinfo("17", OURS, "524288 KiB"));
	REQUIRE(client.has_value());
	CHECK(client->id == 17);
	CHECK(client->pdev == OURS);
	CHECK(client->vram_bytes == 524288LL * 1024);
	CHECK_FALSE(parse_drm_client("pos:\t0\nflags:\t02\nmnt_id:\t26\nino:\t1047\n").has_value()); // no DRM file
	const std::string whole = drm_fdinfo("17", OURS, "");
	const std::size_t id_at = whole.find("drm-client-id:\t") + 15;
	CHECK_FALSE(parse_drm_client(whole.substr(0, id_at + 1)).has_value()); // cut inside its id
	CHECK(parse_drm_client(whole.substr(0, id_at + 3)).has_value());
	const std::optional<DrmClient> none = parse_drm_client(drm_fdinfo("18", "", ""));
	REQUIRE(none.has_value());
	CHECK(none->pdev.empty());
	CHECK_FALSE(none->vram_bytes.has_value());
	const std::optional<DrmClient> newer = parse_drm_client("drm-client-id:\t4\ndrm-resident-vram:\t2 MiB\n");
	REQUIRE(newer.has_value());
	CHECK(newer->vram_bytes == 2LL * 1024 * 1024);
}

TEST_CASE("DRM sizes are bytes, KiB or MiB") {
	CHECK(drm_memory_bytes(KeyedNumber{ 512, "" }) == 512);
	CHECK(drm_memory_bytes(KeyedNumber{ 3, "KiB" }) == 3 * 1024);
	CHECK(drm_memory_bytes(KeyedNumber{ 3, "MiB" }) == 3 * 1024 * 1024);
	CHECK_FALSE(drm_memory_bytes(KeyedNumber{ 3, "GiB" }).has_value());
	CHECK_FALSE(drm_memory_bytes(KeyedNumber{ 9'000'000'000'000'000, "MiB" }).has_value());
}

TEST_CASE("a client open through two files is counted once, and another device's not at all") {
	DrmVramSum sum;
	sum.begin(OURS);
	const std::string first = drm_fdinfo("17", OURS, "1024 KiB");
	const std::string duplicate = drm_fdinfo("17", OURS, "1024 KiB");
	const std::string second = drm_fdinfo("21", OURS, "3 MiB");
	const std::string foreign = drm_fdinfo("30", THEIRS, "64 MiB");
	for (const std::string *text : { &first, &duplicate, &second, &foreign }) {
		const std::optional<DrmClient> client = parse_drm_client(*text);
		REQUIRE(client.has_value());
		sum.add(*client);
	}
	CHECK(sum.clients() == 2);
	CHECK(sum.total() == 1024LL * 1024 + 3LL * 1024 * 1024);

	sum.begin(OURS);
	CHECK(sum.clients() == 0);
	CHECK_FALSE(sum.total().has_value()); // no client: unknown, never 0
	sum.add(*parse_drm_client(drm_fdinfo("40", "", "")));
	CHECK(sum.clients() == 1);
	CHECK_FALSE(sum.total().has_value()); // a client that gives no video memory
	sum.add(*parse_drm_client(drm_fdinfo("41", "", "0 KiB")));
	CHECK(sum.total() == 0);
}

TEST_CASE("the engine's vendor's name gives its PCI vendor by a word of it") {
	CHECK(pci_vendor_of(L"AMD") == 0x1002u);
	CHECK(pci_vendor_of(L"ATI Technologies Inc.") == 0x1002u);
	CHECK(pci_vendor_of(L"NVIDIA Corporation") == 0x10DEu);
	CHECK(pci_vendor_of(L"Intel Open Source Technology Center") == 0x8086u);
	CHECK(pci_vendor_of(L"intel") == 0x8086u);
	CHECK_FALSE(pci_vendor_of(L"Mesa").has_value()); // a software renderer's
	CHECK_FALSE(pci_vendor_of(L"").has_value());
	CHECK_FALSE(pci_vendor_of(L"Charm Graphics").has_value()); // "arm" inside a word is no word
	CHECK_FALSE(pci_vendor_of(L"NVIDIAX").has_value());
}

TEST_CASE("a path's leaf is its last part") {
	CHECK(path_leaf("../../../0000:03:00.0") == OURS);
	CHECK(path_leaf("0000:03:00.0") == OURS);
	CHECK(path_leaf("/sys/devices/pci0000:00/0000:03:00.0/") == OURS);
	CHECK(path_leaf("").empty());
}

TEST_CASE("the engine's device is the one card of its vendor") {
	DrmCardChoice amd(L"AMD");
	REQUIRE(amd.knows_vendor());
	amd.offer(0, 0x10DE); // an NVIDIA card first
	amd.offer(1, 0x1002);
	amd.offer(2, std::nullopt); // a device whose vendor could not be read (simpledrm)
	CHECK(amd.chosen() == 1L);
}

TEST_CASE("two cards of the engine's vendor, or none, choose no device") {
	DrmCardChoice apu_and_discrete(L"AMD");
	apu_and_discrete.offer(0, 0x1002); // the integrated GPU
	apu_and_discrete.offer(1, 0x1002); // the discrete GPU the game may render with
	CHECK_FALSE(apu_and_discrete.chosen().has_value());
	DrmCardChoice intel(L"Intel");
	intel.offer(0, 0x1002);
	CHECK_FALSE(intel.chosen().has_value()); // never the lowest card with a counter's file
}

TEST_CASE("a vendor not known (a software renderer's) chooses no device") {
	DrmCardChoice software(L"Mesa");
	CHECK_FALSE(software.knows_vendor());
	software.offer(0, 0x1002);
	CHECK_FALSE(software.chosen().has_value());
}
