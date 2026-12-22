# Native pulse compilation

<!-- Author: Jorge Echavarria; Tracking: GTC27 -->

Enable `MQSS_ENABLE_PULSE=ON` and set `MQSS_CUDAQ_PULSE_SOURCE_DIR` to the NVIDIA CUDA-Q Pulse
v0.1.0 source checkout (`886da79c0c3369a7a63a13f3e5a9113e75ebbba9`). The native C++ adapter shares
the suite's existing LLVM/MLIR context. PulseProgram is an analysis view, not a new source dialect;
only the adapter knows NVIDIA operation classes.

The `pulse-correct-frequency` transformation targets a unique drive frame in native source IR.
`convert-pulse-to-llvm` validates the common graph and uses MLIR dialect conversion;
`llvm-dialect-to-qir-pulse` exports LLVM IR with draft profile metadata. Explicit readout and
amplitude conventions are required. Unsupported graphs fail instead of silently lowering.

```sh
mqss-opt single.mlir '--pulse-correct-frequency=target-hz=5e9' \
  '--convert-pulse-to-llvm=readout-hz=7e9 readout-amplitude=0.05 readout-seconds=0.000002 classified-binary-readout=true identical-drive-amplitude=true' \
  > lowered.mlir
mqss-translate --llvm-dialect-to-qir-pulse lowered.mlir > job.ll
ctest --test-dir build -L pulse --output-on-failure
```

The example is intentionally synthetic. The current supported subset is one static qudit; zero, one,
or two identical Gaussian drives; optionally one static delay and/or +π/2 logical frame shift
between two drives; final synchronization, square readout, and one binary acquisition under an
explicit contract. The adapter checks native SSA line/tone chains and exact integer-cycle timing.
The common view models delay and phase as explicit events; code generation and export do not depend
on NVIDIA op classes. The readout-only job has an empty Gaussian resource table. The `extended/`
fixtures were captured with NVIDIA's pinned frontend, and the CLI tests verify event order and fail
on altered timing, phase, SSA, and export metadata. The logical phase convention is not yet a
validated physical IQM frame convention. General pulse scheduling, other modalities, physical
equivalence, and official profile ratification are outside its claims. Existing gate compilation
stays enabled.
