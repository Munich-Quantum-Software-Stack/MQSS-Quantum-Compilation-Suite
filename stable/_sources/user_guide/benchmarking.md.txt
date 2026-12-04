<!--------------------------------------------------------------------------------------------------
Copyright 2024 Munich Quantum Software Stack Project

Licensed under the Apache License, Version 2.0 with LLVM Exceptions (the
"License"); you may not use this file except in compliance with the License.
You may obtain a copy of the License at

https://github.com/Munich-Quantum-Software-Stack/MQSS-Quantum-Compilation-Suite/blob/develop/LICENSE

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
License for the specific language governing permissions and limitations under
the License.

SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
----------------------------------------------------------------------------------------------------->

# Benchmarking the Compiler

The benchmark in `benchmarks/` measures two things about the MQSS compilation pipeline: how much its
optimization levels (O1, O2, O3) shorten a quantum circuit, and how long a full compilation takes.
It compiles a set of input circuits for a real 52-qubit device and prints one results table per
circuit.

## What the benchmark does

A quantum compiler takes a circuit written by a programmer and turns it into a program a specific
quantum computer can run. The MQSS compiler does this in four stages, all operating on the circuit
in MLIR form (a compiler intermediate representation; here, the `Quake` dialect of NVIDIA CUDA-Q):

1. **Optimization**: removes redundant gates without changing what the circuit computes. O1 only
   runs MLIR's generic clean-ups (common-subexpression elimination and canonicalization). O2 adds
   gate cancellation and commutation. O3 runs a longer chain of quantum-specific rewrites: angle
   normalization, cancellation of adjacent self-inverse gates and zero rotations, pattern reductions
   such as H·Z·H → X, and moving single-qubit gates past CNOTs to expose more cancellations. The
   chain is repeated twice.
2. **Qubit mapping**: assigns the circuit's qubits to physical qubits on the device. Where two
   qubits that must interact are not physically connected, the mapper (MQT QMAP) inserts SWAP gates
   to move them next to each other.
3. **Native-gate decomposition**: rewrites every gate into the few gates the device supports
   natively, here the single-qubit rotation `r` and the two-qubit `cz`.
4. **Lowering**: prints the result as an OpenQASM 3 program.

The benchmark measures the circuit at two points in this pipeline. The **logical** circuit is the
result of stage 1 alone: optimized, but still using the original gates and qubits. It shows the
effect of the optimization level by itself. The **end-to-end** circuit is the final output after all
four stages. It shows what the device would actually run, including the cost of mapping and
decomposition.

## Metrics

- **Depth**: the number of time steps the circuit needs when gates on different qubits run in
  parallel. A shorter circuit finishes before qubits lose their quantum state, so lower is better.
  Depth is computed by MQT Core's `QuantumComputation::getDepth()`, which counts every gate and
  measurement as one step on each qubit it touches.
- **Logical reduction (vs input)**: how much shallower the logical circuit is than the unoptimized
  input, as a percentage: `(input depth − logical depth) / input depth`.
- **End-to-end reduction (vs O1)**: how much shallower the end-to-end circuit is than the same
  circuit compiled at O1. The comparison is against O1 rather than against the input because mapping
  and decomposition always make the final circuit much deeper than the input.
- **Compile time**: wall-clock time of one complete compilation (all four stages, including reading
  the circuit). Each level is compiled once to warm up, then timed over 10 runs, and the median is
  reported.

## Input circuits

| Circuit             | Qubits | Gates | Description                                                                                                                                                                                                              |
| ------------------- | -----: | ----: | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `o3_redundancy.qke` |      4 |    20 | A 4-qubit GHZ circuit preceded by deliberately redundant gates that O3 can remove (e.g. H·H, CNOT·CNOT, H·Z·H, a 2π rotation). It shows the best case for the optimizer.                                                 |
| `vbe_adder_3.qke`   |     10 |   162 | A 3-bit quantum adder (Vedral, Barenco and Ekert, 1996), one of the standard optimizer benchmarks of Name et al. (2018). Each Toffoli gate is written in the Clifford+T gate set (H, T, T†, CNOT). A real-world circuit. |

Both circuits are in `benchmarks/input/`. `vbe_adder_3.qke` was generated from a CUDA-Q C++ kernel
with `cudaq-quake`. The gate counts exclude measurements.

