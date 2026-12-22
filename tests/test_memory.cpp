#include "core/config.hpp"
#include "core/memory/memory.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

Config create_mock_config(word_t memory_size, int data_width,
                          std::vector<MemorySegmentDef> segments = {},
                          int addr_width = 16,
                          bool enforce_alignment = false) {
    Config cfg;
    cfg.name = "TestConfig";
    cfg.memory_size = memory_size;
    cfg.data_width = data_width;
    cfg.addr_width = addr_width;
    cfg.enforce_alignment = enforce_alignment;
    if (segments.empty()) {
        cfg.memory_segments.push_back(
            {"FLAT_RAM", 0, memory_size - 1, true, true, true});
    } else {
        cfg.memory_segments = segments;
    }
    return cfg;
}

int main() {
    try {
        std::vector<MemorySegmentDef> protected_segments = {
            {"ROM", 0x0000, 0x00FF, true, false, true},  // R=1, W=0, X=1
            {"RAM", 0x0100, 0x01FF, true, true, false},  // R=1, W=1, X=0
            {"STACK", 0x0200, 0x02FF, true, true, false} // R=1, W=1, X=0
        };
        Config cfg = create_mock_config(1024, 8, protected_segments);
        Memory mem(cfg);

        // 1. Test ROM Protection: Write to ROM must throw an access violation
        try {
            mem.write(0x0050, 0xAA);
            assert(false);
        } catch (const std::runtime_error &e) {
            // Expected: Write violation
        }

        // 2. Test ROM Execution: Read with is_execute=true must pass
        try {
            mem.read(0x0050, true);
        } catch (const std::exception &e) {
            assert(false); // Execution should be permitted
        }

        // 3. Test RAM Protection: Execute from RAM must throw an access
        // violation
        try {
            mem.read(0x0150, true); // is_execute = true
            assert(false);
        } catch (const std::runtime_error &e) {
            // Expected: Execute violation
        }

        // 4. A 32-bit address bus with a full 4GB of configured memory must
        // not eagerly allocate anything at construction (the original bug
        // this paged design fixes), and reads/writes at the extremes of the
        // address space must still work correctly via lazily-allocated
        // pages.
        {
            Config big_cfg =
                create_mock_config(4294967296ULL, 8, {}, 32);
            Memory big_mem(big_cfg);

            assert(big_mem.size() == 4294967296ULL);

            big_mem.write(0, 0xAB);
            big_mem.write(4294967295ULL, 0xCD);

            assert(big_mem.read(0) == 0xAB);
            assert(big_mem.read(4294967295ULL) == 0xCD);
            assert(big_mem.peek(0) == 0xAB);
            assert(big_mem.peek(4294967295ULL) == 0xCD);
            // An untouched address in between must read as zero, not crash.
            assert(big_mem.peek(2147483648ULL) == 0);

            // Snapshotting must only copy touched pages, not the full 4GB
            // address space.
            auto snap = big_mem.capture_snapshot();
            big_mem.write(100, 0xFF);
            big_mem.restore_snapshot(snap);
            assert(big_mem.read(100) == 0);
            assert(big_mem.read(0) == 0xAB);

            big_mem.reset();
            assert(big_mem.peek(0) == 0);
        }

        // 5. A genuine 64-bit address bus (addr_width=64) with a huge
        // configured size must behave the same way: instant construction,
        // correct reads/writes/peeks at the extremes via lazily-allocated
        // pages, and cheap snapshot/restore.
        {
            uint64_t huge_size = 1ULL << 48; // 256 TB address space
            Config cfg64 = create_mock_config(huge_size, 8, {}, 64);
            Memory mem64(cfg64);

            assert(mem64.size() == huge_size);

            mem64.write(0, 0xAB);
            mem64.write(huge_size - 1, 0xCD);

            assert(mem64.read(0) == 0xAB);
            assert(mem64.read(huge_size - 1) == 0xCD);
            assert(mem64.peek(huge_size - 1) == 0xCD);
            assert(mem64.peek(huge_size / 2) == 0); // untouched, not crash

            auto snap64 = mem64.capture_snapshot();
            mem64.write(42, 0xFF);
            mem64.restore_snapshot(snap64);
            assert(mem64.read(42) == 0);
            assert(mem64.read(0) == 0xAB);

            mem64.reset();
            assert(mem64.peek(0) == 0);
        }

        // 6. The very top of a full 64-bit address space (memory_size ==
        // UINT64_MAX, the largest value representable) must not let a
        // multi-byte access silently wrap past the end of the uint64_t
        // range and alias low addresses -- it must be rejected as an
        // out-of-bounds access instead.
        {
            Config edge_cfg = create_mock_config(UINT64_MAX, 32, {}, 64);
            Memory edge_mem(edge_cfg);

            assert(edge_mem.size() == UINT64_MAX);

            edge_mem.write(0, 0x11223344);

            // A 4-byte write starting at UINT64_MAX-1 would touch
            // UINT64_MAX, then wrap to 0 and 1 -- must throw, not alias.
            try {
                edge_mem.write(UINT64_MAX - 1, 0xDEADBEEF);
                assert(false);
            } catch (const std::runtime_error &e) {
                // Expected: rejected as out of bounds.
            }

            // The rejected wraparound write must not have touched address 0.
            assert(edge_mem.read(0) == 0x11223344);
        }

        // 7. Regression: a single-byte access at the very top of memory must
        // succeed even when the architecture's native word is wider than a
        // byte (is_valid_address used to bounds-check against the fixed
        // word size instead of the actual access width, rejecting legal
        // byte accesses near the end of memory).
        {
            Config wide_cfg = create_mock_config(65536, 16, {}, 16);
            Memory wide_mem(wide_cfg);

            wide_mem.write(65535, 0xAB, /*width_bits=*/8);
            assert(wide_mem.read(65535, false, /*width_bits=*/8) == 0xAB);

            // A full 16-bit (2-byte) access that actually runs past the end
            // of memory must still be rejected.
            try {
                wide_mem.write(65535, 0x1234, /*width_bits=*/16);
                assert(false);
            } catch (const std::runtime_error &e) {
                // Expected: out of bounds.
            }
        }

        // 8. Harvard architecture: instruction memory and data memory are
        // physically separate page tables. A byte loaded as code (via
        // write_bytes, as CPU::load_program does) must be visible to
        // fetches (read(addr, /*is_execute=*/true)) but invisible to plain
        // data reads, and vice versa for a byte written as data. This
        // documented behavior (CONFIGURATION.md 2.1) had no test coverage.
        {
            Config harvard_cfg = create_mock_config(256, 8, {}, 8);
            harvard_cfg.memory_architecture = "harvard";
            Memory hmem(harvard_cfg);

            hmem.write_bytes(0x10, {0xAB}); // loads into instruction space
            assert(hmem.read(0x10, /*is_execute=*/true) == 0xAB);
            assert(hmem.read(0x10, /*is_execute=*/false) == 0);

            hmem.write(0x20, 0xCD); // plain write always targets data space
            assert(hmem.read(0x20, /*is_execute=*/false) == 0xCD);
            assert(hmem.read(0x20, /*is_execute=*/true) == 0);
        }

        // 9. Optional alignment checking rejects unaligned multi-byte access.
        {
            Config aligned_cfg = create_mock_config(256, 16, {}, 16, true);
            Memory aligned_mem(aligned_cfg);
            aligned_mem.write(2, 0x1234, 16);
            assert(aligned_mem.read(2, false, 16) == 0x1234);
            try {
                aligned_mem.write(1, 0x1234, 16);
                assert(false);
            } catch (const std::runtime_error &e) {
                assert(std::string(e.what()).find("Alignment Fault") !=
                       std::string::npos);
            }
        }

        // 10. Port I/O regions (port_read/port_write) are a separate address
        // space from memory-mapped I/O and bypass segment permission
        // checks entirely -- used by the "port_read"/"port_write" microcode
        // actions. No test previously exercised map_port_region at all.
        {
            Config cfg = create_mock_config(256, 8, {}, 8);
            Memory mem(cfg);

            word_t last_written_port = 0, last_written_val = 0;
            mem.map_port_region(
                0x00, 0x0F,
                [](word_t port) -> word_t { return port * 10; },
                [&](word_t port, word_t val) {
                    last_written_port = port;
                    last_written_val = val;
                });

            assert(mem.port_read(0x05) == 50);
            mem.port_write(0x05, 42);
            assert(last_written_port == 0x05 && last_written_val == 42);

            // An unmapped port must not throw -- reads default to 0, writes
            // are silently dropped.
            assert(mem.port_read(0x50) == 0);
            mem.port_write(0x50, 99); // must not throw
        }

        // 10. Data accesses use the configured byte order in both directions.
        {
            Config little_cfg = create_mock_config(256, 16);
            little_cfg.endianness = "little";
            Memory little(little_cfg);
            little.write(0x20, 0x1234, 16);
            assert(little.read(0x20, false, 8) == 0x34);
            assert(little.read(0x21, false, 8) == 0x12);

            Config big_cfg = create_mock_config(256, 16);
            big_cfg.endianness = "big";
            Memory big(big_cfg);
            big.write(0x20, 0x1234, 16);
            assert(big.read(0x20, false, 8) == 0x12);
            assert(big.read(0x21, false, 8) == 0x34);
        }

        // 11. Optional MMU translates virtual pages, caches translations in
        // the TLB, and enforces page permissions before physical segments.
        {
            Config mmu_cfg = create_mock_config(512, 8, {}, 16);
            mmu_cfg.mmu_enabled = true;
            mmu_cfg.tlb_enabled = true;
            mmu_cfg.page_bits = 8;
            mmu_cfg.tlb_entries = 2;
            mmu_cfg.page_mappings = {
                {0x0100, 0x0000, true, true, false},
                {0x0200, 0x0100, true, false, false},
            };
            Memory mmu(mmu_cfg);

            mmu.write(0x0102, 0xA5);
            assert(mmu.peek(0x0002) == 0xA5);
            assert(mmu.read(0x0102) == 0xA5);
            assert(mmu.get_statistics().tlb_misses == 1);
            assert(mmu.get_statistics().tlb_hits == 1);

            try {
                mmu.write(0x0200, 0xFF);
                assert(false);
            } catch (const std::runtime_error &e) {
                assert(std::string(e.what()).find("Page Protection Fault") !=
                       std::string::npos);
            }

            Config no_tlb_cfg = mmu_cfg;
            no_tlb_cfg.tlb_enabled = false;
            Memory no_tlb(no_tlb_cfg);
            no_tlb.write(0x0100, 0x11);
            assert(no_tlb.get_statistics().tlb_hits == 0);
            assert(no_tlb.get_statistics().tlb_misses == 0);
        }

        // 12. Optional direct-mapped cache is observable and write-through,
        // so the backing memory remains correct after a cache access.
        {
            Config cache_cfg = create_mock_config(256, 8, {}, 8);
            cache_cfg.cache.enabled = true;
            cache_cfg.cache.line_size = 4;
            cache_cfg.cache.line_count = 2;
            cache_cfg.cache.hit_latency = 1;
            cache_cfg.cache.miss_latency = 5;
            Memory cache(cache_cfg);

            cache.write(0x10, 0x5A);
            auto after_write = cache.get_statistics();
            assert(after_write.cache_misses == 1);
            assert(cache.read(0x10) == 0x5A);
            auto after_read = cache.get_statistics();
            assert(after_read.cache_hits == 1);
            assert(cache.peek(0x10) == 0x5A);
            assert(after_read.access_cycles >= 5);
            cache.read(0x18);
            assert(cache.get_statistics().cache_evictions == 1);
        }

        // 13. A non-byte-sized bus keeps its 12 useful bits, including above
        // the 64-bit address boundary. Byte order still applies to its two bytes.
        {
            const word_t high = word_t{1} << 64;
            const word_t size = word_t{1} << 68;
            for (const std::string endian : {"little", "big"}) {
                Config custom = create_mock_config(
                    size, 12, {{"HIGH", high, size - 1, true, true, true}}, 68);
                custom.endianness = endian;
                Memory wide(custom);
                wide.write(high, 0xFABC);
                assert(wide.read(high) == 0xABC);
                assert(wide.peek(high) == (endian == "little" ? 0xBC : 0x0A));
                assert(wide.peek(high + 1) == (endian == "little" ? 0x0A : 0xBC));
                assert(wide.peek(0) == 0);
            }
        }

        // 14. Instruction fetch and data accesses can use the same numerical
        // address in Harvard mode. A shared, direct-mapped cache must tag the
        // backing space as well as the address, even with one cache line.
        {
            Config custom = create_mock_config(256, 8, {}, 8);
            custom.memory_architecture = "harvard";
            custom.cache.enabled = true;
            custom.cache.line_size = 4;
            custom.cache.line_count = 1;
            Memory harvard(custom);
            harvard.write_bytes(0x10, {0xAB, 0xCD});
            harvard.write(0x10, 0x5A);
            assert(harvard.read(0x10, true) == 0xAB);
            assert(harvard.read(0x11, true) == 0xCD);
            const auto code_cache = harvard.capture_snapshot();
            harvard.write(0x11, 0xEF);
            assert(harvard.read(0x11) == 0xEF);
            assert(harvard.read(0x11, true) == 0xCD);
            assert(harvard.read(0x10) == 0x5A);
            harvard.restore_snapshot(code_cache);
            const auto before = harvard.get_statistics();
            assert(harvard.read(0x11, true) == 0xCD);
            assert(harvard.get_statistics().cache_hits == before.cache_hits + 1);
            assert(harvard.read(0x11) == 0);
        }

        // 15. Overlapping MMIO handlers favor the last mapping. A port at the
        // same number is independent; instruction fetch and peek do not call
        // data-device callbacks.
        {
            Config custom = create_mock_config(256, 8, {}, 8);
            Memory bus(custom);
            bus.write_bytes(0x14, {0xFE});
            int first_reads = 0, second_reads = 0;
            int first_writes = 0, second_writes = 0;
            bus.map_io_region(0x10, 0x17, [&](word_t) { ++first_reads; return 0x11; },
                              [&](word_t, word_t) { ++first_writes; }, "first");
            bus.map_io_region(0x14, 0x1B, [&](word_t) { ++second_reads; return 0x22; },
                              [&](word_t, word_t) { ++second_writes; }, "second");
            bus.map_port_region(0x14, 0x14, [](word_t) { return 0x33; }, {});
            assert(bus.peek(0x14) == 0xFE);
            assert(bus.read(0x14, true) == 0xFE);
            assert(bus.port_read(0x14) == 0x33);
            assert(first_reads == 0 && second_reads == 0);
            assert(bus.read(0x13) == 0x11 && bus.read(0x14) == 0x22);
            bus.write(0x13, 1);
            bus.write(0x14, 2);
            assert(first_reads == 1 && second_reads == 1);
            assert(first_writes == 1 && second_writes == 1);
            assert(bus.device_at(0x14)->device_name == "second");
        }

        // 16. DMA copies a block without requiring one simulated instruction
        // per byte and preserves the byte order of the source block.
        {
            Config dma_cfg = create_mock_config(256, 8, {}, 8);
            Memory dma(dma_cfg);
            dma.write_bytes(0x10, {0x01, 0x02, 0xA0, 0xFF});
            dma.dma_copy(0x10, 0x80, 4);
            assert(dma.read_bytes(0x80, 4) ==
                   std::vector<uint8_t>({0x01, 0x02, 0xA0, 0xFF}));
        }

        std::cout << "Memory unit tests passed successfully!\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Test failed: " << e.what() << "\n";
        return 1;
    }
}
