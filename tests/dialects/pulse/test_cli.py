# Author: Jorge Echavarria
"""Same black-box CLI test for full mqss-opt/mqss-translate and component tools."""
import pathlib
import subprocess
import sys
import tempfile

opt,translate,source=map(pathlib.Path,sys.argv[1:])
opt=opt.resolve(); translate=translate.resolve(); source=source.resolve()
contract='--convert-pulse-to-llvm=readout-hz=7e9 readout-amplitude=0.05 readout-seconds=0.000002 classified-binary-readout=true identical-drive-amplitude=true'
def run(*cmd):
    return subprocess.run(list(map(str,cmd)),capture_output=True,check=False)
def good(*cmd):
    r=run(*cmd); assert r.returncode==0,r.stderr.decode(); return r.stdout.decode()
def bad(*cmd):
    r=run(*cmd); assert r.returncode!=0 and not r.stdout,(r.stdout,r.stderr)
with tempfile.TemporaryDirectory() as tmp:
    f=pathlib.Path(tmp)/'source.mlir'; l=pathlib.Path(tmp)/'lowered.mlir'
    text=source.read_text()
    f.write_text(text.replace('frequency_hz = 5.000000e+09 : f64','frequency_hz = 5.100000e+09 : f64'))
    assert f.read_text()!=text
    correction='--pulse-correct-frequency=target-hz=5e9'
    corrected=good(opt,f,correction)
    assert corrected==good(opt,source)
    print('PASS suite CLI frequency correction preserves all other native source')
    lowered=good(opt,f,correction,contract)
    assert 'llvm.call' in lowered and 'mqss.pulse_profile' in lowered and 'pulse.drive ' not in lowered
    l.write_text(lowered)
    output=good(translate,'--llvm-dialect-to-qir-pulse',l)
    assert output.count('call void @__quantum__qis__pulse__play__body')==1
    assert 'double 5.000000e+09' in output and 'double 7.000000e+09' in output
    assert '!qir.pulse.waveforms' in output and '"qir_profiles"="pulse_profile"' in output
    print('PASS suite CLI conversion and export')
    bad(opt,source,'--convert-pulse-to-llvm'); print('PASS missing readout contract rejected')
    l.write_text(lowered.replace('llvm.mlir.constant(1 : i64)','llvm.mlir.constant(9 : i64)'))
    assert l.read_text()!=lowered
    bad(translate,'--llvm-dialect-to-qir-pulse',l); print('PASS tampered resource handle rejected')
    bad(opt,source,'--pulse-correct-frequency=target-hz=-1'); print('PASS invalid frequency rejected')
    # Real frontend snapshots cover the additional event shapes independently
    # of the live frontend capture in the cross-repository CI.
    expected = {
        "readout": [],
        "pair": ["play", "play"],
        "delayed": ["play", "delay", "play"],
        "shifted": ["play", "shift__phase", "play"],
        "ramsey": ["play", "delay", "shift__phase", "play"],
    }
    import re
    for name, calls in expected.items():
        fixture = source.parent / "extended" / (name + ".mlir")
        lowered = good(opt, fixture, contract)
        l.write_text(lowered)
        out = good(translate, '--llvm-dialect-to-qir-pulse', l)
        actual = re.findall(r'call void @__quantum__qis__pulse__(play|delay|shift__phase)__body', out)
        assert actual == calls, (name, actual)
        assert ('!qir.pulse.waveforms = !{}' in out) == (name == "readout")
        # Mismatched exporter metadata must not become an apparently valid job.
        tampered = re.sub(r'plays = [012] : i64', 'plays = 9 : i64', lowered)
        assert tampered != lowered
        l.write_text(tampered)
        bad(translate, '--llvm-dialect-to-qir-pulse', l)
    ramsey = (source.parent / "extended/ramsey.mlir").read_text()
    for before, after in (
        ("start_cycles = 96", "start_cycles = 95"),
        ("frame_phase_offset = 1.5707963267948966", "frame_phase_offset = 0.5"),
        ("%3, %1, %updated_tone", "%3, %1, %tone"),
        ("start_cycles = 160", "start_cycles = 159"),
    ):
        changed = ramsey.replace(before, after)
        assert changed != ramsey
        f.write_text(changed)
        bad(opt, f, contract)
    print("PASS five additional event shapes and nine negative extension checks")
print('All suite CLI checks passed')
