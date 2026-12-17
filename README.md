# Ramulator 2.0 for BBM

This fork of [Ramulator 2.0](https://github.com/CMU-SAFARI/ramulator2) provides
the off-chip memory model for co-simulation with
[BBM's ns-3 simulator](https://github.com/ants-xjtu/BBM-ns3-hybrid-buffer/tree/nsdi27-artifacts).

ns-3 simulates network traffic and manages packet buffers across on-chip SRAM
and off-chip high-bandwidth memory (HBM). This fork models HBM reads and writes
cycle by cycle, so channel contention, DRAM timing, and refresh affect when
packet data becomes available to the switch.

## Integration with ns-3

The ns-3 build includes this repository under `third-party/ramulator` and links
the `ramulator` shared library. The [CMake integration](CMakeLists.txt) exposes
the required headers and adds `ramulator`, `yaml-cpp`, and `spdlog` to
`ns3ExportTargets`.

This fork extends [`IMemorySystem`](src/memory_system/memory_system.h) and
[`IDRAMController`](src/dram_controller/controller.h) with batch submission
and per-channel queue notifications. BBM uses these extensions through
`HBMSystem` and `HBMController`.

1. **Submit a buffer access.** The [ns-3 memory wrapper](https://github.com/ants-xjtu/BBM-ns3-hybrid-buffer/blob/nsdi27-artifacts/src/core/model/memory-system.cc)
   splits a buffer read or write into fixed-size memory requests. It calls
   `send_batch(batch, channel_id)` to submit them together to the HBM channel
   selected by ns-3.
2. **Track queue space.** The controller rejects the entire batch if it cannot
   fit in the transaction queue. The `set_req_enqueue_callback` and
   `set_req_dequeue_callback` hooks let ns-3 track occupancy per channel and
   retry stalled transfers when enough space opens up.
3. **Advance the memory clock.** Before the next network event, the
   [ns-3 event loop](https://github.com/ants-xjtu/BBM-ns3-hybrid-buffer/blob/nsdi27-artifacts/src/core/model/switch-simulator-impl.cc)
   calls `tick()` once per elapsed memory cycle. It uses `get_clk()` and the
   configured clock period to convert memory cycles to simulation time.
4. **Report completion.** A separate callback for each [`Request`](src/base/request.h)
   lets ns-3 schedule the read or write completion event. The request carries
   the buffer ID in `source_id`, the arrival and departure cycles, and a
   `forward` flag indicating whether a read bypassed DRAM.

## Custom components

| Component | Role in BBM |
| --- | --- |
| [`ReadWritePacket`](src/frontend/impl/switch/readwrite_packets.cc) | Accepts individual reads and writes from an external simulator. BBM submits batches directly to the memory system. |
| [`HBMSystem`](src/memory_system/impl/HBM_system.cpp) | Creates one controller per channel, maps each request within the selected channel, and advances the HBM device and all controllers together. |
| [`HBMController`](src/dram_controller/impl/hbm_controller.cpp) | Shares a 64-entry transaction queue between reads and writes on each channel. A read that matches an address in that queue can bypass DRAM and become eligible for completion on the next cycle. |
| [HBM address mappers](src/addr_mapper/impl/linear_mappers.cpp) | Map addresses to rows, banks, columns, and bank groups independently of channel selection. For example, `RoBaCoBg` places the bank group in the lowest bits of the transaction address. |
| [`HBMRefresh`](src/dram_controller/impl/refresh/hbm_refresh.cpp) | Issues a high-priority all-bank refresh on each channel at the configured `nREFI` interval. |
| [`FCFS` scheduler](src/dram_controller/impl/scheduler/fcfs_scheduler.cpp) | Adds first-come, first-served scheduling as an alternative to Ramulator's `FRFCFS` scheduler. |
| [HBM timing model](src/dram/impl/HBM.cpp) | Derives the read-to-write command interval by default, accepts an explicit override, and models read and write completion latencies. |

## Configuration and test drivers

Run [network experiments](https://github.com/ants-xjtu/BBM-ns3-hybrid-buffer/tree/nsdi27-artifacts/examples/hybrid-buffer)
from the BBM ns-3 repository. The scenario's `dramConfigPath` selects the HBM
configuration, such as the [32-channel configuration for the leaf-spine AI workload](https://github.com/ants-xjtu/BBM-ns3-hybrid-buffer/blob/nsdi27-artifacts/examples/hybrid-buffer/leaf-spine-ai-workload/scenarios/hbm8GB32ch.yaml).
Keep the channel count and memory clock period consistent between ns-3 and Ramulator.

The local [`switch_HBM_config.yaml`](switch_HBM_config.yaml) example uses eight
channels, the `HBM_2Gb` organization, and the `HBM_2Gbps` timing preset. It
selects `ReadWritePacket`, `HBMSystem`, `HBMController`, `FRFCFS`, `HBMRefresh`,
and `RoBaCoBg`.

For `impl: HBM`, set `nRTW` under `MemorySystem.DRAM.timing` to specify the
minimum read-to-write command interval in clock cycles. With no override or
with `nRTW: -1`, the model computes `nCL + nBL + 2 - nCWL` after applying all
other timing overrides. This gives 4 cycles for `HBM_2Gbps`. You can also
specify `tRTW` in nanoseconds. If both keys are present, `nRTW` takes precedence.

The [standalone target](src/CMakeLists.txt) builds the
[bandwidth test](src/bandwidth-tb.cpp). A separate [latency test](src/latency-tb.cpp)
is also available in the source tree.

## Acknowledgments

Ramulator 2.0 was developed by the SAFARI Research Group and is distributed
under the [MIT License](LICENSE). See the [Ramulator 2.0 paper](https://arxiv.org/abs/2308.11030)
for the design of the original simulator.
