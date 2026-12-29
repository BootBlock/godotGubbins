# Counters: the machine's and the process's counters

Counters reads what the engine does not: the game's process's processor use and memory, the whole
machine's processor use, the load of the GPU the game renders with and the video memory. Each is a
figure, `counter.<id>`, that a Redline board shows and a Diagnose trigger reads, read once a second
on a worker thread of its own, and only while something holds it. A counter the platform cannot read
says why, as a fixed reason; it never shows a guess.
Stability: **experimental** (its API may change before 1.0).

With the Project Setting `gubbins/modules/counters/enabled` off (or `GUBBINS_MODULE_COUNTERS=OFF` at
build time) it does nothing at all: no counter figure resolves (a layout or a rule that names one
leaves it out quietly, `GubbinsFigures.get_missing_module`, the shipped layout's Counters heading
with it), no worker starts, nothing is read, and every counter's reason says the module is off.

## The figures

| Figure | What it is | Windows | Linux |
|---|---|---|---|
| `counter.process_cpu` | The game's processor time as a share of the whole machine's (every logical processor), over the last second, in percent. | `GetProcessTimes` | The process's processor clock (`CLOCK_PROCESS_CPUTIME_ID`) |
| `counter.machine_cpu` | The whole machine's processor use, by every process, over the last second, in percent. | PDH `\Processor Information(_Total)\% Processor Utility` | `/proc/stat` (the total less the idle and the I/O wait) |
| `counter.process_private` | The memory the game's process holds for itself alone, in bytes. | Private bytes (commit charge) | `smaps_rollup`'s private pages, clean and dirty: resident pages, a different measure from Windows' |
| `counter.process_resident` | The game's process's memory now in physical RAM, in bytes. | Working set | `VmRSS` |
| `counter.gpu_load` | The load of the busiest engine of the adapter the game renders with, by every process, over the last second, in percent. | PDH `\GPU Engine(*)\Utilization Percentage`, summed per engine of the adapter as Task Manager does | The device's `gpu_busy_percent` (amdgpu) |
| `counter.video_memory_used` | The video memory the game's process uses on that adapter, in bytes. | DXGI `QueryVideoMemoryInfo`'s usage | Each of the process's DRM clients' `drm-memory-vram` (or `drm-resident-vram`) in `/proc/self/fdinfo`, a client counted once |
| `counter.video_memory_budget` | The video memory the system lets the process use before it is under pressure, in bytes. | DXGI's budget | None: Linux has no such measure |
| `counter.video_memory_total` | The adapter's dedicated video memory, in bytes. | DXGI's dedicated video memory | The device's `mem_info_vram_total` (amdgpu) |

The machine's RAM is the core's (`machine_in_use`, `machine_available`), not repeated here. The
shipped full layout shows every counter under the heading `heading.counters` at the foot of its
Memory tab; a board reads them only while that tab is shown.

