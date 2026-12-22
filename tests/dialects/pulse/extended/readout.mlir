// Author: Jorge Echavarria
// Captured from the pinned CUDA-Q Pulse frontend; synthetic only.
module @readout_only attributes {pulse.control_system = #pulse.control_system<clock_period_fs = 500000>, pulse.quantum_system = #pulse.quantum_system<qudit_frequency_hz = [5.000000e+09]>, pulse.qudit_count = 1 : i64} {
  func.func @main() attributes {pulse.schedule_state = #pulse.schedule_state<timed>} {
    %c4000_i64 = arith.constant 4000 : i64
    %cst = arith.constant 5.000000e-02 : f64
    %cst_0 = arith.constant 0.000000e+00 : f64
    %0 = pulse.qudit_alloc {qudit = 0 : i64} : !pulse.qudit
    %line, %tone = pulse.get_drive_line %0 {frequency_hz = 5.000000e+09 : f64} : (!pulse.qudit) -> (!pulse.drive_line, !pulse.tone)
    %line_1, %tone_2 = pulse.get_readout_line %0 {frequency_hz = 7.000000e+09 : f64} : (!pulse.qudit) -> (!pulse.readout_line, !pulse.tone)
    %1:2 = pulse.sync %line, %line_1 : !pulse.drive_line, !pulse.readout_line -> !pulse.drive_line, !pulse.readout_line
    %2 = pulse.square %c4000_i64, %cst, %cst_0 : i64, f64, f64 -> !pulse.waveform
    %updated_line, %updated_tone, %result = pulse.readout %1#1, %2, %tone_2, iq <{duration_cycles = 4000 : i64, start_cycles = 0 : i64}> : !pulse.readout_line, !pulse.waveform, !pulse.tone -> !pulse.readout_line, !pulse.tone, !pulse.measurement
    return
  }
}