**Target device**: a 52-qubit device described by its coupling map (which qubit pairs are
connected), with the native gates `r` and `cz`. Qubit mapping uses QMAP's heuristic mapper with an
identity initial layout.

## Running the benchmark

The benchmark is a separate executable, `MQSSCIBenchmark`, built when CMake is configured with
`-DBUILD_BENCHMARKS=ON` (as `scripts/build.sh` does). It is not part of the test suite, so `ctest`
and CI do not run it. Run it directly:

```bash
./build/benchmarks/MQSSCIBenchmark
```

For each circuit it prints the input depth, a legend and one row per optimization level. The
benchmark also fails if O3 stops reducing the logical depth, or stops beating O1 end to end, so it
doubles as a regression check for the O3 pipeline.

## Expected results

The output of one run is shown below. Depths are deterministic and should match exactly; compile
times depend on the machine.

```text
Circuit: o3_redundancy.qke, input depth (unoptimized) 10
  logical    = after the optimization pipeline only (no mapping, no native-gate decomposition)
  end-to-end = after optimization, qubit mapping onto the 52-qubit device and native-gate decomposition
  compile time = full compileSource() call, median of 10 runs

level | logical depth | logical reduction (vs input) | end-to-end depth | end-to-end reduction (vs O1) | compile time
------+---------------+------------------------------+------------------+------------------------------+-------------
O1    |            10 |                         0.0% |               71 |                         0.0% |     4.065 ms
O2    |            10 |                         0.0% |               71 |                         0.0% |     3.905 ms
O3    |             5 |                        50.0% |               37 |                        47.9% |     3.569 ms


Circuit: vbe_adder_3.qke, input depth (unoptimized) 88
  logical    = after the optimization pipeline only (no mapping, no native-gate decomposition)
  end-to-end = after optimization, qubit mapping onto the 52-qubit device and native-gate decomposition
  compile time = full compileSource() call, median of 10 runs

level | logical depth | logical reduction (vs input) | end-to-end depth | end-to-end reduction (vs O1) | compile time
------+---------------+------------------------------+------------------+------------------------------+-------------
O1    |            88 |                         0.0% |              540 |                         0.0% |    22.760 ms
O2    |            80 |                         9.1% |              500 |                         7.4% |    27.941 ms
O3    |            78 |                        11.4% |              490 |                         9.3% |    62.080 ms
```

What the numbers show:

- **Best case vs real-world circuit**: O3 halves the depth of the deliberately redundant
  `o3_redundancy.qke` (50.0%), and reduces the real-world adder by 11.4%. Most of the adder's
  reduction already comes from O2 (9.1%); O3's extra rewrites add about two more points.
- **The savings carry through to the device**: the end-to-end reductions relative to O1 (47.9% and
  9.3%) are close to the logical ones, so mapping and decomposition do not erase what optimization
  gains.
- **Mapping and decomposition dominate depth**: they make the final circuit 6–7 times deeper than
  the logical one (e.g. 78 → 490 for the adder at O3). This overhead is independent of the
  optimization level; see [Limitations](#limitations).
- **O3 costs compile time on larger circuits**: for the 162-gate adder, O3 takes about 2.7 times as
  long as O1 (62 ms vs 23 ms), the price of its longer pass chain. For the small circuit O3 is
  slightly faster than O1, because there are fewer gates left to map and decompose. All compilations
  finish in well under a tenth of a second.

## Limitations

- **Small circuit set**: two circuits indicate how the optimizer behaves; they are not a statistical
  sample. `o3_redundancy.qke` is a best case by construction, so its reduction is an upper bound.
- **Depth treats all gates equally**: a two-qubit `cz` counts the same as a single-qubit rotation,
  although on real hardware it is slower and noisier.
- **Mapping dominates end-to-end depth**: with an identity initial layout, SWAPs added by mapping
  can outweigh what optimization saves. A better initial layout would lower all end-to-end numbers.
- **No optimization after decomposition**: redundancies created by decomposition (e.g. two
  consecutive H gates, each expanded into `r` gates) are not removed, because the optimization stage
  runs before mapping and decomposition.
- **Timings are machine-dependent**: compile times should only be compared within one run on one
  machine.