The adapter is the one the engine renders with, and never a guess. On Windows it is the one adapter
of DXGI's with the engine's adapter's name (`RenderingServer.get_video_adapter_name()`); on Linux the
graphics device (`/sys/class/drm/card<n>/device`) is the one card of the engine's adapter's vendor
(`get_video_adapter_vendor()`). Where none matches, or more than one does (two cards of one model on
Windows; an integrated and a discrete GPU of one vendor on Linux, or a software renderer, whose
vendor is no card's), the adapter's counters have no value and say why. The adapter's name and
vendor are compared and never shown, exported or stored.

## The reader

One reader serves every board and rule. It starts its worker thread at the first read of a held
counter and reads only the counters held, once a second, a second after the last read was asked for
(never after it finished, so a board that samples once a second gets a reading at each sample);
while nothing holds a counter it reads nothing and costs nothing. The main thread never waits for a
read: a board's sample claims the finished reading and asks for the next. A counter whose hold
begins reads nothing until its first reading arrives, and a rate's first reading after its hold
begins (whose span began before it) is dropped, so a rate shows one to two seconds after it is first
held. A system library (Windows) or a file (Linux) is opened at the first read that needs it and
kept open between reads; the worker's buffers keep their size.

`GubbinsCounters` answers for a counter from any script: `get_ids()`, `get_value(id)` (NAN where it
has no value), `is_available(id)`, `get_reason(id)` (the reason's text, translated) and
`get_reason_code(id)` (one of the `REASON_*` constants; -1 for an id that is no counter's), and
`is_reader_running()` and `get_read_count()`. Call them on the main thread. They hold nothing: a counter
has a value only while a board or a rule holds it.

The machine's RAM has a class of its own in the core, which works with this module off:
`GubbinsMachineMemory.physical_bytes()`, `in_use_bytes()` and `available_bytes()`, read on a worker thread at
most once a second. Each is `UNKNOWN` until the first reading is there. `physical_now()` reads at once, on any thread.

## Unavailable figures

A counter with no value reads NAN, "unknown" to a trigger (so it never fires a rule), and keeps a
fixed reason, with the platform's status where a call failed (a PDH status, an HRESULT or an errno).
A reason's text never names a path, a device or the adapter.

| Reason | When |
|---|---|
| `REASON_NOT_READ_YET` | Not read since it was held, or its rate has no span yet. |
| `REASON_PLATFORM_UNSUPPORTED` | The platform has no reader of the counters in this build (neither Windows nor Linux). |
| `REASON_MODULE_OFF` | The module is switched off. |
| `REASON_LIBRARY_MISSING` | `pdh.dll` or `dxgi.dll` did not load. |
| `REASON_INTERFACE_MISSING` | The library lacks a function or an interface the read needs. |
| `REASON_COUNTER_MISSING` | The system has no such performance counter. |
| `REASON_CALL_FAILED` | A call of the platform failed; its status is kept. |
| `REASON_NO_ADAPTER_MATCH` | No adapter of DXGI's, or more than one, has the engine's adapter's name (never a guess). |
| `REASON_NO_RENDERING_ADAPTER` | The engine renders with no adapter (it runs headless). |
| `REASON_DRIVER_GIVES_NONE` | The driver gives no such figure (a Linux driver other than amdgpu has no `gpu_busy_percent`; a driver whose `fdinfo` gives no video memory; on Windows, a driver with no GPU engine counters, or an adapter with no dedicated video memory). |
| `REASON_NO_DRM_DEVICE` | No graphics device of the kernel's, or more than one, is of the engine's adapter's vendor, or that vendor is no card's (a software renderer); never a guess. |
| `REASON_FILE_UNREADABLE` | A file of the system's that holds it could not be read. |
| `REASON_PARSE_FAILED` | A file of the system's was not in the form expected. |
| `REASON_NOT_ON_PLATFORM` | The platform has no such measure (Linux's video memory budget). |

## A process's processor time

`GubbinsCounters.read_process(pid)` reads any process's processor time of all time (user and system,
in seconds) and its I/O operations of all time, now, on the calling thread: a dictionary of
`processor_seconds`, `operations` (Windows' reads, writes and other operations; Linux's read and
write system calls, `/proc/<pid>/io`) and `reason` (empty where it was read; -1 for both numbers
where it was not). Call it on the main thread. A tool that runs the game as a child process reads
its cost this way.
`GubbinsCounters.private_bytes_now()` reads the process's private bytes now, on any thread (-1 where
it cannot). The system gives a process private bytes in large steps, so a small leak does not show in
them.

`GubbinsCounters.heap_bytes_now()` counts the bytes that the process has allocated now, for a leak
check: a block of 64 bytes shows as soon as it is taken. It counts the process's default heap and the
heaps of the C runtimes that the engine and the addon use, on any thread. It does not count memory
that a graphics driver or another library keeps in a heap of its own. It needs Windows 11, or
Windows Server 2022. It gives -1 on every other platform, and where Counters does not run.

Call it only when you need the number. It walks every block of the heaps, and other threads may wait
to allocate until it ends. The cost grows with the number of blocks. On the development machine a read
took about 5 ms in the sample project, and about 23 ms in a test program with 300,000 blocks.

The sample project's checks use it in Redline's still check, over seven windows of 600 still frames.
The check fails where the heaps grow in at least four of the windows, by over 256 bytes more than with
no board. A check that has its answer early leaves out the other windows. Memory that another thread
of the process takes counts too, but not as a leak where it falls in three windows or fewer. Memory
lost in fewer than four of the windows is thus not found. The check plants leaks of 256 bytes a window
and must find them, and plants memory that is no leak and must pass it. Where there is no count, the run prints `NOT RUN` with the reason.

## The proofs

- The readings and their reasons through the worker's handover, the reads' schedule (a read at each
  sample of a board that samples once a second), the holds counted per counter, the rates' first
  reading dropped, the processor shares (zero time, a counter run backwards, the logical processors,
  the clamp), Windows' GPU Engine instances (parsed, summed per engine, the busiest taken, another
  adapter's ignored; a load read after a failed read is the new read's; the instances' buffer grown
  only to the size PDH gives when asked with no buffer), the engine's adapter chosen only where it
  alone has the engine's name, and the texts of Linux's files: a process's name with spaces and `)`,
  a missing `smaps_rollup` field, a text a full buffer cut short, a DRM client open through two
  files, the vendors' names, the graphics device chosen only where it alone is of the engine's
  vendor (`tests/native/test_counter_reading.cpp`, `test_worker_reading.cpp`, `test_cpu_share.cpp`,
  `test_gpu_engine_instances.cpp`, `test_proc_text.cpp`).
- The count of the heaps, on a Windows that has it: it moves by the blocks taken and freed, in the
  addon's C runtime and in the engine's, and never fails while other threads allocate
  (`test_heap_bytes.cpp`).
- The checks (`project/tests/check_counters.gd`), on Windows and on Linux in CI: the bindings and
  every counter listed; nothing read and no worker started while nothing is held; held through a
  panel, the process's processor use and memory read above 0 (a wait of 60 seconds at most), the
  machine's read or explained, and the adapter's counters headless each with its reason; the
  resident memory within a tenth of the operating system's own tool's (`tasklist` on Windows,
  `ps -o rss=` on Linux); the process's counters still read the moment their panel rebuilds; no read
  once the last holder lets go; a process's processor time read, and an unreadable one explained; no
  reason that names the
  adapter or a system path; and, run with Counters switched off (CI's counters-off run), that
  nothing is read, no worker starts and every counter says why.
- Not yet proven: the processor, GPU and video memory figures against the operating system's own
  tools (Task Manager or `typeperf` on Windows, `top` and `radeontop` on Linux) on a real GPU, which
  needs a windowed run on that hardware.

## Its cost

What Counters costs a game is **not yet measured** for this version. While nothing holds a counter
it reads nothing and starts no thread. While one is held, the reads run on the worker thread once a
second, and the main thread's part is a sample's claim of the finished reading and an ask (an atomic
store and a wake): it allocates nothing and never waits on a lock.
