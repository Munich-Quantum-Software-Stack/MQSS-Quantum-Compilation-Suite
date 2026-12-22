# Author: Jorge Echavarria
"""Regression suite for the real MLIR pass/translation and QRM compile-only API."""
import pathlib
import subprocess
import sys
import tempfile
import llvmlite.binding as llvm

def canonical(s):
    m=llvm.parse_assembly(s); m.verify()
    return '\n'.join(x for x in str(m).splitlines()
                     if not x.startswith(('; ModuleID = ','source_filename = '))).strip()

def reference(d):
    p=d/'reference.ll'
    return p if p.exists() else d/'output.ll'

def main():
    build,bench=map(pathlib.Path,sys.argv[1:3])
    build=build.resolve(); bench=bench.resolve()
    nvidia=pathlib.Path(sys.argv[3]).resolve() if len(sys.argv)>3 else None
    exe=build/'native-pulse-test'; opt=build/'native-pulse-opt'; trans=build/'native-pulse-translate'
    c='--convert-pulse-to-llvm=readout-hz=7e9 readout-amplitude=0.05 readout-seconds=0.000002 classified-binary-readout=true identical-drive-amplitude=true'
    count=0
    def run(*cmd,input=None):
        return subprocess.run(list(map(str,cmd)),input=input,capture_output=True,check=False)
    def good(p):
        assert p.returncode==0,p.stderr.decode()
        return p.stdout.decode()
    def bad(p):
        assert p.returncode!=0 and not p.stdout,(p.returncode,p.stdout,p.stderr)
    def passed(name):
        nonlocal count
        count+=1; print('PASS',name)
    print(good(run(build/'native-pulse-analysis')).strip())
    count+=5
    with tempfile.TemporaryDirectory() as tmp:
        tmp=pathlib.Path(tmp)
        f=tmp/'case.mlir'; lf=tmp/'lowered.mlir'
        for name in ('amplitude-0.1','amplitude-0.2'):
            d=bench/name
            expected=canonical(reference(d).read_text())
            actual=good(run(exe,d/'input.mlir'))
            assert canonical(actual)==expected
            passed('native QRM helper / MQSSCompiler real lowering: '+name)
            lowered=good(run(opt,d/'input.mlir',c))
            assert 'llvm.call' in lowered and 'mqss.pulse_profile' in lowered
            assert 'pulse.drive ' not in lowered and 'func.func' not in lowered
            lf.write_text(lowered)
            result=good(run(trans,'--llvm-dialect-to-qir-pulse',lf))
            assert canonical(result)==expected
            passed('registered MLIR pass, LLVM dialect round trip, registered export: '+name)
            if nvidia:
                good(run(nvidia,d/'input.mlir','--pulse-verify','-o','/dev/null'))
                passed('upstream NVIDIA pulse verifier: '+name)
        source=(bench/'amplitude-0.1'/'input.mlir').read_text()
        expected=canonical(reference(bench/'amplitude-0.1').read_text())
        mutations={
          'unscheduled': ('#pulse.schedule_state<timed>','#pulse.schedule_state<unscheduled>'),
          'wrong drive timing': ('start_cycles = 0','start_cycles = 1'),
          'wrong readout timing': ('start_cycles = 64','start_cycles = 65'),
          'wrong readout frequency': ('7.000000e+09','7.100000e+09'),
          'wrong readout amplitude': ('5.000000e-02','6.000000e-02'),
          'wrong readout duration': ('4000','4001'),
          'wrong drive amplitude': ('1.000000e-01','1.100000e+00'),
          'unused constant': ('    %2:2 =','    %unexpected = arith.constant 3 : i64\n    %2:2 ='),
          'wrong readout mode': (', iq <',', trace <'),
          'clock duration mismatch': ('clock_period_fs = 500000','clock_period_fs = 600000'),
          'non-zero readout quadrature': ('0.000000e+00','1.000000e-02'),
          'invalid SSA wiring': ('%2#1, %3, %tone_4','%line_3, %3, %tone_4'),
        }
        for name,(old,new) in mutations.items():
            assert old in source,name
            f.write_text(source.replace(old,new))
            bad(run(exe,f)); passed('reject '+name)
        bad(run(exe,bench/'amplitude-0.1'/'input.mlir','reject-contract'))
        passed('reject absent binary acquisition contract')
        bad(run(opt,bench/'amplitude-0.1'/'input.mlir','--convert-pulse-to-llvm'))
        passed('reject CLI lowering without explicit readout contract')
        # Pure declaration order independent; SSA consumers unchanged.
        lines=source.splitlines()
        d=next(i for i,s in enumerate(lines) if 'pulse.get_drive_line ' in s)
        r=next(i for i,s in enumerate(lines) if 'pulse.get_readout_line ' in s)
        lines[d],lines[r]=lines[r],lines[d]
        f.write_text('\n'.join(lines)+'\n')
        assert canonical(good(run(exe,f)))==expected
        passed('pure declaration reordering preserves semantics')
        # Intentional detuning in drive frame only, not device nominal frequency.
        wrong=source.replace('frequency_hz = 5.000000e+09 : f64','frequency_hz = 5.100000e+09 : f64')
        assert wrong!=source
        f.write_text(wrong)
        assert canonical(good(run(exe,f)))!=expected
        passed('detuning preserved without explicit correction')
        assert canonical(good(run(exe,f,'correct-drive')))==expected
        passed('QRM optional correction through common analysis then lowering')
        corrected=good(run(opt,f,'--pulse-correct-frequency=target-hz=5e9'))
        original=good(run(opt,bench/'amplitude-0.1'/'input.mlir'))
        assert corrected==original # all other native source properties unchanged
        passed('registered correction edits only drive frequency in native IR')
        f.write_text(corrected)
        if nvidia:
            good(run(nvidia,f,'--pulse-verify','-o','/dev/null'))
            passed('upstream NVIDIA verifier on corrected native IR')
        for flag in ('--pulse-correct-frequency','--pulse-correct-frequency=target-hz=-5'):
            bad(run(opt,f,flag)); passed('reject unspecified/nonpositive correction: '+flag)
        lowered=good(run(opt,f,c))
        for name,old,new in (
          ('missing profile','mqss.pulse_profile =','other.metadata ='),
          ('mismatched acquire metadata','acquire_s = 2.000000e-06','acquire_s = 3.000000e-06'),
          ('wrong QIR handle','llvm.mlir.constant(1 : i64)','llvm.mlir.constant(3 : i64)'),
          ('wrong QIR return','llvm.mlir.constant(0 : i64)','llvm.mlir.constant(1 : i64)'),
        ):
            assert old in lowered
            lf.write_text(lowered.replace(old,new))
            bad(run(trans,'--llvm-dialect-to-qir-pulse',lf))
            passed('export rejects '+name)
    print(f'{count} native compiler / analysis cases passed')
if __name__=='__main__': main()
