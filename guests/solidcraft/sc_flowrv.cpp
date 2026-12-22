// SPDX-License-Identifier: Apache-2.0
// sc_flowrv <guest.elf> [--arena-mib N] [--budget N]: run the SolidCraft guest on FlowRV and print what it
// wrote. The guest's input is compiled into its ELF; FlowRV gives it no files and no network (openat is
// ENOENT, the IIoDriver has no UDP), a fixed arena and an instruction budget. The runner reports every
// syscall the bridge refused, so a guest that reached for something outside the sandbox shows up.
#include "flowrv/FlowRV.h"
#include "flowrv/IIoDriver.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
namespace {
struct NoIo : netphys::IIoDriver {
	uint64_t clock = 0;
	uint64_t now_us() override { return clock += 1000; }
	void entropy_feed(const uint8_t*, size_t) override {}
	void random_fill(uint8_t* p_r, size_t p_n) override { std::memset(p_r, 0, p_n); }
	size_t udp_poll(uint32_t*, uint16_t*, uint8_t*, size_t) override { return 0; }
	void udp_send(uint32_t, uint16_t, const uint8_t*, size_t) override {}
};
} // namespace
int main(int argc, char** argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: sc_flowrv <guest.elf> [--arena-mib N] [--budget N]\n");
		return 2;
	}
	uint64_t arena_mib = 3072, budget = 2000000000000ull;
	for (int i = 2; i + 1 < argc; i += 2) {
		if (!strcmp(argv[i], "--arena-mib"))
			arena_mib = strtoull(argv[i + 1], nullptr, 10);
		else if (!strcmp(argv[i], "--budget"))
			budget = strtoull(argv[i + 1], nullptr, 10);
	}
	std::ifstream f(argv[1], std::ios::binary);
	std::vector<uint8_t> elf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	netphys::FlowRV machine;
	machine.STACK_BYTES = arena_mib * 1024 * 1024;
	if (!machine.loadElf(elf)) {
		fprintf(stderr, "sc_flowrv: cannot load %s\n", argv[1]);
		return 2;
	}
	NoIo io;
	auto t0 = std::chrono::steady_clock::now();
	bool exited = machine.run(io, budget);
	double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	fwrite(machine.capturedStdout.data(), 1, machine.capturedStdout.size(), stdout);
	fprintf(stderr,
	        "sc_flowrv: %s, exit %d, %.1f s, %llu instructions, %llu syscalls, %llu refused (last %llu), "
	        "mmap used %llu MiB\n",
	        exited ? "clean exit" : (machine.faulted ? "fault" : "budget spent"),
	        machine.exitCode,
	        s,
	        (unsigned long long)machine.instrs,
	        (unsigned long long)machine.ecalls,
	        (unsigned long long)machine.unimpl,
	        (unsigned long long)machine.lastUnimpl,
	        (unsigned long long)((machine.mmapNext - (machine.brkBase + machine.STACK_BYTES / 2)) >> 20));
	if (!exited) {
		fprintf(stderr, "sc_flowrv: pc %llx ra %llx sp %llx\n", (unsigned long long)machine.pc,
		        (unsigned long long)machine.x[1], (unsigned long long)machine.x[2]);
		// Code addresses found on the top of the stack, for addr2line.
		for (uint64_t a = (uint64_t)machine.x[2], n = 0; n < 64 && a < (uint64_t)machine.x[2] + 4096; a += 8) {
			uint64_t v = 0;
			if (machine.readGuest(a, &v, 8) && v >= machine.entry - 0x1000000 && v < machine.entry + 0x10000000 && (v & 1) == 0) {
				fprintf(stderr, "sc_flowrv: stack %llx\n", (unsigned long long)v);
				n++;
			}
		}
	}
	return exited ? machine.exitCode : 3;
}
