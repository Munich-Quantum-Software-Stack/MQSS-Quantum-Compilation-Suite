// Author: Jorge Echavarria
// Captured from the pinned CUDA-Q Pulse frontend; synthetic only.
module @ramsey attributes {pulse.control_system = #pulse.control_system<clock_period_fs = 500000>, pulse.quantum_system = #pulse.quantum_system<qudit_frequency_hz = [5.000000e+09]>, pulse.qudit_count = 1 : i64} {
  func.func @main() attributes {pulse.schedule_state = #pulse.schedule_state<timed>} {
    %c4000_i64 = arith.constant 4000 : i64
    %cst = arith.constant 5.000000e-02 : f64
    %cst_0 = arith.constant 0.000000e+00 : f64
    %c32_i64 = arith.constant 32 : i64
    %c64_i64 = arith.constant 64 : i64
    %cst_1 = arith.constant 1.000000e-01 : f64
    %cst_2 = arith.constant 1.600000e+01 : f64
    %0 = pulse.qudit_alloc {qudit = 0 : i64} : !pulse.qudit
    %line, %tone = pulse.get_drive_line %0 {frequency_hz = 5.000000e+09 : f64} : (!pulse.qudit) -> (!pulse.drive_line, !pulse.tone)
    %line_3, %tone_4 = pulse.get_readout_line %0 {frequency_hz = 7.000000e+09 : f64} : (!pulse.qudit) -> (!pulse.readout_line, !pulse.tone)
    %1 = pulse.gaussian %c64_i64, %cst_1, %cst_2 : i64, f64, f64 -> !pulse.waveform
    %updated_line, %updated_tone = pulse.drive %line, %1, %tone <{duration_cycles = 64 : i64, start_cycles = 0 : i64}> : !pulse.drive_line, !pulse.waveform, !pulse.tone -> !pulse.drive_line, !pulse.tone
    %2 = pulse.duration_from_int %c32_i64 : (i64) -> !pulse.duration
    %3 = pulse.wait %updated_line, %2 <{duration_cycles = 32 : i64, start_cycles = 64 : i64}> : (!pulse.drive_line, !pulse.duration) -> !pulse.drive_line
    %updated_line_5, %updated_tone_6 = pulse.drive %3, %1, %updated_tone <{duration_cycles = 64 : i64, start_cycles = 96 : i64}> {frame_phase_offset = 1.5707963267948966 : f64} : !pulse.drive_line, !pulse.waveform, !pulse.tone -> !pulse.drive_line, !pulse.tone
    %4:2 = pulse.sync %updated_line_5, %line_3 : !pulse.drive_line, !pulse.readout_line -> !pulse.drive_line, !pulse.readout_line
    %5 = pulse.square %c4000_i64, %cst, %cst_0 : i64, f64, f64 -> !pulse.waveform
    %updated_line_7, %updated_tone_8, %result = pulse.readout %4#1, %5, %tone_4, iq <{duration_cycles = 4000 : i64, start_cycles = 160 : i64}> : !pulse.readout_line, !pulse.waveform, !pulse.tone -> !pulse.readout_line, !pulse.tone, !pulse.measurement
    return
  }
}
