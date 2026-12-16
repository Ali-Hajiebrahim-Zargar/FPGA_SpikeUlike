"""Compare C++ output against the original, unmodified Python FileGenerator."""
import contextlib
import copy
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from file_generator import FileGenerator

FILES = ("global", "biases", "voltages", "taxels")


def compare(executable, directory, label):
    with contextlib.redirect_stdout(io.StringIO()):
        generator = FileGenerator()
        generator.load_config(directory)
        generator.populate_biases()
        generator.populate_taxels()
        expected = generator.generate_bit_sequence()
    actual = subprocess.check_output([str(executable), str(directory)], text=True).strip()
    assert len(expected) == len(actual) == 3371, (label, len(expected), len(actual))
    if actual != expected:
        diff = [i for i, (a,b) in enumerate(zip(expected,actual)) if a != b]
        raise AssertionError(f"{label}: {len(diff)} differing bits, first indices {diff[:20]}")
    print(f"{label}: all 3371 bits identical")


def main(executable):
    compare(executable, ROOT / "configs", "Default configuration")
    original = {name: json.loads((ROOT / "configs" / f"{name}.json").read_text())
                for name in FILES}
    varied = copy.deepcopy(original)
    varied["global"].update(paer_bits=[True,False,True,False,True],
                           sa_direct_pad=True, output_buffers_enabled=False)
    for i, voltage in enumerate(varied["voltages"]):
        voltage.update(voltage=[0,0.9,1.8,0.003529411764705882,0.25,1.4][i],
                       buffer=i%2==0)
    for i, taxel in enumerate(varied["taxels"]):
        taxel["FA"].update(gain=[0.001,0.01,0.5,1.0,2.5,1000.0][i%6], disable=i%2==0)
        taxel["SA"].update(gain=[0.1,0.7,1.0,3.0][i%4], disable=i%3==0,
                           sweep_direction_up=i%2==1)
        for circuit in ("SNBL", "PSEUDO", "ACE"):
            taxel[circuit]["disable"] = (i%3==1)
    for i, bias in enumerate(varied["biases"]):
        bias.update(current=["0p","1f","70p","1.6n","100n","10u"][i%6], type="n" if i%2 else "p")
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        def write(config):
            for name in FILES:
                (directory / f"{name}.json").write_text(json.dumps(config[name]))
        write(varied)
        compare(executable, directory, "Mixed configuration")
        legacy = copy.deepcopy(original)
        legacy["global"].pop("paer_bits",None)
        legacy["global"]["paer_enabled"] = False
        write(legacy)
        compare(executable, directory, "Legacy PAER configuration")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
