// Pins FrameQueue, which hands the render thread's frames to the main thread. The regressions each catches: frames given
// out of order or twice, a full queue that drops the newest frame or grows, a frame's room not given back to its
// writer (an allocation a frame), and a frame torn or lost between two threads that keep pace.
#include <doctest/doctest.h>

#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "modules/gpu_passes/logic/frame_queue.h"

using gubbins::gpu_passes::FrameQueue;

TEST_CASE("frames come out in the order they went in, each once") {
	FrameQueue<int, 3> queue;
	int frame = 0;
	CHECK_FALSE(queue.pop(frame));
	for (int number = 1; number <= 5; ++number) {
		int pushed = number;
		queue.push(pushed);
		REQUIRE(queue.pop(frame));
		CHECK(frame == number);
	}
	CHECK_FALSE(queue.pop(frame));
	CHECK(frame == 5);
}

TEST_CASE("a full queue drops its oldest frame") {
	FrameQueue<int, 3> queue;
	for (int number = 1; number <= 5; ++number) {
		int pushed = number;
		queue.push(pushed);
	}
	std::vector<int> got;
	for (int frame = 0; queue.pop(frame);) {
		got.push_back(frame);
	}
	CHECK(got == std::vector<int>{ 3, 4, 5 });
}

TEST_CASE("a frame's room goes round between the two sides") {
	FrameQueue<std::vector<int>, 2> queue;
	std::vector<int> writer;
	std::vector<int> reader;
	// Every frame that goes round has grown once each has been written: the queue's two, the writer's and the reader's.
	for (int turn = 0; turn < 8; ++turn) {
		writer.assign(64, turn);
		queue.push(writer);
		REQUIRE(queue.pop(reader));
		CHECK(reader.front() == turn);
	}
	CHECK(writer.capacity() >= 64);
}

TEST_CASE("a cleared queue holds nothing") {
	FrameQueue<int, 2> queue;
	int frame = 7;
	queue.push(frame);
	queue.clear();
	CHECK_FALSE(queue.pop(frame));
}

TEST_CASE("two threads that keep pace pass every frame whole") {
	constexpr std::uint64_t FRAMES = 5'000;
	constexpr std::size_t ROOM = 4;
	FrameQueue<std::vector<std::uint64_t>, ROOM> queue;
	std::atomic<std::uint64_t> taken = 0;
	std::thread writer([&] {
		std::vector<std::uint64_t> frame;
		for (std::uint64_t number = 0; number < FRAMES; ++number) {
			while (number - taken.load() >= ROOM) {
				std::this_thread::yield();
			}
			frame.assign(16, number);
			queue.push(frame);
		}
	});
	std::uint64_t wrong = 0;
	std::vector<std::uint64_t> frame;
	for (std::uint64_t number = 0; number < FRAMES;) {
		if (!queue.pop(frame)) {
			std::this_thread::yield();
			continue;
		}
		wrong += frame == std::vector<std::uint64_t>(16, number) ? 0 : 1;
		taken.store(++number);
	}
	writer.join();
	CHECK(wrong == 0);
}
